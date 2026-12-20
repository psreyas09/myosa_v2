/*
 * Sky-Mast - Handheld Smart Environmental & Structural Health Monitor
 * MYOSA ESP32 Platform
 * 
 * Module: Utilities & Data Definitions
 * File: utils.h
 */

#ifndef UTILS_H
#define UTILS_H

#include <Arduino.h>
#include <math.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Operational System Modes
enum SystemMode {
    MODE_CALIBRATING,  // Startup Tap-Test mode to identify mast natural resonant frequency
    MODE_MONITORING,   // Active real-time structural auditing & safety monitoring
    MODE_SHUTDOWN      // Safety interlock triggered / Crane operations locked
};

// Sensor Connection Status Structure
struct SensorStatus {
    bool imuOk = false;
    bool baroOk = false;
    bool gestureOk = false;
    bool actuatorOk = false;
};

// Environmental Sensor Measurements
struct EnvironmentalData {
    float altitude = 0.0f;       // Altitude in meters (m)
    float pressure = 0.0f;       // Air pressure in Hectopascals (hPa)
    float temperature = 0.0f;    // Temperature in Degrees Celsius (°C)
    float prevAltitude = 0.0f;   // Previous altitude reading for rate measurement
    float altitudeRate = 0.0f;   // Altitude change rate in m/s
};

// Structural Fluid Dynamics Wind Data (Bernoulli Pressure Drop Model)
struct WindData {
    float windSpeedMs = 0.0f;        // Estimated wind speed in m/s
    float windSpeedKmh = 0.0f;       // Wind speed in km/h
    float dynamicPressurePa = 0.0f;  // Differential Bernoulli stagnation pressure drop (Pa)
    bool highWindWarning = false;    // Wind speed > 17.0 m/s (~60 km/h)
};

// Orientation Measurements
struct OrientationData {
    float pitch = 0.0f;          // Pitch angle (-180° to 180°)
    float roll = 0.0f;           // Roll angle (-180° to 180°)
    float tiltX = 0.0f;          // Tilt X axis angle (degrees)
    float tiltY = 0.0f;          // Tilt Y axis angle (degrees)
    float tiltZ = 0.0f;          // Tilt Z axis angle (degrees)
    float totalDeflection = 0.0f;// Total 2D angular deflection vector (sqrt(Pitch^2 + Roll^2))
};

// Motion Data Measurements
struct MotionData {
    float accelX = 0.0f;         // Acceleration X (g)
    float accelY = 0.0f;         // Acceleration Y (g)
    float accelZ = 0.0f;         // Acceleration Z (g)
    float gyroX = 0.0f;          // Gyroscope X (°/s)
    float gyroY = 0.0f;          // Gyroscope Y (°/s)
    float gyroZ = 0.0f;          // Gyroscope Z (°/s)
    float rmsG = 0.0f;           // Rolling RMS dynamic acceleration (g)
    float peakG = 0.0f;          // 1-second peak-held dynamic shock (g)
    bool motionDetected = false; // MPU6050 motion detection status
};

// Structural Frequency & FFT Resonance Analysis Data
struct StructuralFrequencyData {
    float resonantFreqHz = 12.5f;    // Natural resonant frequency locked from Tap-Test
    float baselineFreqHz = 12.5f;    // Flash-persisted baseline resonant frequency
    float livePeakFreqHz = 0.0f;     // Real-time dominant vibration frequency (64-pt fast FFT)
    float finePeakFreqHz = 0.0f;     // High-resolution vibration frequency (256-pt slow FFT)
    float peakMagnitude = 0.0f;      // Real-time peak FFT magnitude
    float resonantBandEnergy = 0.0f; // Energy integrated within resonant band (f_res +/- 2.5 Hz)
    float freqDriftPct = 0.0f;       // % shift of finePeakFreqHz vs baselineFreqHz (mass/temp-sensitive; requires validation)
    bool tapDetected = false;        // Tap-test excitation captured during calibration
    uint8_t sustainedCycles = 0;     // Sustained vibration cycles near resonant band
    uint8_t driftCycles = 0;         // Consecutive slow-FFT windows showing downward drift
    bool resonanceHazard = false;    // Critical structural resonance condition
    bool driftWarning = false;       // Experimental >=10% frequency-drop indicator (~19% stiffness loss at constant mass)
    float dampingRatio = 0.0f;       // Tap-test modal damping ratio zeta (0 = too fast / N/A)
    float decayTimeSec = 0.0f;       // Ring-down decay time from peak to 25% (s)
    uint32_t fatigueCycles = 0;      // NVS-persisted +/-0.25g sway activity / cyclic-load count (not rainflow fatigue damage)
};

#define MAX_TRIP_LOG 10
#define PRETRIP_SAMPLES 20 // 5.0 seconds @ 4 Hz (250 ms)

