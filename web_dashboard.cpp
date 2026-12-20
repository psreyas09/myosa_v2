/*
 * Sky-Mast - Handheld Smart Environmental & Structural Health Monitor
 * MYOSA ESP32 Platform
 *
 * Module: Local Wi-Fi Web Dashboard & REST API Server
 * File: web_dashboard.cpp
 */

#include "web_dashboard.h"
#include "dashboard_html.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <math.h>

static float safeNum(float v) {
    return isfinite(v) ? v : 0.0f;
}

static void jsonEscapeBuf(char *dst, size_t dstSize, const char *src) {
    if (!dst || dstSize == 0) return;
    size_t j = 0;
    if (src) {
        while (*src && j + 2 < dstSize) {
            char c = *src++;
            if (c == '"' || c == '\\') {
                dst[j++] = '\\';
                dst[j++] = c;
            } else if (c == '\n') {
                dst[j++] = '\\'; dst[j++] = 'n';
            } else if (c == '\r') {
                dst[j++] = '\\'; dst[j++] = 'r';
            } else if (c == '\t') {
                dst[j++] = '\\'; dst[j++] = 't';
            } else if ((unsigned char)c >= 0x20) {
                dst[j++] = c;
            }
        }
    }
    dst[j] = '\0';
}

static void appendJsonEscaped(String &out, const char *s) {
    if (!s) return;
    while (*s) {
        char c = *s++;
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if ((unsigned char)c < 0x20) {
                    char hex[7];
                    snprintf(hex, sizeof(hex), "\\u%04x", (unsigned char)c);
                    out += hex;
                } else {
                    out += c;
                }
                break;
        }
    }
}

static String jsonEscape(const char *s) {
    String out;
    appendJsonEscaped(out, s);
    return out;
}

static const char* modeToStr(SystemMode m) {
    switch (m) {
        case MODE_CALIBRATING: return "CALIBRATING";
        case MODE_MONITORING:  return "MONITORING";
        case MODE_SHUTDOWN:    return "SHUTDOWN";
        default:               return "UNKNOWN";
    }
}

WebDashboardController::WebDashboardController()
    : _server(80),
      _state(nullptr),
      _alerts(nullptr),
      _serverStarted(false),
      _apMode(false) {
}

bool WebDashboardController::begin(SystemState &state, AlertController &alerts) {
    _state = &state;
    _alerts = &alerts;

    _prefs.begin("skymast-wifi", false);
    _savedSsid = _prefs.getString("ssid", "");
    _savedPass = _prefs.getString("pass", "");
    _authToken = _prefs.getString("auth_tok", "skymast");
    if (_authToken.length() == 0) _authToken = "skymast";

    bool connected = false;
    if (_savedSsid.length() > 0) {
        connected = connectStation(_savedSsid, _savedPass, 15000);
    }

    if (!connected) {
        startFallbackAP();
    }

    if (MDNS.begin("skymast")) {
        MDNS.addService("http", "tcp", 80);
        Serial.println("[WEB] mDNS active: http://skymast.local/");
    }

    registerRoutes();
    const char *hdrs[] = {"X-Auth-Token"};
    _server.collectHeaders(hdrs, 1);
    _server.begin();
    _serverStarted = true;
    state.wifiActive = true;

    xTaskCreatePinnedToCore(
        WebDashboardController::serverTask,
        "WebDashTask",
        8192,
        this,
        2,
        nullptr,
        1
    );

    Serial.print("[WEB] Dashboard URL: http://");
    Serial.print(getActiveIP());
    Serial.println("/");

    return true;
}

