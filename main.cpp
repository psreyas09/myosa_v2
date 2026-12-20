/*
 * Sky-Mast - Handheld Smart Environmental & Structural Health Monitor
 * MYOSA ESP32 Platform
 * 
 * Module: Main Application Controller
 * File: main.cpp
 */

#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <esp_task_wdt.h>

#include "utils.h"
#include "display.h"
#include "imu.h"
#include "barometer.h"
#include "gesture.h"
#include "alerts.h"
#include "bt.h"
#include "web_dashboard.h"

// MYOSA Onboard Tactile Button (BOOT / USER Button on GPIO 0)
#define ONBOARD_BUTTON_PIN 0

// Set to 1 to enable Bluetooth Classic SPP alongside Wi-Fi (uses ~110KB RAM & shares 2.4GHz radio)
#define ENABLE_BT_SPP 0

// Global System Objects
SystemState g_systemState;
DisplayController g_display;
IMUController g_imu;
BarometerController g_baro;
GestureController g_gesture;
AlertController g_alerts;
BTController g_bt;
WebDashboardController g_web;

static void imuSamplingTask(void *pvParams) {
    TickType_t lastWake = xTaskGetTickCount();
    static SystemState localState;
    for (;;) {
        uint32_t startCycles = 0;
        {
            StateGuard guard(5);
            if (guard.locked()) {
                localState.mode = g_systemState.mode;
                localState.calibrationStartMs = g_systemState.calibrationStartMs;
                localState.structure.baselineFreqHz = g_systemState.structure.baselineFreqHz;
                localState.structure.resonantFreqHz = g_systemState.structure.resonantFreqHz;
                localState.structure.dampingRatio = g_systemState.structure.dampingRatio;
                localState.structure.decayTimeSec = g_systemState.structure.decayTimeSec;
                localState.structure.tapDetected = g_systemState.structure.tapDetected;
                localState.structure.sustainedCycles = g_systemState.structure.sustainedCycles;
                localState.structure.resonanceHazard = g_systemState.structure.resonanceHazard;
                localState.structure.driftCycles = g_systemState.structure.driftCycles;
                localState.structure.driftWarning = g_systemState.structure.driftWarning;
                localState.structure.fatigueCycles = g_systemState.structure.fatigueCycles;
                startCycles = localState.structure.fatigueCycles;
            }
        }

        if (g_imu.update(localState)) {
            uint32_t addedCycles = (localState.structure.fatigueCycles >= startCycles)
                                   ? (localState.structure.fatigueCycles - startCycles)
                                   : 0;
            StateGuard guard(5);
            if (guard.locked()) {
                g_systemState.sensorStatus.imuOk = localState.sensorStatus.imuOk;
                g_systemState.orientation = localState.orientation;
                g_systemState.motion = localState.motion;
                uint32_t curFatigue = g_systemState.structure.fatigueCycles;
                g_systemState.structure = localState.structure;
                g_systemState.structure.fatigueCycles = curFatigue + addedCycles;
            }
        }
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(10));
    }
}

