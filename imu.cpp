/*
 * Sky-Mast - Handheld Smart Environmental & Structural Health Monitor
 * MYOSA ESP32 Platform
 * 
 * Module: Inertial Measurement Unit (MPU6050) & Structural Vibration Engine
 * File: imu.cpp
 */

#include "imu.h"
#include "alerts.h"
#include <Wire.h>

extern AlertController g_alerts;

IMUController::IMUController()
    : _sampleTimer(8),     // Guarded for 100 Hz (10 ms) FreeRTOS sampling task
      _fftTimer(80),       // 80 ms fast 64-pt FFT evaluation rate
      _fineFftTimer(1000), // 1000 ms slow 256-pt FFT drift evaluation rate
      _initialized(false),
      _lastSampleUs(0),
      _gyroBiasX(0.0f), _gyroBiasY(0.0f), _gyroBiasZ(0.0f),
      _gyroBiasSumX(0.0f), _gyroBiasSumY(0.0f), _gyroBiasSumZ(0.0f),
      _gyroBiasCount(0),
      _gyroBiasReady(false),
      _baseInit(false),
      _gBaseX(0.0f), _gBaseY(0.0f), _gBaseZ(1.0f),
      _ex(0.0f), _ey(0.0f), _ez(0.0f),
      _domAxis(0),
      _lastCalStartMs(0),
      _calBestMag(0.0f),
      _dynSqSum(0.0f),
      _dynSqIdx(0),
      _dynSqCount(0),
      _peakHoldG(0.0f),
      _peakHoldUntilMs(0),
      _cycleHigh(false),
      _calTapPeakG(0.0f),
      _calTapPeakMs(0),
      _envWindowMaxG(0.0f),
      _envSamples(0),
      _calDecayDone(false) {
    for (uint8_t i = 0; i < 64; i++) {
        _dynSqBuf[i] = 0.0f;
    }
}

bool IMUController::begin() {
    _initialized = _ag.begin(false);
    if (!_initialized) {
        _initialized = _ag.ping();
    }
    if (_initialized) {
        bool cfgOk = false;
        I2CGuard guard(40);
        if (guard.locked()) {
            uint8_t mpuAddr = 0x69;
            Wire.beginTransmission(mpuAddr);
            if (Wire.endTransmission() != 0) {
                mpuAddr = 0x68;
            }
            // Enforce +/-250 deg/s (GYRO_CONFIG 0x1B = 0x00) and +/-2g (ACCEL_CONFIG 0x1C = 0x00)
            Wire.beginTransmission(mpuAddr);
            Wire.write(0x1B);
            Wire.write(0x00);
            uint8_t gErr = Wire.endTransmission();

            Wire.beginTransmission(mpuAddr);
            Wire.write(0x1C);
            Wire.write(0x00);
            uint8_t aErr = Wire.endTransmission();

            // Verify register readback
            if (gErr == 0 && aErr == 0) {
                Wire.beginTransmission(mpuAddr);
                Wire.write(0x1B);
                if (Wire.endTransmission(false) == 0 && Wire.requestFrom((uint8_t)mpuAddr, (size_t)2) == 2) {
                    uint8_t gCfg = Wire.read();
                    uint8_t aCfg = Wire.read();
                    if ((gCfg & 0x18) == 0 && (aCfg & 0x18) == 0) {
                        cfgOk = true;
                    } else {
                        Serial.println("[IMU] Error: MPU6050 range verification mismatch!");
                    }
                } else {
                    Serial.println("[IMU] Error: MPU6050 range readback failed!");
                }
            } else {
                Serial.println("[IMU] Error: MPU6050 range config write failed!");
            }
        } else {
            Serial.println("[IMU] Error: I2C lock timeout during MPU6050 config!");
        }
        _initialized = cfgOk;
    }
    _fft.reset();
    return _initialized;
}

bool IMUController::isConnected() {
    return _ag.ping();
}

void IMUController::resetFFT() {
    _fft.reset();
}