void WebDashboardController::serverTask(void *pvParams) {
    auto *self = static_cast<WebDashboardController *>(pvParams);
    for (;;) {
        if (self->_serverStarted) {
            self->_server.handleClient();
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

bool WebDashboardController::connectStation(const String &ssid, const String &pass, uint32_t timeoutMs) {
    WiFi.persistent(false);
    WiFi.disconnect(true, true);
    delay(150);
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), pass.c_str());

    Serial.print("[WIFI] Connecting to ");
    Serial.print(ssid);

    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < timeoutMs) {
        delay(250);
        Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
        _apMode = false;
        WiFi.setSleep(false);
        Serial.print("[WIFI] Connected! IP: ");
        Serial.println(WiFi.localIP());
        return true;
    }

    Serial.print("[WIFI] Station connection timed out. status=");
    Serial.println((int)WiFi.status());
    return false;
}

void WebDashboardController::startFallbackAP() {
    WiFi.disconnect(false, false);
    WiFi.mode(WIFI_AP);
    WiFi.setSleep(false);
    WiFi.softAP("SkyMast-Setup");
    _apMode = true;
    Serial.print("[WIFI] Setup AP started: SSID=SkyMast-Setup, IP=");
    Serial.println(WiFi.softAPIP());
}

bool WebDashboardController::saveAndConnectWifi(const String &ssid, const String &pass, SystemState &state) {
    _savedSsid = ssid;
    _savedPass = pass;
    _prefs.putString("ssid", _savedSsid);
    _prefs.putString("pass", _savedPass);

    bool ok = connectStation(_savedSsid, _savedPass, 15000);
    if (!ok) {
        startFallbackAP();
    } else {
        MDNS.end();
        if (MDNS.begin("skymast")) {
            MDNS.addService("http", "tcp", 80);
        }
    }
    state.wifiActive = true;
    return ok;
}

String WebDashboardController::getActiveIP() const {
    if (WiFi.status() == WL_CONNECTED) {
        return WiFi.localIP().toString();
    }
    if (_apMode) {
        return WiFi.softAPIP().toString();
    }
    return "0.0.0.0";
}

void WebDashboardController::registerRoutes() {
    _server.on("/", HTTP_GET, [this]() { handleRoot(); });
    _server.on("/api/telemetry", HTTP_GET, [this]() { handleTelemetry(); });
    _server.on("/api/events", HTTP_GET, [this]() { handleEvents(); });
    _server.on("/api/pretrip", HTTP_GET, [this]() { handlePreTrip(); });
    _server.on("/api/cmd", HTTP_POST, [this]() { handleCommand(); });
    _server.on("/api/wifi", HTTP_GET, [this]() { handleWifiGet(); });
    _server.on("/api/wifi", HTTP_POST, [this]() { handleWifiPost(); });
}

void WebDashboardController::handleRoot() {
    Serial.println("[WEB] GET /");
    _server.send_P(200, "text/html; charset=utf-8", DASHBOARD_HTML);
}

bool WebDashboardController::isAuthorized() {
    String tok = _server.header("X-Auth-Token");
    if (tok.length() == 0 && _server.hasArg("token")) {
        tok = _server.arg("token");
    }
    return tok == _authToken;
}