void skyMastSetup() {
    Serial.begin(115200);
    delay(100);
    Serial.println("\n=======================================================");
    Serial.println("  SKY-MAST: SMART CRANE & STRUCTURE SAFETY AUDITOR     ");
    Serial.println("=======================================================");

    // Initialize Onboard Button (GPIO 0 with Internal Pullup)
    pinMode(ONBOARD_BUTTON_PIN, INPUT_PULLUP);

    // Initialize I2C Bus at 400 kHz Fast Mode for high-speed IMU & OLED transfers
    Wire.begin();
    Wire.setClock(400000);
    initI2CMutex();
    initStateMutex();

    // Step 1: Initialize OLED Display
    Serial.print("Initializing OLED Display... ");
    bool displayOk = g_display.begin();
    if (displayOk) {
        Serial.println("OK");
        g_display.showStartupScreen();
    } else {
        Serial.println("FAILED!");
    }

    // Step 2: Initialize Sensors & Processing Engines
    Serial.print("Initializing MPU6050 100Hz IMU & FFT Vibration Engine... ");
    g_systemState.sensorStatus.imuOk = g_imu.begin();
    Serial.println(g_systemState.sensorStatus.imuOk ? "OK" : "ERROR / NOT FOUND");

    Serial.print("Initializing BMP180 Bernoulli Fluid Dynamics Barometer... ");
    g_systemState.sensorStatus.baroOk = g_baro.begin();
    Serial.println(g_systemState.sensorStatus.baroOk ? "OK" : "ERROR / NOT FOUND");

    Serial.print("Initializing Gesture Fallback Controller... ");
    g_systemState.sensorStatus.gestureOk = g_gesture.begin();
    Serial.println("BYPASS / MANUAL BUTTON MODE");

    Serial.print("Initializing PCA9536 Safety Interlock & Actuator Board... ");
    g_systemState.sensorStatus.actuatorOk = g_alerts.begin();
    Serial.println(g_systemState.sensorStatus.actuatorOk ? "OK" : "STANDBY / DIRECT GPIO");
    g_alerts.loadTripLog(g_systemState);

    // Step 3: Initialize Bluetooth SPP Telemetry (optional; disabled when Wi-Fi Dashboard is primary)
#if ENABLE_BT_SPP
    Serial.print("Initializing MYOSA Bluetooth SPP Telemetry (MYOSA_1)... ");
    g_systemState.bleActive = g_bt.begin("MYOSA_1");
    Serial.println(g_systemState.bleActive ? "OK (Broadcasting)" : "FAILED");
#else
    g_systemState.bleActive = false;
    Serial.println("Bluetooth SPP disabled (Wi-Fi Web Dashboard active).");
#endif

    // Step 3b: Initialize Wi-Fi & Local Web Dashboard Server
    Serial.println("Initializing Wi-Fi & Web Dashboard (Port 80)...");
    g_web.begin(g_systemState, g_alerts);

    // Step 4: Load persisted resonant frequency baseline from NVS & start Tap-Test
    Preferences calPrefs;
    calPrefs.begin("skymast-cal", true);
    float savedFreq = calPrefs.getFloat("f_res", 12.5f);
    uint32_t savedFatigue = calPrefs.getULong("fatigue", 0);
    calPrefs.end();

    g_systemState.mode = MODE_CALIBRATING;
    g_systemState.calibrationStartMs = millis();
    g_systemState.calibrationDurationMs = 5000; // 5.0 seconds window
    g_systemState.structure.baselineFreqHz = savedFreq;
    g_systemState.structure.resonantFreqHz = savedFreq;
    g_systemState.structure.fatigueCycles = savedFatigue;
    g_systemState.mastInterlockEngaged = false; // Safe-off until IMU verified & calibration completes
    g_systemState.autoCyclePages = false; // Default: Manual page control via board button

    // Enable hardware task watchdog on loopTask & start dedicated 100 Hz IMU task only if IMU initialized
    esp_task_wdt_add(NULL);
    if (g_systemState.sensorStatus.imuOk) {
        xTaskCreatePinnedToCore(imuSamplingTask, "Imu100HzTask", 6144, nullptr, 3, nullptr, 1);
    } else {
        g_systemState.mode = MODE_SHUTDOWN;
        g_systemState.tripLatched = true;
        strncpy(g_systemState.tripReason, "IMU INIT FAULT", sizeof(g_systemState.tripReason) - 1);
        g_systemState.tripReason[sizeof(g_systemState.tripReason) - 1] = '\0';
        g_alerts.setRelayState(false);
        Serial.println("[SAFETY] IMU initialization failed! Relay locked OFF; IMU task not started.");
    }
    esp_task_wdt_add(NULL);

    // Play startup chirp
    g_alerts.triggerBeep(120);

    Serial.println("\n[SYSTEM] Entering 5.0s Tap-Test Calibration Mode...");
    Serial.println("[SYSTEM] Tap or excite the structure to lock natural resonant frequency.");
    Serial.println("[CONTROLS] Press MYOSA Board BOOT Button to skip pages, or send 'n', 'p', '1'..'3' via Serial");
    Serial.println("[WIFI] To configure router Wi-Fi via Serial, send: WIFI:YourSSID,YourPassword\n");
}

