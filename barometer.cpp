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
#include <math.h>

#define AIR_DENSITY_RHO 1.225f // Standard dry air density at sea level (kg/m^3)

BarometerController::BarometerController()
    : _timer(150),
      _initialized(false),
      _lastReadTime(0),
      _baselinePressurePa(0.0f),
      _baselineInitialized(false),
      _galeCount(0) {
}

bool BarometerController::begin() {
    _initialized = _baro.begin();
    if (!_initialized) {
        _initialized = _baro.ping();
    }
    if (_initialized) {
        // Cut BMP180 RMS noise from ~6 Pa (OSS0) to ~4 Pa (OSS2)
        _baro.setAccuracyMode(HIGH_RESOLUTION);
    }
    _baselinePressurePa = 0.0f;
    _baselineInitialized = false;
    _galeCount = 0;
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
    if (!_timer.isReady()) {
        return false;
    }

    float hpa = 1013.25f;
    float tempC = 25.0f;
    float altMeters = 0.0f;

    {
        I2CGuard guard(40);
        if (!guard.locked()) {
            return false;
        }

        bool connected = _baro.ping();
        if (!connected) {
            state.sensorStatus.baroOk = false;
            state.rapidAltWarning = false;
            state.wind.windSpeedMs = 0.0f;
            state.wind.windSpeedKmh = 0.0f;
            state.wind.dynamicPressurePa = 0.0f;
            state.wind.highWindWarning = false;
            return false;
        }

        // Read barometric pressure in hPa (mbar) and calculate actual Pascals (1 hPa = 100 Pa)
        hpa = _baro.getPressureBar(false);
        if (!isfinite(hpa) || hpa <= 300.0f || hpa >= 1200.0f) {
            // Fallback if getPressureBar reading is invalid
            float rawPa = (float)_baro.getPressure();
            if (isfinite(rawPa) && rawPa > 30000.0f && rawPa < 120000.0f) {
                hpa = rawPa / 100.0f;
            } else {
                // Mark sensor unhealthy & clear stale warnings rather than leaving baroOk=true
                state.sensorStatus.baroOk = false;
                state.rapidAltWarning = false;
                state.wind.highWindWarning = false;
                return false;
            }
        }

        // Read ambient temperature in °C
        tempC = _baro.getTempC(false);
        state.sensorStatus.baroOk = true;
    }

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
    uint32_t now = millis();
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