void WebDashboardController::handleTelemetry() {
    if (!_state) {
        _server.send(500, "application/json", "{\"error\":\"no_state\"}");
        return;
    }
    SystemState s;
    {
        StateGuard guard(20);
        if (!guard.locked()) {
            _server.send(503, "application/json", "{\"error\":\"state_busy\"}");
            return;
        }
        s = *_state;
    }

    uint32_t calRemMs = 0;
    if (s.mode == MODE_CALIBRATING) {
        uint32_t elapsed = millis() - s.calibrationStartMs;
        calRemMs = (elapsed < s.calibrationDurationMs) ? (s.calibrationDurationMs - elapsed) : 0;
    }

    char json[1536];
    char ipEsc[40];
    char pwEsc[64];
    char trEsc[64];
    jsonEscapeBuf(ipEsc, sizeof(ipEsc), getActiveIP().c_str());
    jsonEscapeBuf(pwEsc, sizeof(pwEsc), s.preWarnReason[0] ? s.preWarnReason : "NONE");
    jsonEscapeBuf(trEsc, sizeof(trEsc), s.tripReason);
    int n = snprintf(json, sizeof(json),
        "{\"mode\":\"%s\",\"calRemMs\":%lu,\"uptime\":%lu,\"page\":%u,\"wifiIp\":\"%s\",\"rssi\":%d,"
        "\"sensors\":{\"imu\":%s,\"baro\":%s,\"gesture\":%s,\"actuator\":%s},"
        "\"orientation\":{\"pitch\":%.2f,\"roll\":%.2f,\"tiltX\":%.2f,\"tiltY\":%.2f,\"tiltZ\":%.2f,\"deflection\":%.2f},"
        "\"motion\":{\"ax\":%.3f,\"ay\":%.3f,\"az\":%.3f,\"gx\":%.2f,\"gy\":%.2f,\"gz\":%.2f,\"rmsG\":%.3f,\"peakG\":%.3f,\"moving\":%s},"
        "\"env\":{\"temp\":%.2f,\"pressure\":%.2f,\"altitude\":%.2f,\"altRate\":%.2f},"
        "\"wind\":{\"ms\":%.2f,\"kmh\":%.2f,\"dynPa\":%.2f,\"highWind\":%s},"
        "\"structure\":{\"resHz\":%.2f,\"baselineHz\":%.2f,\"peakHz\":%.2f,\"fineHz\":%.2f,\"peakMag\":%.3f,\"bandEnergy\":%.3f,\"driftPct\":%.1f,\"damping\":%.3f,\"decayS\":%.2f,\"fatigueCycles\":%lu,\"tap\":%s,\"cycles\":%u,\"hazard\":%s,\"driftWarn\":%s},"
        "\"alerts\":{\"highTilt\":%s,\"rapidAlt\":%s,\"preWarn\":%s,\"preWarnReason\":\"%s\",\"interlock\":%s,\"latched\":%s,\"estop\":%s,\"reason\":\"%s\",\"eventCount\":%u}}",
        modeToStr(s.mode),
        (unsigned long)calRemMs,
        (unsigned long)s.uptimeSeconds,
        (unsigned)s.currentPage,
        ipEsc,
        (WiFi.status() == WL_CONNECTED) ? WiFi.RSSI() : 0,
        s.sensorStatus.imuOk ? "true" : "false",
        s.sensorStatus.baroOk ? "true" : "false",
        s.sensorStatus.gestureOk ? "true" : "false",
        s.sensorStatus.actuatorOk ? "true" : "false",
        safeNum(s.orientation.pitch),
        safeNum(s.orientation.roll),
        safeNum(s.orientation.tiltX),
        safeNum(s.orientation.tiltY),
        safeNum(s.orientation.tiltZ),
        safeNum(s.orientation.totalDeflection),
        safeNum(s.motion.accelX),
        safeNum(s.motion.accelY),
        safeNum(s.motion.accelZ),
        safeNum(s.motion.gyroX),
        safeNum(s.motion.gyroY),
        safeNum(s.motion.gyroZ),
        safeNum(s.motion.rmsG),
        safeNum(s.motion.peakG),
        s.motion.motionDetected ? "true" : "false",
        safeNum(s.env.temperature),
        safeNum(s.env.pressure),
        safeNum(s.env.altitude),
        safeNum(s.env.altitudeRate),
        safeNum(s.wind.windSpeedMs),
        safeNum(s.wind.windSpeedKmh),
        safeNum(s.wind.dynamicPressurePa),
        s.wind.highWindWarning ? "true" : "false",
        safeNum(s.structure.resonantFreqHz),
        safeNum(s.structure.baselineFreqHz),
        safeNum(s.structure.livePeakFreqHz),
        safeNum(s.structure.finePeakFreqHz),
        safeNum(s.structure.peakMagnitude),
        safeNum(s.structure.resonantBandEnergy),
        safeNum(s.structure.freqDriftPct),
        safeNum(s.structure.dampingRatio),
        safeNum(s.structure.decayTimeSec),
        (unsigned long)s.structure.fatigueCycles,
        s.structure.tapDetected ? "true" : "false",
        (unsigned)s.structure.sustainedCycles,
        s.structure.resonanceHazard ? "true" : "false",
        s.structure.driftWarning ? "true" : "false",
        s.highTiltWarning ? "true" : "false",
        s.rapidAltWarning ? "true" : "false",
        s.preWarning ? "true" : "false",
        pwEsc,
        s.mastInterlockEngaged ? "true" : "false",
        s.tripLatched ? "true" : "false",
        s.manualEstop ? "true" : "false",
        trEsc,
        (unsigned)s.tripLogCount
    );

    if (n < 0 || n >= (int)sizeof(json)) {
        _server.send(500, "application/json", "{\"error\":\"json_truncated\"}");
        return;
    }
    _server.send(200, "application/json", json);
}

