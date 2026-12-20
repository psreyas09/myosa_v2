/*
 * Sky-Mast - Handheld Smart Environmental & Structural Health Monitor
 * MYOSA ESP32 Platform
 * 
 * Module: Barometric Pressure & Experimental Pressure-Based Wind Estimator (BMP180)
 * File: barometer.cpp
 * Note: Experimental pressure-based wind estimation, not a validated anemometer.
 *       A single static BMP180 cannot reliably separate wind-induced pressure changes
 *       from ambient atmospheric fluctuations or altitude changes.
 */

#include "barometer.h"
#include <Wire.h>
#include <math.h>

#define AIR_DENSITY_RHO   1.225f // Standard dry air density at sea level (kg/m^3)
#define BMP180_ADDR       0x77
#define BMP180_REG_ID     0xD0
#define BMP180_REG_CALIB  0xAA
#define BMP180_REG_CTRL   0xF4
#define BMP180_REG_DATA   0xF6
#define BMP180_CMD_TEMP   0x2E
#define BMP180_OSS        3      // ULTRA_HIGH_RESOLUTION (~2-3 Pa RMS noise, 26 ms non-blocking wait)
#define BMP180_CMD_PRESS  (uint8_t)(0x34 | (BMP180_OSS << 6))
#define BMP180_TEMP_WAIT_MS  5
#define BMP180_PRESS_WAIT_MS 26

BarometerController::BarometerController()
    : _timer(150),
      _initialized(false),
      _calibValid(false),
      _lastReadTime(0),
      _baselinePressurePa(0.0f),
      _baselineInitialized(false),
      _galeCount(0),
      _convState(BARO_IDLE),
      _convStartMs(0),
      _rawUT(0),
      _ac1(0), _ac2(0), _ac3(0),
      _ac4(0), _ac5(0), _ac6(0),
      _b1(0), _b2(0), _mb(0), _mc(0), _md(0) {
}

bool BarometerController::writeControlReg(uint8_t val) {
    Wire.beginTransmission(BMP180_ADDR);
    Wire.write(BMP180_REG_CTRL);
    Wire.write(val);
    return (Wire.endTransmission(true) == 0);
}

bool BarometerController::readBytes(uint8_t reg, uint8_t *buf, size_t len) {
    Wire.beginTransmission(BMP180_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission(true) != 0) {
        return false;
    }
    if (Wire.requestFrom((uint8_t)BMP180_ADDR, len) != len) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        buf[i] = Wire.read();
    }
    return true;
}

bool BarometerController::readCalibration() {
    uint8_t chipId = 0;
    if (!readBytes(BMP180_REG_ID, &chipId, 1) || chipId != 0x55) {
        return false;
    }
    uint8_t raw[22];
    if (!readBytes(BMP180_REG_CALIB, raw, sizeof(raw))) {
        return false;
    }
    auto rd16 = [&](size_t idx) -> int16_t {
        return (int16_t)(((uint16_t)raw[idx] << 8) | raw[idx + 1]);
    };
    _ac1 = rd16(0);
    _ac2 = rd16(2);
    _ac3 = rd16(4);
    _ac4 = (uint16_t)rd16(6);
    _ac5 = (uint16_t)rd16(8);
    _ac6 = (uint16_t)rd16(10);
    _b1  = rd16(12);
    _b2  = rd16(14);
    _mb  = rd16(16);
    _mc  = rd16(18);
    _md  = rd16(20);

    // Sanity check against stuck 0x0000 / 0xFFFF reads
    return (_ac1 != 0 && _ac1 != -1 && _ac4 != 0 && _ac4 != 0xFFFF &&
            _ac5 != 0 && _ac5 != 0xFFFF && _ac6 != 0 && _ac6 != 0xFFFF);
}

