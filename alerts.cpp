/*
 * Sky-Mast - Handheld Smart Environmental & Structural Health Monitor
 * MYOSA ESP32 Platform
 * 
 * Module: Alerts, Prototype Relay Interlock & Actuator Control
 * File: alerts.cpp
 * Note: Software-driven I2C relay interlock (PCA9536) for prototype demonstration;
 *       certified fail-safe crane cutouts require hardware watchdog / redundant NO contactors.
 */

#include "alerts.h"
#include "barometer.h"
#include "imu.h"
#include <Preferences.h>

extern BarometerController g_baro;
extern IMUController g_imu;

AlertController::AlertController()
    : _alarmBlinkTimer(140),
      _multiBeepTimer(100),
      _blackBoxTimer(250),
      _initialized(false),
      _actuatorPresent(false),
      _toggleState(false),
      _beepOffTime(0),
      _remainingBeeps(0),
      _relayState(false) {
}

void AlertController::setBuzzerTone(uint16_t freq) {
    tone(BUZZER_PIN_D4, freq);
    tone(BUZZER_PIN_D12, freq);
    tone(BUZZER_PIN_D13, freq);
    tone(BUZZER_PIN_D27, freq);

    digitalWrite(BUZZER_PIN_D4, HIGH);
    digitalWrite(BUZZER_PIN_D12, HIGH);
    digitalWrite(BUZZER_PIN_D13, HIGH);
    digitalWrite(BUZZER_PIN_D27, HIGH);
}

void AlertController::stopBuzzerTone() {
    noTone(BUZZER_PIN_D4);
    noTone(BUZZER_PIN_D12);
    noTone(BUZZER_PIN_D13);
    noTone(BUZZER_PIN_D27);

    // Re-assert pinMode OUTPUT to un-route ESP32 LEDC PWM matrix channel
    pinMode(BUZZER_PIN_D4, OUTPUT);
    pinMode(BUZZER_PIN_D12, OUTPUT);
    pinMode(BUZZER_PIN_D13, OUTPUT);
    pinMode(BUZZER_PIN_D27, OUTPUT);

    digitalWrite(BUZZER_PIN_D4, LOW);
    digitalWrite(BUZZER_PIN_D12, LOW);
    digitalWrite(BUZZER_PIN_D13, LOW);
    digitalWrite(BUZZER_PIN_D27, LOW);
}

bool AlertController::begin() {
    pinMode(BUZZER_PIN_D4, OUTPUT);
    pinMode(BUZZER_PIN_D12, OUTPUT);
    pinMode(BUZZER_PIN_D13, OUTPUT);
    pinMode(BUZZER_PIN_D27, OUTPUT);

    stopBuzzerTone();

    _actuatorPresent = _actuator.ping();
    if (_actuatorPresent) {
        _actuator.setMode(AC_SWITCH_IO, IO_OUTPUT);
        _actuator.setMode(BUZZER_IO, IO_OUTPUT);
        _actuator.setMode(IO2, IO_OUTPUT);
        _actuator.setMode(IO3, IO_OUTPUT);

        _actuator.setState(AC_SWITCH_IO, IO_LOW); // Safe-off on boot until calibration & IMU check pass
        _actuator.setState(BUZZER_IO, IO_LOW);
        _actuator.setState(IO2, IO_LOW);
        _actuator.setState(IO3, IO_LOW);
    }

    _initialized = true;
    return true;
}

bool AlertController::isConnected() {
    return true;
}

void AlertController::triggerBeep(uint16_t durationMs) {
    setBuzzerTone(2500);
    if (_actuatorPresent) {
        I2CGuard guard(20);
        if (guard.locked()) _actuator.setState(BUZZER_IO, IO_HIGH);
    }
    _beepOffTime = millis() + durationMs;
}

void AlertController::triggerBuzzerBeeps(uint8_t count) {
    _remainingBeeps = count * 2; // ON and OFF phases
}

void AlertController::setRelayState(bool enable) {
    _relayState = enable;
    if (_actuatorPresent) {
        I2CGuard guard(20);
        if (guard.locked()) _actuator.setState(AC_SWITCH_IO, enable ? IO_HIGH : IO_LOW);
    }
}

void AlertController::processCommandChar(char c) {
    if (c == 'w' || c == 'W') return;

    Serial.print("MYOSA Command Received: ");
    Serial.println(c);

    switch (c) {
        case 'r':
        case 'R':
            setRelayState(true);
            break;
        case 'c':
        case 'C':
            setRelayState(false);
            break;
        case 'b':
        case 'B':
            triggerBuzzerBeeps(3);
            break;
        default:
            break;
    }
}

