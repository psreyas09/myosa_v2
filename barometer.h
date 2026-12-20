/*
 * Sky-Mast - Handheld Smart Environmental & Structural Health Monitor
 * MYOSA ESP32 Platform
 * 
 * Module: Barometric Pressure & Experimental Pressure-Based Wind Estimator (BMP180)
 * File: barometer.h
 */

#ifndef BAROMETER_H
#define BAROMETER_H

#include <BarometricPressure.h>
#include "utils.h"

class BarometerController {
public:
    BarometerController();
    bool begin();
    bool update(SystemState &state);
    bool isConnected();
    void resetWindAlert(SystemState &state);

private:
    enum ConvState : uint8_t {
        BARO_IDLE = 0,
        BARO_WAIT_TEMP,
        BARO_WAIT_PRESS
    };

    BarometricPressure _baro;
    NonBlockingTimer _timer; // 150 ms sampling rate
    bool _initialized;
    bool _calibValid;
    uint32_t _lastReadTime;
    float _baselinePressurePa;
    bool _baselineInitialized;
    uint8_t _galeCount;

    // Non-blocking BMP180 conversion state (avoids holding I2CGuard across delays)
    ConvState _convState;
    uint32_t _convStartMs;
    int32_t _rawUT;

    // BMP180 factory calibration coefficients (EEPROM 0xAA..0xBF)
    int16_t _ac1, _ac2, _ac3;
    uint16_t _ac4, _ac5, _ac6;
    int16_t _b1, _b2, _mb, _mc, _md;

    bool readCalibration();
    bool writeControlReg(uint8_t val);
    bool readBytes(uint8_t reg, uint8_t *buf, size_t len);
    bool compensate(int32_t ut, int32_t up, float &tempC, float &hpa) const;
};

#endif // BAROMETER_H