void skyMastLoop() {
    uint32_t now = millis();
    SystemState dispSnap;
    bool dispValid = false;
    {
        StateGuard guard(25);
        if (guard.locked()) {
            g_systemState.lastLoopTime = now;
            g_systemState.uptimeSeconds = now / 1000;

            // Step 1: Manage Calibration to Monitoring State Transition
            if (g_systemState.mode == MODE_CALIBRATING) {
                if (now - g_systemState.calibrationStartMs >= g_systemState.calibrationDurationMs) {
                    g_systemState.mode = MODE_MONITORING;
                    if (g_systemState.structure.tapDetected) {
                        g_systemState.structure.baselineFreqHz = g_systemState.structure.resonantFreqHz;
                        Preferences calPrefs;
                        calPrefs.begin("skymast-cal", false);
                        calPrefs.putFloat("f_res", g_systemState.structure.baselineFreqHz);
                        calPrefs.end();
                        Serial.print("[NVS] Saved calibrated baseline f_res = ");
                        Serial.print(g_systemState.structure.baselineFreqHz, 2);
                        Serial.println(" Hz");
                    }
                    if (g_systemState.sensorStatus.imuOk && !g_systemState.tripLatched) {
                        g_systemState.mastInterlockEngaged = true;
                        g_alerts.setRelayState(true);
                    }
                    g_alerts.triggerBuzzerBeeps(2); // Double chirp confirmation
                    Serial.println("\n=======================================================");
                    Serial.print("[CALIBRATION COMPLETE] Locked Resonant Frequency: ");
                    Serial.print(g_systemState.structure.resonantFreqHz, 1);
                    Serial.println(" Hz");
                    Serial.println("Entering Active Structural Auditing & Safety Interlock Loop...\n");
                }
            }

    // Step 2: Read MYOSA Hardware BOOT Button (GPIO 0) - Short press: Page/Reset | 2s Hold: E-Stop
    static bool lastBtnState = HIGH;
    static uint32_t btnDownTime = 0;
    static bool estopFiredThisHold = false;
    bool btnState = digitalRead(ONBOARD_BUTTON_PIN);

    if (btnState == LOW && lastBtnState == HIGH) {
        btnDownTime = now;
        estopFiredThisHold = false;
    } else if (btnState == LOW && lastBtnState == LOW) {
        uint32_t heldMs = now - btnDownTime;
        if (heldMs >= 250 && !estopFiredThisHold) {
            uint32_t pct = (heldMs * 100) / 2000;
            g_systemState.estopHoldPct = (pct > 100) ? 100 : (uint8_t)pct;
            if (heldMs >= 2000) {
                estopFiredThisHold = true;
                g_systemState.estopHoldPct = 0;
                g_alerts.triggerEstop(g_systemState);
            }
        }
    } else if (btnState == HIGH && lastBtnState == LOW) {
        uint32_t heldMs = now - btnDownTime;
        g_systemState.estopHoldPct = 0;
        if (!estopFiredThisHold && heldMs >= 30 && heldMs < 600) {
            if (g_systemState.tripLatched) {
                g_alerts.resetTrip(g_systemState);
            } else {
                g_systemState.currentPage = (g_systemState.currentPage % g_systemState.totalPages) + 1;
                g_alerts.triggerBeep(60);
                Serial.print("[MYOSA BUTTON] Pressed -> Switched to Page ");
                Serial.println(g_systemState.currentPage);
            }
        }
    }
    lastBtnState = btnState;

    // Step 3: Process USB Serial keyboard navigation & Wi-Fi config commands
    while (Serial.available()) {
        if (Serial.peek() == 'W') {
            String line = Serial.readStringUntil('\n');
            line.trim();
            if (line.startsWith("WIFI:")) {
                int comma = line.indexOf(',', 5);
                if (comma > 5) {
                    String ssid = line.substring(5, comma);
                    String pass = line.substring(comma + 1);
                    ssid.trim();
                    g_web.saveAndConnectWifi(ssid, pass, g_systemState);
                } else {
                    Serial.println("[WIFI] Format: WIFI:SSID,PASSWORD");
                }
                continue;
            }
        }
        char c = (char)Serial.read();
        if (c == 'n' || c == 'N' || c == ' ') {
            g_systemState.currentPage = (g_systemState.currentPage % g_systemState.totalPages) + 1;
            g_alerts.triggerBeep(60);
            Serial.print("[KEY] Next Page -> Page "); Serial.println(g_systemState.currentPage);
        } else if (c == 'p' || c == 'P') {
            g_systemState.currentPage = (g_systemState.currentPage == 1) ? g_systemState.totalPages : g_systemState.currentPage - 1;
            g_alerts.triggerBeep(60);
            Serial.print("[KEY] Prev Page -> Page "); Serial.println(g_systemState.currentPage);
        } else if (c >= '1' && c <= '3') {
            g_systemState.currentPage = (c - '0');
            g_alerts.triggerBeep(60);
            Serial.print("[KEY] Jump to Page "); Serial.println(g_systemState.currentPage);
        } else if (c == 'a' || c == 'A') {
            g_systemState.autoCyclePages = !g_systemState.autoCyclePages;
            g_alerts.triggerBeep(100);
            Serial.print("[KEY] Auto-Cycle: "); Serial.println(g_systemState.autoCyclePages ? "ENABLED" : "PAUSED/LOCKED");
        }
    }

    // Step 4: 100 Hz IMU & FFT runs in dedicated imuSamplingTask (vTaskDelayUntil 10 ms)

    // Snapshot state for I2C/actuator updates so StateGuard is never held across I2C
    dispSnap = g_systemState;
    dispValid = true;
    } // end StateGuard (calibration/button/serial)
    }

    if (dispValid) {
        // Step 5: Pressure-Based Wind Est. & Atmosphere Update (150 ms)
        bool baroUpdated = g_baro.update(dispSnap);

        // Step 6: Gesture Controller (Non-blocking fallback)
        g_gesture.update(dispSnap);

        // Step 7: Autonomous Safety Interlock & Actuator Evaluation
        bool wasLatched = dispSnap.tripLatched;
        g_alerts.update(dispSnap);

        // Step 8: Bluetooth SPP Telemetry Output (100 ms)
#if ENABLE_BT_SPP
        g_bt.update(dispSnap);
        dispSnap.bleConnected = g_bt.isConnected();
#endif

        // Step 8b: Web Dashboard HTTP Server
        g_web.update(dispSnap);

        // Commit only loop-owned fields back under microsecond StateGuard
        {
            StateGuard guard(5);
            if (guard.locked()) {
                if (baroUpdated) {
                    g_systemState.env = dispSnap.env;
                    g_systemState.wind = dispSnap.wind;
                    g_systemState.rapidAltWarning = dispSnap.rapidAltWarning;
                } else if (!dispSnap.sensorStatus.baroOk) {
                    g_systemState.wind = dispSnap.wind;
                    g_systemState.rapidAltWarning = false;
                }
                g_systemState.sensorStatus.baroOk = dispSnap.sensorStatus.baroOk;
                g_systemState.sensorStatus.gestureOk = dispSnap.sensorStatus.gestureOk;
                g_systemState.sensorStatus.actuatorOk = dispSnap.sensorStatus.actuatorOk;
                g_systemState.highTiltWarning = dispSnap.highTiltWarning;
                g_systemState.preWarning = dispSnap.preWarning;
                memcpy(g_systemState.preWarnReason, dispSnap.preWarnReason, sizeof(g_systemState.preWarnReason));
                if (!wasLatched && dispSnap.tripLatched) {
                    // New trip occurred during this loop: commit trip & frozen black-box fields
                    g_systemState.tripLatched = dispSnap.tripLatched;
                    g_systemState.manualEstop = dispSnap.manualEstop;
                    memcpy(g_systemState.tripReason, dispSnap.tripReason, sizeof(g_systemState.tripReason));
                    g_systemState.mastInterlockEngaged = dispSnap.mastInterlockEngaged;
                    g_systemState.mode = dispSnap.mode;
                    g_systemState.tripLogCount = dispSnap.tripLogCount;
                    g_systemState.tripLogHead = dispSnap.tripLogHead;
                    memcpy(g_systemState.tripLog, dispSnap.tripLog, sizeof(g_systemState.tripLog));
                    g_systemState.frozenPreTripCount = dispSnap.frozenPreTripCount;
                    memcpy(g_systemState.frozenTripReason, dispSnap.frozenTripReason, sizeof(g_systemState.frozenTripReason));
                    memcpy(g_systemState.frozenPreTrip, dispSnap.frozenPreTrip, sizeof(g_systemState.frozenPreTrip));
                }
                g_systemState.wifiActive = dispSnap.wifiActive;
                g_systemState.bleConnected = dispSnap.bleConnected;
                g_systemState.preTripCount = dispSnap.preTripCount;
                g_systemState.preTripHead = dispSnap.preTripHead;
                memcpy(g_systemState.preTripRing, dispSnap.preTripRing, sizeof(g_systemState.preTripRing));
            }
        }

        // Step 9: OLED Safety Visuals & Reticle Rendering (outside StateGuard)
        g_display.update(dispSnap);

        // Step 10: Batched NVS persistence for cumulative fatigue cycles (flash-wear safe)
        static bool cyclesInit = false;
        static uint32_t lastSavedCycles = 0;
        static uint32_t lastCycleSaveMs = 0;
        uint32_t curCycles = dispSnap.structure.fatigueCycles;
        if (!cyclesInit) {
            lastSavedCycles = curCycles;
            cyclesInit = true;
        }
        if (curCycles < lastSavedCycles) {
            lastSavedCycles = curCycles;
        }
        bool cycleDelta = (curCycles - lastSavedCycles >= 25) && (now - lastCycleSaveMs >= 30000);
        bool tripFlush = (dispSnap.mode == MODE_SHUTDOWN) && (curCycles > lastSavedCycles) && (now - lastCycleSaveMs >= 2000);
        if (cycleDelta || tripFlush) {
            Preferences calPrefs;
            calPrefs.begin("skymast-cal", false);
            calPrefs.putULong("fatigue", curCycles);
            calPrefs.end();
            lastSavedCycles = curCycles;
            lastCycleSaveMs = now;
        }
    }

    // Feed hardware watchdog & yield to FreeRTOS
    esp_task_wdt_reset();
    yield();
}