void AlertController::saveTripLogToNVS(const SystemState &state) {
    Preferences logPrefs;
    logPrefs.begin("skymast-log", false);
    logPrefs.putUChar("count", state.tripLogCount);
    logPrefs.putUChar("head", state.tripLogHead);
    logPrefs.putBytes("events", state.tripLog, sizeof(state.tripLog));
    logPrefs.putUChar("pt_cnt", state.frozenPreTripCount);
    logPrefs.putString("pt_rsn", state.frozenTripReason);
    logPrefs.putBytes("pt_buf", state.frozenPreTrip, sizeof(state.frozenPreTrip));
    logPrefs.end();
}

void AlertController::loadTripLog(SystemState &state) {
    Preferences logPrefs;
    logPrefs.begin("skymast-log", true);
    uint8_t count = logPrefs.getUChar("count", 0);
    uint8_t head = logPrefs.getUChar("head", 0);
    if (count > MAX_TRIP_LOG) count = MAX_TRIP_LOG;
    if (head >= MAX_TRIP_LOG) head = 0;
    size_t readLen = logPrefs.getBytes("events", state.tripLog, sizeof(state.tripLog));

    uint8_t ptCnt = logPrefs.getUChar("pt_cnt", 0);
    if (ptCnt > PRETRIP_SAMPLES) ptCnt = PRETRIP_SAMPLES;
    String ptRsn = logPrefs.getString("pt_rsn", "NONE");
    size_t ptLen = logPrefs.getBytes("pt_buf", state.frozenPreTrip, sizeof(state.frozenPreTrip));
    logPrefs.end();

    if (readLen == sizeof(state.tripLog)) {
        state.tripLogCount = count;
        state.tripLogHead = head;
    } else {
        state.tripLogCount = 0;
        state.tripLogHead = 0;
    }

    if (ptLen == sizeof(state.frozenPreTrip)) {
        state.frozenPreTripCount = ptCnt;
        strncpy(state.frozenTripReason, ptRsn.c_str(), sizeof(state.frozenTripReason) - 1);
        state.frozenTripReason[sizeof(state.frozenTripReason) - 1] = '\0';
    } else {
        state.frozenPreTripCount = 0;
        strncpy(state.frozenTripReason, "NONE", sizeof(state.frozenTripReason) - 1);
    }
}

void AlertController::clearTripLog(SystemState &state) {
    state.tripLogCount = 0;
    state.tripLogHead = 0;
    state.frozenPreTripCount = 0;
    strncpy(state.frozenTripReason, "NONE", sizeof(state.frozenTripReason) - 1);
    memset(state.tripLog, 0, sizeof(state.tripLog));
    memset(state.frozenPreTrip, 0, sizeof(state.frozenPreTrip));
    saveTripLogToNVS(state);
    triggerBeep(50);
    Serial.println("[LOG] Black-box event log cleared.");
}

void AlertController::freezePreTripBuffer(SystemState &state, const char* reason) {
    uint8_t cnt = state.preTripCount;
    if (cnt > PRETRIP_SAMPLES) cnt = PRETRIP_SAMPLES;
    uint8_t start = (state.preTripCount < PRETRIP_SAMPLES) ? 0 : state.preTripHead;
    for (uint8_t i = 0; i < cnt; i++) {
        uint8_t idx = (start + i) % PRETRIP_SAMPLES;
        state.frozenPreTrip[i] = state.preTripRing[idx];
    }
    state.frozenPreTripCount = cnt;
    strncpy(state.frozenTripReason, reason, sizeof(state.frozenTripReason) - 1);
    state.frozenTripReason[sizeof(state.frozenTripReason) - 1] = '\0';
}

void AlertController::logTripEvent(SystemState &state, const char* reason) {
    freezePreTripBuffer(state, reason);
    TripEvent &ev = state.tripLog[state.tripLogHead];
    ev.uptimeSec = state.uptimeSeconds;
    strncpy(ev.reason, reason, sizeof(ev.reason) - 1);
    ev.reason[sizeof(ev.reason) - 1] = '\0';
    ev.peakHz = (state.structure.livePeakFreqHz > 0.0f) ? state.structure.livePeakFreqHz : state.structure.finePeakFreqHz;
    ev.windMs = state.wind.windSpeedMs;
    ev.deflectionDeg = state.orientation.totalDeflection;

    state.tripLogHead = (state.tripLogHead + 1) % MAX_TRIP_LOG;
    if (state.tripLogCount < MAX_TRIP_LOG) {
        state.tripLogCount++;
    }
    saveTripLogToNVS(state);
}