bool BarometerController::compensate(int32_t ut, int32_t up, float &tempC, float &hpa) const {
    if (!_calibValid || ut <= 0 || up <= 0) {
        return false;
    }
    // Bosch BMP180 Datasheet Section 3.5 integer compensation
    int32_t x1 = ((ut - (int32_t)_ac6) * (int32_t)_ac5) >> 15;
    int32_t denom = x1 + (int32_t)_md;
    if (denom == 0) {
        return false;
    }
    int32_t x2 = ((int32_t)_mc << 11) / denom;
    int32_t b5 = x1 + x2;
    tempC = (float)((b5 + 8) >> 4) / 10.0f;

    int32_t b6 = b5 - 4000;
    x1 = ((int32_t)_b2 * ((b6 * b6) >> 12)) >> 11;
    x2 = ((int32_t)_ac2 * b6) >> 11;
    int32_t x3 = x1 + x2;
    int32_t b3 = ((((int32_t)_ac1 * 4 + x3) << BMP180_OSS) + 2) / 4;

    x1 = ((int32_t)_ac3 * b6) >> 13;
    x2 = ((int32_t)_b1 * ((b6 * b6) >> 12)) >> 16;
    x3 = ((x1 + x2) + 2) >> 2;
    uint32_t b4 = ((uint32_t)_ac4 * (uint32_t)(x3 + 32768)) >> 15;
    if (b4 == 0) {
        return false;
    }
    uint32_t b7 = ((uint32_t)up - (uint32_t)b3) * (uint32_t)(50000UL >> BMP180_OSS);

    int32_t p = (b7 < 0x80000000UL) ? (int32_t)((b7 * 2) / b4) : (int32_t)((b7 / b4) * 2);
    x1 = (p >> 8) * (p >> 8);
    x1 = (x1 * 3038) >> 16;
    x2 = (-7357 * p) >> 16;
    p = p + ((x1 + x2 + 3791) >> 4);
    hpa = (float)p / 100.0f;
    return true;
}

bool BarometerController::begin() {
    I2CGuard guard(40);
    if (guard.locked()) {
        _calibValid = readCalibration();
    } else {
        _calibValid = false;
    }
    _initialized = _calibValid;
    _baselinePressurePa = 0.0f;
    _baselineInitialized = false;
    _galeCount = 0;
    _convState = BARO_IDLE;
    _convStartMs = 0;
    _rawUT = 0;
    return _initialized;
}

bool BarometerController::isConnected() {
    return _baro.ping();
}

void BarometerController::resetWindAlert(SystemState &state) {
    _galeCount = 0;
    _baselineInitialized = false;
    state.wind.windSpeedMs = 0.0f;
    state.wind.windSpeedKmh = 0.0f;
    state.wind.dynamicPressurePa = 0.0f;
    state.wind.highWindWarning = false;
}