struct BlackBoxSample {
    uint32_t uptimeMs = 0;
    float peakHz = 0.0f;
    float windMs = 0.0f;
    float deflectionDeg = 0.0f;
};

struct TripEvent {
    uint32_t uptimeSec = 0;
    char reason[20] = "";
    float peakHz = 0.0f;
    float windMs = 0.0f;
    float deflectionDeg = 0.0f;
};

// Global Application State Container
struct SystemState {
    SystemMode mode = MODE_CALIBRATING;
    uint32_t calibrationStartMs = 0;
    uint32_t calibrationDurationMs = 5000; // 5.0 second tap-test window

    SensorStatus sensorStatus;
    EnvironmentalData env;
    WindData wind;
    OrientationData orientation;
    MotionData motion;
    StructuralFrequencyData structure;

    float proxValue = 0.0f;
    char lastGestureStr[16] = "";

    uint8_t currentPage = 1;      // Active page index (1..3)
    static constexpr uint8_t totalPages = 3; // Total active pages (Level Bubble, Wind/Env, FFT Resonance)
    bool autoCyclePages = false;  // Auto-cycling disabled by default (use MYOSA board button to switch)

    bool highTiltWarning = false;    // Severe mast tilt > 45° or deflection > 15°
    bool rapidAltWarning = false;    // Altitude changing rapidly (>1.5 m/s)
    bool preWarning = false;         // Tier-1 pre-warning (non-latching, relay stays active)
    char preWarnReason[24] = "NONE"; // Active pre-warning reason
    bool mastInterlockEngaged = true;// Crane power active (true) vs Safety lockout cut (false)
    bool tripLatched = false;        // Safety trip latched until manual reset/acknowledge
    bool manualEstop = false;        // Manual E-stop triggered (2s button hold or web)
    uint8_t estopHoldPct = 0;        // 0..100% progress for 2-second E-stop button hold
    char tripReason[24] = "NONE";    // Active/latched trip reason

    TripEvent tripLog[MAX_TRIP_LOG]; // Rolling black-box event log
    uint8_t tripLogCount = 0;
    uint8_t tripLogHead = 0;

    BlackBoxSample preTripRing[PRETRIP_SAMPLES];
    uint8_t preTripHead = 0;
    uint8_t preTripCount = 0;
    BlackBoxSample frozenPreTrip[PRETRIP_SAMPLES];
    uint8_t frozenPreTripCount = 0;
    char frozenTripReason[24] = "NONE";

    bool bleActive = true;        // BLE status flag
    bool bleConnected = false;     // BLE connection status flag
    bool wifiActive = false;      // Wi-Fi status flag
    uint32_t lastLoopTime = 0;    // Timestamp of last execution loop
    uint32_t uptimeSeconds = 0;   // System uptime in seconds
};

// Non-blocking Timer Class using millis()
class NonBlockingTimer {
public:
    NonBlockingTimer(uint32_t intervalMs = 100);
    void setInterval(uint32_t intervalMs);
    bool isReady();
    void reset();

private:
    uint32_t _interval;
    uint32_t _previousMillis;
};

// Utility Math & String Helpers
float calculatePitch(float accelX, float accelY, float accelZ);
float calculateRoll(float accelX, float accelY, float accelZ);
void formatFloat(float value, char* buffer, size_t bufferLen, uint8_t decimals = 1);

// Thread-safe I2C Bus Mutex Guard
extern SemaphoreHandle_t g_i2cMutex;
void initI2CMutex();

// Thread-safe Shared SystemState Mutex Guard
extern SemaphoreHandle_t g_stateMutex;
void initStateMutex();

struct StateGuard {
    bool _locked;
    explicit StateGuard(uint32_t timeoutMs = 20) : _locked(false) {
        if (g_stateMutex) {
            _locked = (xSemaphoreTake(g_stateMutex, pdMS_TO_TICKS(timeoutMs)) == pdTRUE);
        } else {
            _locked = true;
        }
    }
    ~StateGuard() {
        if (_locked && g_stateMutex) {
            xSemaphoreGive(g_stateMutex);
        }
    }
    bool locked() const { return _locked; }
};

struct I2CGuard {
    bool _locked;
    explicit I2CGuard(uint32_t timeoutMs = 40) : _locked(false) {
        if (g_i2cMutex) {
            _locked = (xSemaphoreTake(g_i2cMutex, pdMS_TO_TICKS(timeoutMs)) == pdTRUE);
        } else {
            _locked = true;
        }
    }
    ~I2CGuard() {
        if (_locked && g_i2cMutex) {
            xSemaphoreGive(g_i2cMutex);
        }
    }
    bool locked() const { return _locked; }
};

#endif // UTILS_H