void AlertController::resetTrip(SystemState &state) {
    state.tripLatched = false;
    state.manualEstop = false;
    state.structure.resonanceHazard = false;
    state.structure.sustainedCycles = 0;
    state.highTiltWarning = false;
    state.preWarning = false;
    strncpy(state.preWarnReason, "NONE", sizeof(state.preWarnReason) - 1);
    state.preWarnReason[sizeof(state.preWarnReason) - 1] = '\0';
    g_baro.resetWindAlert(state);
    g_imu.resetFFT();
    strncpy(state.tripReason, "NONE", sizeof(state.tripReason) - 1);
    state.tripReason[sizeof(state.tripReason) - 1] = '\0';
    state.mode = MODE_MONITORING;
    state.mastInterlockEngaged = true;
    setRelayState(true);
    triggerBeep(80);
    Serial.println("[SAFETY] Latched trip acknowledged and reset.");
}

void AlertController::triggerEstop(SystemState &state) {
    state.manualEstop = true;
    if (!state.tripLatched) {
        state.tripLatched = true;
        state.mode = MODE_SHUTDOWN;
        strncpy(state.tripReason, "E-STOP", sizeof(state.tripReason) - 1);
        state.tripReason[sizeof(state.tripReason) - 1] = '\0';
        logTripEvent(state, "E-STOP");
    }
    state.mastInterlockEngaged = false;
    setRelayState(false);
    triggerBuzzerBeeps(2);
    Serial.println("[SAFETY] MANUAL E-STOP TRIGGERED!");
}