bool BarometerController::update(SystemState &state) {
    uint32_t now = millis();
    int32_t rawUP = 0;

    if (_convState == BARO_IDLE) {
        if (!_timer.isReady()) {
            return false;
        }
        I2CGuard guard(10);
        if (!guard.locked()) {
            return false;
        }
        if (!_calibValid) {
            _calibValid = readCalibration();
            _initialized = _calibValid;
            if (!_calibValid) {
                state.sensorStatus.baroOk = false;
                state.rapidAltWarning = false;
                state.wind.windSpeedMs = 0.0f;
                state.wind.windSpeedKmh = 0.0f;
                state.wind.dynamicPressurePa = 0.0f;
                state.wind.highWindWarning = false;
                return false;
            }
        }
        if (!writeControlReg(BMP180_CMD_TEMP)) {
            state.sensorStatus.baroOk = false;
            state.rapidAltWarning = false;
            state.wind.windSpeedMs = 0.0f;
            state.wind.windSpeedKmh = 0.0f;
            state.wind.dynamicPressurePa = 0.0f;
            state.wind.highWindWarning = false;
            return false;
        }
        _convStartMs = millis(); // Timestamp AFTER the I2C write finishes, not before I2CGuard wait
        _convState = BARO_WAIT_TEMP;
        return false; // Release I2CGuard during temperature conversion
    }

    if (_convState == BARO_WAIT_TEMP) {
        if ((now - _convStartMs) < BMP180_TEMP_WAIT_MS) {
            return false;
        }
        I2CGuard guard(10);
        if (!guard.locked()) {
            return false;
        }
        // Verify BMP180 SCO bit (bit 5 of 0xF4) has cleared before reading UT
        uint8_t ctrl = 0;
        if (!readBytes(BMP180_REG_CTRL, &ctrl, 1)) {
            _convState = BARO_IDLE;
            state.sensorStatus.baroOk = false;
            state.rapidAltWarning = false;
            state.wind.highWindWarning = false;
            return false;
        }
        if (ctrl & 0x20) {
            if ((millis() - _convStartMs) > 50) {
                _convState = BARO_IDLE;
                state.sensorStatus.baroOk = false;
                state.rapidAltWarning = false;
                state.wind.highWindWarning = false;
            }
            return false;
        }
        uint8_t tbuf[2];
        if (!readBytes(BMP180_REG_DATA, tbuf, 2) || !writeControlReg(BMP180_CMD_PRESS)) {
            _convState = BARO_IDLE;
            state.sensorStatus.baroOk = false;
            state.rapidAltWarning = false;
            state.wind.highWindWarning = false;
            return false;
        }
        _rawUT = (int32_t)(((uint16_t)tbuf[0] << 8) | tbuf[1]);
        _convStartMs = millis(); // Timestamp AFTER the I2C write finishes
        _convState = BARO_WAIT_PRESS;
        return false; // Release I2CGuard during OSS3 pressure conversion
    }

    // BARO_WAIT_PRESS
    if ((now - _convStartMs) < BMP180_PRESS_WAIT_MS) {
        return false;
    }
    {
        I2CGuard guard(10);
        if (!guard.locked()) {
            return false;
        }
        // Verify BMP180 SCO bit (bit 5 of 0xF4) has cleared before reading UP
        uint8_t ctrl = 0;
        if (!readBytes(BMP180_REG_CTRL, &ctrl, 1)) {
            _convState = BARO_IDLE;
            state.sensorStatus.baroOk = false;
            state.rapidAltWarning = false;
            state.wind.highWindWarning = false;
            return false;
        }
        if (ctrl & 0x20) {
            if ((millis() - _convStartMs) > 80) {
                _convState = BARO_IDLE;
                state.sensorStatus.baroOk = false;
                state.rapidAltWarning = false;
                state.wind.highWindWarning = false;
            }
            return false;
        }
        uint8_t pbuf[3];
        if (!readBytes(BMP180_REG_DATA, pbuf, 3)) {
            _convState = BARO_IDLE;
            state.sensorStatus.baroOk = false;
            state.rapidAltWarning = false;
            state.wind.highWindWarning = false;
            return false;
        }
        rawUP = (int32_t)((((uint32_t)pbuf[0] << 16) | ((uint32_t)pbuf[1] << 8) | pbuf[2]) >> (8 - BMP180_OSS));
    }
    _convState = BARO_IDLE;

    float hpa = 0.0f;
    float tempC = 0.0f;
    float altMeters = 0.0f;
    if (!compensate(_rawUT, rawUP, tempC, hpa) || !isfinite(hpa) || hpa <= 300.0f || hpa >= 1200.0f) {
        state.sensorStatus.baroOk = false;
        state.rapidAltWarning = false;
        state.wind.highWindWarning = false;
        return false;
    }
    state.sensorStatus.baroOk = true;

    // Compute pressure altitude directly from hPa (avoids a redundant blocking BMP180 conversion);
    // absolute value shifts with weather, while altitudeRate cancels static offset
    altMeters = 44330.0f * (1.0f - powf(hpa / 1013.25f, 1.0f / 5.255f));
    if (!isfinite(altMeters)) {
        state.sensorStatus.baroOk = false;
        state.rapidAltWarning = false;
        state.wind.highWindWarning = false;
        return false;
    }
    float pascal = hpa * 100.0f; // Exact pressure in Pascals (e.g. 101325.0 Pa)

    state.env.pressure = hpa;
    bool tempValid = isfinite(tempC) && tempC > -40.0f && tempC < 85.0f;
    if (tempValid) {
        state.env.temperature = tempC;
    }
    float usableTempC = tempValid ? tempC :
                        ((isfinite(state.env.temperature) && state.env.temperature > -40.0f && state.env.temperature < 85.0f)
                             ? state.env.temperature : 20.0f);

    // Smooth altitude reading using exponential low-pass filter (alpha = 0.30)
    if (!isfinite(state.env.altitude) || state.env.altitude == 0.0f) {
        state.env.altitude = altMeters;
    } else {
        state.env.altitude = 0.70f * state.env.altitude + 0.30f * altMeters;
    }

    // Step 1: Bernoulli Fluid Dynamics Wind Speed Estimation
    // Initialize baseline ambient atmospheric pressure on first valid read
    if (!_baselineInitialized || !isfinite(_baselinePressurePa) || _baselinePressurePa < 30000.0f) {
        _baselinePressurePa = pascal;
        _baselineInitialized = true;
    }

    // Slow adaptive baseline tracker to reject weather-driven pressure drift:
    // If pressure rises, adapt smoothly; if pressure drops (potential wind suction), adapt very slowly
    if (pascal > _baselinePressurePa) {
        _baselinePressurePa = 0.95f * _baselinePressurePa + 0.05f * pascal;
    } else {
        _baselinePressurePa = 0.998f * _baselinePressurePa + 0.002f * pascal;
    }

    // Dynamic Bernoulli pressure drop: delta P = P_baseline - P_instantaneous
    float deltaP = _baselinePressurePa - pascal;
    if (!isfinite(deltaP) || deltaP < 0.0f) deltaP = 0.0f;

    state.wind.dynamicPressurePa = deltaP;

    // Temperature-compensated air density: rho = P / (R_specific * T_kelvin)
    float tempK = usableTempC + 273.15f;
    if (!isfinite(tempK) || tempK < 220.0f || tempK > 340.0f) tempK = 293.15f;
    float airDensityRho = pascal / (287.05f * tempK);
    if (!isfinite(airDensityRho) || airDensityRho < 0.80f || airDensityRho > 1.50f) airDensityRho = AIR_DENSITY_RHO;

    // Fluid dynamics conversion: v = sqrt( (2 * deltaP) / rho )
    // Noise threshold: 6.0 Pa (~0.06 hPa) to ignore sensor quantization noise
    float rawWindMs = 0.0f;
    if (deltaP > 6.0f) {
        rawWindMs = sqrtf((2.0f * (deltaP - 6.0f)) / airDensityRho);
        if (!isfinite(rawWindMs)) rawWindMs = 0.0f;
    }

    // Exponential smoothing for steady wind speed readout
    if (!isfinite(state.wind.windSpeedMs)) state.wind.windSpeedMs = 0.0f;
    state.wind.windSpeedMs = 0.85f * state.wind.windSpeedMs + 0.15f * rawWindMs;
    state.wind.windSpeedKmh = state.wind.windSpeedMs * 3.6f;

    // High Wind / Gale Alert threshold: > 17.0 m/s (~61 km/h) with debounce
    if (state.wind.windSpeedMs > 17.0f) {
        if (_galeCount < 5) _galeCount++;
        if (_galeCount >= 5) {
            state.wind.highWindWarning = true;
        }
    } else {
        _galeCount = 0;
        state.wind.highWindWarning = false;
    }

    // Step 2: Rate of elevation change
    if (_lastReadTime > 0) {
        float dt = (now - _lastReadTime) / 1000.0f;
        if (dt > 0.05f) {
            float altDiff = state.env.altitude - state.env.prevAltitude;
            // Signed vertical speed (+ = climbing, - = descending)
            state.env.altitudeRate = altDiff / dt;

            // Rapid elevation alert if |rate| > 1.6 m/s
            if (state.motion.motionDetected && fabsf(state.env.altitudeRate) > 1.6f) {
                state.rapidAltWarning = true;
            } else {
                state.rapidAltWarning = false;
            }
        }
    }

    _lastReadTime = now;
    state.env.prevAltitude = state.env.altitude;

    return true;
}