bool IMUController::update(SystemState &state) {
    if (!_sampleTimer.isReady()) {
        return false;
    }

    bool connected = false;
    float ax = 0.0f, ay = 0.0f, az = 1.0f;
    float gx = 0.0f, gy = 0.0f, gz = 0.0f;

    static uint32_t imuDrops = 0;
    static float imuMaxDtMs = 0.0f;
    static uint32_t lastTimingLogMs = 0;

    {
        I2CGuard guard(25);
        if (!guard.locked()) {
            imuDrops++;
            return false;
        }

        connected = _ag.ping();
        state.sensorStatus.imuOk = connected;

        if (!connected) {
            state.orientation.pitch = 0.0f;
            state.orientation.roll = 0.0f;
            state.orientation.tiltX = 0.0f;
            state.orientation.tiltY = 0.0f;
            state.orientation.tiltZ = 0.0f;
            state.orientation.totalDeflection = 0.0f;
            state.motion.motionDetected = false;
            state.structure.resonanceHazard = false;
            return false;
        }

        // Direct 100 Hz raw I2C burst read from MPU6050 registers (probing 0x69 and 0x68)
        uint8_t mpuAddr = 0x69;
        Wire.beginTransmission(mpuAddr);
        Wire.write(0x3B);
        uint8_t err = Wire.endTransmission(false);
        if (err != 0) {
            mpuAddr = 0x68;
            Wire.beginTransmission(mpuAddr);
            Wire.write(0x3B);
            err = Wire.endTransmission(false);
        }

        if (err == 0 && Wire.requestFrom((uint8_t)mpuAddr, (size_t)14) == 14) {
            uint8_t xh = Wire.read(); uint8_t xl = Wire.read();
            uint8_t yh = Wire.read(); uint8_t yl = Wire.read();
            uint8_t zh = Wire.read(); uint8_t zl = Wire.read();
            Wire.read(); Wire.read(); // Temperature high/low
            uint8_t gxh = Wire.read(); uint8_t gxl = Wire.read();
            uint8_t gyh = Wire.read(); uint8_t gyl = Wire.read();
            uint8_t gzh = Wire.read(); uint8_t gzl = Wire.read();

            int16_t rawAX = (int16_t)((uint16_t)xh << 8 | xl);
            int16_t rawAY = (int16_t)((uint16_t)yh << 8 | yl);
            int16_t rawAZ = (int16_t)((uint16_t)zh << 8 | zl);

            int16_t rawGX = (int16_t)((uint16_t)gxh << 8 | gxl);
            int16_t rawGY = (int16_t)((uint16_t)gyh << 8 | gyl);
            int16_t rawGZ = (int16_t)((uint16_t)gzh << 8 | gzl);

            // Assumes MPU6050 default +/-2g (16384 LSB/g) and +/-250 deg/s (131 LSB/(deg/s))
            ax = (float)rawAX / 16384.0f;
            ay = (float)rawAY / 16384.0f;
            az = (float)rawAZ / 16384.0f;

            gx = (float)rawGX / 131.0f;
            gy = (float)rawGY / 131.0f;
            gz = (float)rawGZ / 131.0f;
        } else {
            ax = (float)_ag.getAccelX(false) / 16384.0f;
            ay = (float)_ag.getAccelY(false) / 16384.0f;
            az = (float)_ag.getAccelZ(false) / 16384.0f;
            gx = _ag.getGyroX(false);
            gy = _ag.getGyroY(false);
            gz = _ag.getGyroZ(false);
        }
    }

    state.motion.accelX = ax;
    state.motion.accelY = ay;
    state.motion.accelZ = az;

    // Measure actual elapsed dt via micros() for accurate gyro integration
    uint32_t nowUs = micros();
    float dt = (_lastSampleUs == 0) ? 0.01f : (float)(nowUs - _lastSampleUs) * 1e-6f;
    if (dt < 0.002f) dt = 0.002f;
    if (dt > 0.05f)  dt = 0.05f;
    _lastSampleUs = nowUs;

    float dtMs = dt * 1000.0f;
    if (dtMs > imuMaxDtMs) imuMaxDtMs = dtMs;
    uint32_t timingNowMs = millis();
    if (timingNowMs - lastTimingLogMs >= 10000) {
        if (imuDrops > 0 || imuMaxDtMs > 18.0f) {
            Serial.print("[IMU TIMING] Drops: ");
            Serial.print(imuDrops);
            Serial.print(" | Max dt: ");
            Serial.print(imuMaxDtMs, 1);
            Serial.println(" ms");
        }
        imuDrops = 0;
        imuMaxDtMs = 0.0f;
        lastTimingLogMs = timingNowMs;
    }

    float accelMag = sqrtf(ax * ax + ay * ay + az * az);

    // Stationary gyro zero-rate bias estimation & slow tracking
    if (fabsf(accelMag - 1.0f) < 0.08f &&
        fabsf(gx) < 10.0f && fabsf(gy) < 10.0f && fabsf(gz) < 10.0f) {
        if (!_gyroBiasReady) {
            _gyroBiasSumX += gx;
            _gyroBiasSumY += gy;
            _gyroBiasSumZ += gz;
            _gyroBiasCount++;
            if (_gyroBiasCount >= 50) {
                _gyroBiasX = _gyroBiasSumX / (float)_gyroBiasCount;
                _gyroBiasY = _gyroBiasSumY / (float)_gyroBiasCount;
                _gyroBiasZ = _gyroBiasSumZ / (float)_gyroBiasCount;
                _gyroBiasReady = true;
            }
        } else {
            _gyroBiasX = 0.995f * _gyroBiasX + 0.005f * gx;
            _gyroBiasY = 0.995f * _gyroBiasY + 0.005f * gy;
            _gyroBiasZ = 0.995f * _gyroBiasZ + 0.005f * gz;
        }
    }

    gx -= _gyroBiasX;
    gy -= _gyroBiasY;
    gz -= _gyroBiasZ;

    state.motion.gyroX = gx;
    state.motion.gyroY = gy;
    state.motion.gyroZ = gz;

    // High-pass dynamic acceleration + dominant-axis selection (prevents +X/-Y cancellation)
    if (!_baseInit) {
        _gBaseX = ax;
        _gBaseY = ay;
        _gBaseZ = az;
        _baseInit = true;
    } else {
        _gBaseX = 0.98f * _gBaseX + 0.02f * ax;
        _gBaseY = 0.98f * _gBaseY + 0.02f * ay;
        _gBaseZ = 0.98f * _gBaseZ + 0.02f * az;
    }
    float dx = ax - _gBaseX;
    float dy = ay - _gBaseY;
    float dz = az - _gBaseZ;
    _ex = 0.92f * _ex + 0.08f * (dx * dx);
    _ey = 0.92f * _ey + 0.08f * (dy * dy);
    _ez = 0.92f * _ez + 0.08f * (dz * dz);
    _fft.addSample3D(dx, dy, dz);

    // Hysteresis-locked dominant axis for sway cycle counter only (FFT uses all 3 axes via PSD sum)
    float energies[3] = { _ex, _ey, _ez };
    float disp[3]     = { dx, dy, dz };
    uint8_t bestAxis = _domAxis;
    if (energies[0] > 2.25f * energies[bestAxis]) bestAxis = 0;
    if (energies[1] > 2.25f * energies[bestAxis]) bestAxis = 1;
    if (energies[2] > 2.25f * energies[bestAxis]) bestAxis = 2;
    if (bestAxis != _domAxis) {
        _domAxis = bestAxis;
        _cycleHigh = false; // Prevent spurious cycle count on axis switch
    }
    float linearSway = disp[_domAxis];

    // RMS G (64-sample rolling) & 1s Peak-Hold Shock G
    uint32_t nowMs = millis();
    float dynG = sqrtf(dx * dx + dy * dy + dz * dz);
    float dynSq = dynG * dynG;
    if (_dynSqCount < 64) {
        _dynSqCount++;
    } else {
        _dynSqSum -= _dynSqBuf[_dynSqIdx];
    }
    _dynSqBuf[_dynSqIdx] = dynSq;
    _dynSqSum += dynSq;
    if (_dynSqSum < 0.0f) _dynSqSum = 0.0f;
    _dynSqIdx = (_dynSqIdx + 1) & 63;
    state.motion.rmsG = sqrtf(_dynSqSum / (float)_dynSqCount);

    if (dynG >= _peakHoldG || nowMs >= _peakHoldUntilMs) {
        _peakHoldG = dynG;
        _peakHoldUntilMs = nowMs + 1000;
    }
    state.motion.peakG = _peakHoldG;

    // Schmitt-trigger cyclic-load / sway activity counter (+/- 0.25g hysteresis on linearSway).
    // Note: Activity indicator only; true structural fatigue requires stress ranges, S-N curves, and rainflow counting.
    if (state.mode == MODE_MONITORING) {
        if (!_cycleHigh && linearSway > 0.25f) {
            _cycleHigh = true;
        } else if (_cycleHigh && linearSway < -0.25f) {
            _cycleHigh = false;
            state.structure.fatigueCycles++;
        }
    }

    // Tap-test ring-down envelope damping proxy during calibration (approximate SDOF log-decrement;
    // sensitive to multi-mode beating and noise floor at 100 Hz)
    if (state.mode == MODE_CALIBRATING) {
        if (_lastCalStartMs != state.calibrationStartMs) {
            _lastCalStartMs = state.calibrationStartMs;
            _calBestMag = 0.0f;
            _calTapPeakG = 0.0f;
            _calTapPeakMs = 0;
            _envWindowMaxG = 0.0f;
            _envSamples = 0;
            _calDecayDone = false;
            state.structure.dampingRatio = 0.0f;
            state.structure.decayTimeSec = 0.0f;
        }
        if (dynG > _calTapPeakG && dynG > 0.25f) {
            _calTapPeakG = dynG;
            _calTapPeakMs = nowMs;
            _envWindowMaxG = 0.0f;
            _envSamples = 0;
            _calDecayDone = false;
        } else if (_calTapPeakG > 0.25f && !_calDecayDone) {
            if (dynG > _envWindowMaxG) _envWindowMaxG = dynG;
            _envSamples++;
            if (_envSamples >= 5) { // 50 ms envelope window @ 100 Hz
                float elapsedS = (float)(nowMs - _calTapPeakMs) * 0.001f;
                if (_envWindowMaxG <= 0.25f * _calTapPeakG || _envWindowMaxG <= 0.06f) {
                    _calDecayDone = true;
                    state.structure.decayTimeSec = elapsedS;
                    if (elapsedS >= 0.15f && state.structure.resonantFreqHz >= 2.0f) {
                        float wn = 2.0f * (float)M_PI * state.structure.resonantFreqHz;
                        float vEnd = (_envWindowMaxG > 0.02f) ? _envWindowMaxG : 0.02f;
                        float z = logf(_calTapPeakG / vEnd) / (wn * elapsedS);
                        if (z > 0.0f && z < 1.0f) {
                            state.structure.dampingRatio = z;
                        }
                    } else {
                        state.structure.dampingRatio = 0.0f; // Too fast at 100 Hz
                    }
                }
                _envWindowMaxG = 0.0f;
                _envSamples = 0;
            }
        }
    }

    // Calculate Pitch & Roll using Complementary Filter (Gyro + Gravity-gated Accel)
    // Rejects accelerometer impact spikes (e.g. hitting table) when |accelMag - 1.0g| >= 0.20g
    float gyroMag = sqrtf(gx * gx + gy * gy + gz * gz);

    // Integrate gyro rates (MPU6050: +gy pitches X, -gx rolls Y; keep consistent sign with accel)
    float predX = state.orientation.tiltX + gy * dt;
    float predY = state.orientation.tiltY - gx * dt;

    if (fabsf(accelMag - 1.0f) < 0.20f) {
        float txRaw = atan2f(ax, sqrtf(ay * ay + az * az)) * 180.0f / (float)M_PI;
        float tyRaw = atan2f(ay, sqrtf(ax * ax + az * az)) * 180.0f / (float)M_PI;
        float tzRaw = atan2f(sqrtf(ax * ax + ay * ay), az) * 180.0f / (float)M_PI;

        state.orientation.tiltX = 0.96f * predX + 0.04f * txRaw;
        state.orientation.tiltY = 0.96f * predY + 0.04f * tyRaw;
        state.orientation.tiltZ = 0.90f * state.orientation.tiltZ + 0.10f * tzRaw;
    } else {
        // High-G impact / vibration: ignore corrupted accel tilt, trust gyro only
        state.orientation.tiltX = predX;
        state.orientation.tiltY = predY;
    }

    state.orientation.pitch = state.orientation.tiltX;
    state.orientation.roll = state.orientation.tiltY;
    // Exact spherical inclination angle from vertical: arccos(cos(pitch) * cos(roll))
    float pitchRad = state.orientation.pitch * ((float)M_PI / 180.0f);
    float rollRad  = state.orientation.roll  * ((float)M_PI / 180.0f);
    float cosTilt  = cosf(pitchRad) * cosf(rollRad);
    if (cosTilt > 1.0f) cosTilt = 1.0f;
    if (cosTilt < -1.0f) cosTilt = -1.0f;
    state.orientation.totalDeflection = acosf(cosTilt) * (180.0f / (float)M_PI);

    // Motion Detection
    uint32_t now = millis();
    static uint32_t motionHoldUntil = 0;
    if (fabsf(accelMag - 1.0f) > 0.15f || gyroMag > 20.0f) {
        motionHoldUntil = now + 1000;
        state.motion.motionDetected = true;
    } else {
        if (now >= motionHoldUntil) {
            state.motion.motionDetected = false;
        }
    }

    // Step 2: Periodic Structural FFT Computation (every 80 ms)
    static uint32_t livePeakHoldUntil = 0;
    static uint32_t lastSerialPrint = 0;

    if (_fftTimer.isReady() && _fft.isReady()) {
        float peakFreq = 0.0f;
        float peakMag = 0.0f;
        float bandEnergy = 0.0f;

        if (state.mode == MODE_CALIBRATING) {
            // Impulse detection (Tap-Test)
            if (fabsf(accelMag - 1.0f) > 0.25f || gyroMag > 35.0f) {
                state.structure.tapDetected = true;
            }

            _fft.compute(peakFreq, peakMag, bandEnergy, 12.5f, 3.0f);
            state.structure.livePeakFreqHz = peakFreq;
            state.structure.peakMagnitude = peakMag;

            // Lock the strongest post-impact ring-down peak (>= 150 ms after tap peak, >= 2 Hz scaled-rig band)
            if (state.structure.tapDetected && _calTapPeakMs > 0 &&
                (now - _calTapPeakMs) >= 150 && peakMag > 0.016f &&
                peakFreq >= 2.0f && peakFreq <= 45.0f && peakMag > _calBestMag) {
                _calBestMag = peakMag;
                state.structure.resonantFreqHz = peakFreq;
            }
        } else if (state.mode == MODE_MONITORING) {
            // Continuous structural monitoring mode
            _fft.compute(peakFreq, peakMag, bandEnergy, state.structure.resonantFreqHz, 2.5f);

            // Noise gate: only register vibration if motion is detected or sinusoidal peak exceeds ~0.016g
            if (!state.motion.motionDetected && peakMag < 0.016f) {
                peakFreq = 0.0f;
            }

            if (peakFreq > 0.0f) {
                state.structure.livePeakFreqHz = peakFreq;
                state.structure.peakMagnitude = peakMag;
                livePeakHoldUntil = now + 600; // Hold live frequency on screen for 0.6s
            } else {
                if (now >= livePeakHoldUntil) {
                    state.structure.livePeakFreqHz = 0.0f;
                    state.structure.peakMagnitude = 0.0f;
                }
            }

            state.structure.resonantBandEnergy = bandEnergy;

            // Serial debug output when motion/vibration is active
            if (state.structure.livePeakFreqHz > 0.0f && now - lastSerialPrint >= 150) {
                lastSerialPrint = now;
                Serial.print("[FFT LIVE] Peak: ");
                Serial.print(state.structure.livePeakFreqHz, 1);
                Serial.print(" Hz | Mag: ");
                Serial.print(state.structure.peakMagnitude, 2);
                Serial.print(" | Res Locked: ");
                Serial.print(state.structure.resonantFreqHz, 1);
                Serial.print(" Hz | Res E: ");
                Serial.println(state.structure.resonantBandEnergy, 2);
            }

            // Check if vibration energy is concentrated near resonant frequency
            // (bandEnergy catches strong in-band excitation even if a larger out-of-band peak exists)
            bool freqNearResonance = (state.structure.livePeakFreqHz > 0.0f &&
                                      fabsf(state.structure.livePeakFreqHz - state.structure.resonantFreqHz) <= 2.5f);
            bool resonanceExcited = (bandEnergy > 0.16f) || (freqNearResonance && peakMag > 0.115f);

            if (resonanceExcited) {
                if (state.structure.sustainedCycles < 10) {
                    state.structure.sustainedCycles++;
                }
            } else {
                if (state.structure.sustainedCycles > 0) {
                    state.structure.sustainedCycles--;
                }
            }

            // Hazard latch: 5 consecutive cycles (~400 ms) of sustained resonance excitation
            if (state.structure.sustainedCycles >= 5) {
                state.structure.resonanceHazard = true;
            } else if (state.structure.sustainedCycles == 0) {
                state.structure.resonanceHazard = false;
            }
        }
    }

    // Step 3: Slow-Path 256-pt Fine FFT for Structural Health Drift Detection (every 1000 ms)
    if (state.mode == MODE_MONITORING && _fineFftTimer.isReady() && _fft.isFineReady()) {
        float fineFreq = 0.0f, fineMag = 0.0f, fineEnergy = 0.0f;
        // Track peak locally around baselineFreqHz (+/-25%, min +/-1.5 Hz) to prevent mode switching
        float trackBandHz = fmaxf(1.5f, state.structure.baselineFreqHz * 0.25f);
        _fft.computeFine(fineFreq, fineMag, fineEnergy, state.structure.baselineFreqHz, trackBandHz, true);

        // Rejects < 2.0 Hz (above ~0.32 Hz gravity EMA cutoff; targets scaled rigs / >= 2 Hz modes, not 0.1-0.2 Hz full-scale cranes)
        bool fineValid = (fineFreq >= 2.0f && fineMag >= 0.02f && state.structure.baselineFreqHz > 1.0f);
        if (fineValid) {
            state.structure.finePeakFreqHz = fineFreq;
            state.structure.freqDriftPct = ((fineFreq - state.structure.baselineFreqHz) / state.structure.baselineFreqHz) * 100.0f;

            // Flag >= 10% downward frequency shift (~19% stiffness loss at constant mass; requires experimental validation under varying load/temp)
            if (state.structure.freqDriftPct <= -10.0f) {
                if (state.structure.driftCycles < 5) state.structure.driftCycles++;
            } else {
                if (state.structure.driftCycles > 0) state.structure.driftCycles--;
            }
        } else {
            if (state.structure.driftCycles > 0) state.structure.driftCycles--;
        }

        if (state.structure.driftCycles >= 2) {
            state.structure.driftWarning = true;
        } else if (state.structure.driftCycles == 0) {
            state.structure.driftWarning = false;
            if (!fineValid) {
                state.structure.finePeakFreqHz = 0.0f;
                state.structure.freqDriftPct = 0.0f;
            }
        }
    }

    return true;
}