bool AlertController::update(SystemState &state) {
    // Record 4 Hz rolling pre-trip black-box samples while operating normally
    if (!state.tripLatched && _blackBoxTimer.isReady()) {
        BlackBoxSample &s = state.preTripRing[state.preTripHead];
        s.uptimeMs = millis();
        s.peakHz = (state.structure.livePeakFreqHz > 0.0f) ? state.structure.livePeakFreqHz : state.structure.finePeakFreqHz;
        s.windMs = state.wind.windSpeedMs;
        s.deflectionDeg = state.orientation.totalDeflection;
        state.preTripHead = (state.preTripHead + 1) % PRETRIP_SAMPLES;
        if (state.preTripCount < PRETRIP_SAMPLES) {
            state.preTripCount++;
        }
    }

    static uint32_t lastActPingMs = 0;
    uint32_t nowMs = millis();
    if (nowMs - lastActPingMs >= 500) {
        I2CGuard guard(20);
        if (guard.locked()) {
            _actuatorPresent = _actuator.ping();
            lastActPingMs = nowMs;
        }
    }
    state.sensorStatus.actuatorOk = _actuatorPresent;

    // Check severe tilt / deflection warning (>15 deg total deflection or >45 deg tilt)
    // Suppressed during MODE_CALIBRATING so tap-test impacts don't trip HIGH TILT
    if (state.mode != MODE_CALIBRATING && state.sensorStatus.imuOk) {
        if (state.orientation.totalDeflection > 15.0f || 
            fabsf(state.orientation.tiltX) > 45.0f || 
            fabsf(state.orientation.tiltY) > 45.0f) {
            state.highTiltWarning = true;
        } else {
            state.highTiltWarning = false;
    state.preWarning = false;
    strncpy(state.preWarnReason, "NONE", sizeof(state.preWarnReason) - 1);
    state.preWarnReason[sizeof(state.preWarnReason) - 1] = '\0';
        }
    } else {
        state.highTiltWarning = false;
    state.preWarning = false;
    strncpy(state.preWarnReason, "NONE", sizeof(state.preWarnReason) - 1);
    state.preWarnReason[sizeof(state.preWarnReason) - 1] = '\0';
    }

    // Determine if any critical safety hazard is active
    // During MODE_CALIBRATING, only manual E-Stop can lock down the system
    bool hazardActive = state.manualEstop;
    // Experimental BMP180 wind estimate is kept advisory-only (pre-warning) rather than tripping the relay
    if (state.mode != MODE_CALIBRATING) {
        hazardActive = hazardActive ||
                       state.structure.resonanceHazard ||
                       state.highTiltWarning;
    }

    // Tier-1 Pre-Warning evaluation (non-latching, relay stays active)
    static uint32_t lastPreWarnBeepMs = 0;
    bool preWarn = false;
    const char *pwReason = "NONE";
    if (!hazardActive && !state.tripLatched && state.mode == MODE_MONITORING) {
        if (state.sensorStatus.imuOk && state.orientation.totalDeflection >= 10.0f) {
            preWarn = true;
            pwReason = "PRE-TILT (>10 deg)";
        } else if (state.sensorStatus.baroOk && state.wind.highWindWarning) {
            preWarn = true;
            pwReason = "EXP WIND (>17 m/s)";
        } else if (state.sensorStatus.baroOk && state.wind.windSpeedMs >= 12.0f) {
            preWarn = true;
            pwReason = "PRE-WIND (>12 m/s)";
        } else if (state.sensorStatus.imuOk && state.motion.peakG >= 0.80f) {
            preWarn = true;
            pwReason = "HIGH SHOCK (>0.8g)";
        }
    }
    state.preWarning = preWarn;
    strncpy(state.preWarnReason, pwReason, sizeof(state.preWarnReason) - 1);
    state.preWarnReason[sizeof(state.preWarnReason) - 1] = '\0';
    if (preWarn && (millis() - lastPreWarnBeepMs >= 4000)) {
        lastPreWarnBeepMs = millis();
        triggerBeep(45);
    }

    if (hazardActive && !state.tripLatched) {
        state.tripLatched = true;
        state.mode = MODE_SHUTDOWN;
        const char *reason = "HAZARD";
        if (state.manualEstop) reason = "E-STOP";
        else if (state.structure.resonanceHazard) reason = "RESONANCE";
        else if (state.wind.highWindWarning) reason = "HIGH WIND";
        else if (state.highTiltWarning) reason = "HIGH TILT";

        strncpy(state.tripReason, reason, sizeof(state.tripReason) - 1);
        state.tripReason[sizeof(state.tripReason) - 1] = '\0';
        logTripEvent(state, reason);
        Serial.print("[SAFETY] TRIP LATCHED: ");
        Serial.println(reason);
    }

    // Autonomous Safety Interlock Action (latched until manual reset):
    if (state.tripLatched) {
        state.mastInterlockEngaged = false; // Interlock TRIP
        _relayState = false;
        if (_actuatorPresent) {
            _actuator.setState(AC_SWITCH_IO, IO_LOW); // Cut crane power
        }

        if (hazardActive) {
            // Pulse audio siren while physical hazard persists
            if (_alarmBlinkTimer.isReady()) {
                _toggleState = !_toggleState;
                if (_toggleState) {
                    uint16_t freq = 2600;
                    if (state.structure.resonanceHazard) freq = 2900;
                    else if (state.wind.highWindWarning) freq = 2300;
                    setBuzzerTone(freq);
                } else {
                    stopBuzzerTone();
                }

                if (_actuatorPresent) {
                    _actuator.setState(BUZZER_IO, _toggleState ? IO_HIGH : IO_LOW);
                }
            }
        } else {
            stopBuzzerTone();
            if (_actuatorPresent) {
                _actuator.setState(BUZZER_IO, IO_LOW);
            }
        }
        return true;
    } else {
        state.mastInterlockEngaged = true; // Normal operational state
        if (_actuatorPresent) {
            _actuator.setState(AC_SWITCH_IO, _relayState ? IO_HIGH : IO_LOW);
        }

        // Handle one-shot beeps
        if (_beepOffTime > 0 && millis() >= _beepOffTime) {
            _beepOffTime = 0;
            if (_remainingBeeps == 0) {
                stopBuzzerTone();
                if (_actuatorPresent) _actuator.setState(BUZZER_IO, IO_LOW);
            }
        }

        // Handle multi-beep sequencer
        if (_remainingBeeps > 0 && _multiBeepTimer.isReady()) {
            _remainingBeeps--;
            if (_remainingBeeps % 2 != 0) {
                setBuzzerTone(2500);
                if (_actuatorPresent) _actuator.setState(BUZZER_IO, IO_HIGH);
            } else {
                stopBuzzerTone();
                if (_actuatorPresent) _actuator.setState(BUZZER_IO, IO_LOW);
            }
        }

        if (_beepOffTime == 0 && _remainingBeeps == 0) {
            stopBuzzerTone();
            if (_actuatorPresent) {
                _actuator.setState(BUZZER_IO, IO_LOW);
            }
        }
    }

    return false;
}