void WebDashboardController::handleEvents() {
    if (!_state) {
        _server.send(500, "application/json", "[]");
        return;
    }
    SystemState s;
    {
        StateGuard guard(20);
        if (!guard.locked()) {
            _server.send(503, "application/json", "[]");
            return;
        }
        s = *_state;
    }
    String out = "[";
    uint8_t count = s.tripLogCount;
    for (uint8_t i = 0; i < count; i++) {
        // Newest first
        int idx = ((int)s.tripLogHead - 1 - (int)i + MAX_TRIP_LOG) % MAX_TRIP_LOG;
        const TripEvent &ev = s.tripLog[idx];
        String rsnEsc = jsonEscape(ev.reason);
        char item[192];
        int n = snprintf(item, sizeof(item),
                 "%s{\"t\":%lu,\"reason\":\"%s\",\"hz\":%.2f,\"wind\":%.1f,\"defl\":%.1f}",
                 (i > 0) ? "," : "",
                 (unsigned long)ev.uptimeSec,
                 rsnEsc.c_str(),
                 safeNum(ev.peakHz),
                 safeNum(ev.windMs),
                 safeNum(ev.deflectionDeg));
        if (n > 0 && n < (int)sizeof(item)) {
            out += item;
        }
    }
    out += "]";
    _server.send(200, "application/json", out);
}

void WebDashboardController::handlePreTrip() {
    if (!_state) {
        _server.send(500, "application/json", "{\"reason\":\"NONE\",\"samples\":[]}");
        return;
    }
    SystemState s;
    {
        StateGuard guard(20);
        if (!guard.locked()) {
            _server.send(503, "application/json", "{\"reason\":\"NONE\",\"samples\":[]}");
            return;
        }
        s = *_state;
    }
    String out = "{\"reason\":\"";
    appendJsonEscaped(out, s.frozenTripReason);
    out += "\",\"samples\":[";

    uint8_t cnt = s.frozenPreTripCount;
    uint32_t tEnd = (cnt > 0) ? s.frozenPreTrip[cnt - 1].uptimeMs : 0;
    for (uint8_t i = 0; i < cnt; i++) {
        const BlackBoxSample &b = s.frozenPreTrip[i];
        float dt = -((float)(tEnd - b.uptimeMs) / 1000.0f);
        char item[128];
        snprintf(item, sizeof(item),
                 "%s{\"dt\":%.2f,\"hz\":%.2f,\"wind\":%.1f,\"defl\":%.1f}",
                 (i > 0) ? "," : "",
                 dt,
                 safeNum(b.peakHz),
                 safeNum(b.windMs),
                 safeNum(b.deflectionDeg));
        out += item;
    }
    out += "]}";
    _server.send(200, "application/json", out);
}

