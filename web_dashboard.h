/*
 * Sky-Mast - Handheld Smart Environmental & Structural Health Monitor
 * MYOSA ESP32 Platform
 *
 * Module: Local Wi-Fi Web Dashboard & REST API Server
 * File: web_dashboard.h
 */

#ifndef WEB_DASHBOARD_H
#define WEB_DASHBOARD_H

#include <Arduino.h>
#include <WebServer.h>
#include <Preferences.h>
#include "utils.h"
#include "alerts.h"

class WebDashboardController {
public:
    WebDashboardController();
    bool begin(SystemState &state, AlertController &alerts);
    void update(SystemState &state);
    bool saveAndConnectWifi(const String &ssid, const String &pass, SystemState &state);
    String getActiveIP() const;

private:
    WebServer _server;
    Preferences _prefs;
    SystemState *_state;
    AlertController *_alerts;
    bool _serverStarted;
    bool _apMode;
    String _savedSsid;
    String _savedPass;
    String _authToken;

    bool isAuthorized();

    bool connectStation(const String &ssid, const String &pass, uint32_t timeoutMs = 8000);
    void startFallbackAP();
    void registerRoutes();
    static void serverTask(void *pvParams);

    void handleRoot();
    void handleTelemetry();
    void handleEvents();
    void handlePreTrip();
    void handleCommand();
    void handleWifiGet();
    void handleWifiPost();
};

#endif // WEB_DASHBOARD_H
