/*
 * Sky-Mast - Handheld Smart Environmental & Structural Health Monitor
 * MYOSA ESP32 Platform
 * 
 * Module: Inertial Measurement Unit (MPU6050) & Structural Vibration Engine
 * File: imu.h
 */

#ifndef IMU_H
#define IMU_H

#include <AccelAndGyro.h>
#include "utils.h"
#include "fft_analyzer.h"

class IMUController {
public:
    IMUController();
    bool begin();
    bool update(SystemState &state);
    bool isConnected();
    void resetFFT();

private:
    AccelAndGyro _ag;
    StructuralFFTAnalyzer _fft;
    NonBlockingTimer _sampleTimer;  // 10 ms (100 Hz) IMU sampling timer
    NonBlockingTimer _fftTimer;     // 80 ms fast 64-pt FFT evaluation timer
    NonBlockingTimer _fineFftTimer; // 1000 ms slow 256-pt FFT drift timer
    bool _initialized;
    uint32_t _lastSampleUs;

    // Stationary gyro zero-rate bias estimation
    float _gyroBiasX, _gyroBiasY, _gyroBiasZ;
    float _gyroBiasSumX, _gyroBiasSumY, _gyroBiasSumZ;
    uint16_t _gyroBiasCount;
    bool _gyroBiasReady;

    // High-pass gravity baseline & per-axis vibration energy for cancellation-free FFT input
    bool _baseInit;
    float _gBaseX, _gBaseY, _gBaseZ;
    float _ex, _ey, _ez;
    uint8_t _domAxis;

    // Strongest tap-test peak tracking during calibration
    uint32_t _lastCalStartMs;
    float _calBestMag;

    // RMS G (64-sample ring), 1s Peak-hold G, and Schmitt-trigger fatigue cycles
    float _dynSqBuf[64];
    float _dynSqSum;
    uint8_t _dynSqIdx;
    uint8_t _dynSqCount;
    float _peakHoldG;
    uint32_t _peakHoldUntilMs;
    bool _cycleHigh;

    // Tap-test ring-down damping ratio estimation
    float _calTapPeakG;
    uint32_t _calTapPeakMs;
    float _envWindowMaxG;
    uint8_t _envSamples;
    bool _calDecayDone;
};

#endif // IMU_H