void WebDashboardController::handleCommand() {
    if (!isAuthorized()) {
        _server.send(401, "text/plain", "Unauthorized");
        return;
    }
    if (!_server.hasArg("c") || !_state || !_alerts) {
        _server.send(400, "text/plain", "Missing command");
        return;
    }

    StateGuard guard(30);
    if (!guard.locked()) {
        _server.send(503, "text/plain", "System busy");
        return;
    }

    String cmd = _server.arg("c");
    if (cmd == "b" || cmd == "r" || cmd == "c") {
        _alerts->processCommandChar(cmd[0]);
        _server.send(200, "text/plain", cmd);
    } else if (cmd == "page_1" || cmd == "page_2" || cmd == "page_3") {
        _state->currentPage = cmd[5] - '0';
        _alerts->triggerBeep(60);
        _server.send(200, "text/plain", cmd);
    } else if (cmd == "reset") {
        _alerts->resetTrip(*_state);
        _server.send(200, "text/plain", "reset");
    } else if (cmd == "estop") {
        _alerts->triggerEstop(*_state);
        _server.send(200, "text/plain", "estop");
    } else if (cmd == "clear_log") {
        _alerts->clearTripLog(*_state);
        _server.send(200, "text/plain", "clear_log");
    } else if (cmd == "clear_fatigue") {
        _state->structure.fatigueCycles = 0;
        Preferences calPrefs;
        calPrefs.begin("skymast-cal", false);
        calPrefs.putULong("fatigue", 0);
        calPrefs.end();
        _alerts->triggerBeep(60);
        _server.send(200, "text/plain", "clear_fatigue");
    } else if (cmd == "recalibrate") {
        _state->mode = MODE_CALIBRATING;
        _state->calibrationStartMs = millis();
        _state->structure.tapDetected = false;
        _state->structure.sustainedCycles = 0;
        _state->structure.resonanceHazard = false;
        _state->structure.driftWarning = false;
        _state->structure.driftCycles = 0;
        _alerts->triggerBeep(120);
        _server.send(200, "text/plain", "recalibrate");
    } else {
        _server.send(400, "text/plain", "Unknown command");
    }
}

void WebDashboardController::handleWifiGet() {
    String mode = (WiFi.status() == WL_CONNECTED) ? "STA" : (_apMode ? "AP (SkyMast-Setup)" : "OFF");
    String ssid = (WiFi.status() == WL_CONNECTED) ? WiFi.SSID() : _savedSsid;
    String ssidEsc = jsonEscape(ssid.c_str());
    String ipEsc = jsonEscape(getActiveIP().c_str());
    char buf[320];
    int n = snprintf(buf, sizeof(buf),
        "{\"mode\":\"%s\",\"ssid\":\"%s\",\"ip\":\"%s\",\"rssi\":%d}",
        mode.c_str(),
        ssidEsc.c_str(),
        ipEsc.c_str(),
        (WiFi.status() == WL_CONNECTED) ? WiFi.RSSI() : 0
    );
    if (n < 0 || n >= (int)sizeof(buf)) {
        _server.send(500, "application/json", "{\"error\":\"json_truncated\"}");
        return;
    }
    _server.send(200, "application/json", buf);
}

void WebDashboardController::handleWifiPost() {
    if (!isAuthorized()) {
        _server.send(401, "application/json", "{\"ok\":false,\"message\":\"Unauthorized: invalid control PIN.\"}");
        return;
    }
    String ssid = _server.arg("ssid");
    String pass = _server.arg("pass");
    ssid.trim();
    if (ssid.length() == 0) {
        _server.send(400, "application/json", "{\"ok\":false,\"message\":\"SSID cannot be empty.\"}");
        return;
    }

    // Respond before switching Wi-Fi mode if currently on AP
    _server.send(200, "application/json", "{\"ok\":true,\"message\":\"Credentials saved. Connecting to router... Check Serial/OLED for new IP or open http://skymast.local/\"}");
    delay(250);
    if (_state) {
        saveAndConnectWifi(ssid, pass, *_state);
    }
}

void WebDashboardController::update(SystemState &state) {
    if (!_serverStarted) return;
    state.wifiActive = (WiFi.status() == WL_CONNECTED) || _apMode;
}
