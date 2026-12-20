#ifndef DASHBOARD_HTML_H
#define DASHBOARD_HTML_H

#include <Arduino.h>

const char DASHBOARD_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SKY-MAST // Structural Health Monitor</title>
<style>
  :root {
    --bg: #0f1115;
    --surface: #161a20;
    --well: #0b0d10;
    --border: #262c36;
    --border-strong: #363f4d;
    --ink: #e6edf3;
    --ink-dim: #8b949e;
    --ink-muted: #5c6470;
    --ok: #2ea043;
    --ok-bg: rgba(46,160,67,.12);
    --warn: #d29922;
    --warn-bg: rgba(210,153,34,.14);
    --crit: #f85149;
    --crit-bg: rgba(248,81,73,.14);
    --trace: #58a6ff;
    --mono: ui-monospace, "SFMono-Regular", Menlo, Consolas, "Liberation Mono", monospace;
    --sans: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Helvetica, Arial, sans-serif;
  }
  * { box-sizing: border-box; margin: 0; padding: 0; }
  body {
    background: var(--bg);
    color: var(--ink);
    font-family: var(--sans);
    font-size: 13px;
    line-height: 1.4;
    -webkit-font-smoothing: antialiased;
  }
  .wrap { max-width: 1280px; margin: 0 auto; padding: 12px 16px 24px; }

  /* Top Instrument Bar */
  .topbar {
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    justify-content: space-between;
    gap: 10px;
    padding: 10px 14px;
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: 4px;
    margin-bottom: 12px;
  }
  .brand { display: flex; align-items: center; gap: 10px; }
  .brand-title {
    font-family: var(--mono);
    font-weight: 700;
    font-size: 14px;
    letter-spacing: 0.06em;
  }
  .brand-sub { color: var(--ink-dim); font-size: 12px; }
  .status-strip { display: flex; flex-wrap: wrap; align-items: center; gap: 8px; }
  .pill {
    display: inline-flex;
    align-items: center;
    gap: 6px;
    padding: 3px 8px;
    border-radius: 3px;
    border: 1px solid var(--border);
    background: var(--well);
    font-family: var(--mono);
    font-size: 11px;
    font-variant-numeric: tabular-nums;
    color: var(--ink-dim);
  }
  .dot { width: 7px; height: 7px; border-radius: 50%; background: var(--ink-muted); }
  .pill.ok { color: #7ee787; border-color: rgba(46,160,67,.4); background: var(--ok-bg); }
  .pill.ok .dot { background: var(--ok); }
  .pill.warn { color: #e3b341; border-color: rgba(210,153,34,.4); background: var(--warn-bg); }
  .pill.warn .dot { background: var(--warn); }
  .pill.crit { color: #ffa198; border-color: rgba(248,81,73,.45); background: var(--crit-bg); }
  .pill.crit .dot { background: var(--crit); }

  button, .btn {
    font-family: var(--sans);
    font-size: 12px;
    font-weight: 500;
    color: var(--ink);
    background: #1f252e;
    border: 1px solid var(--border-strong);
    border-radius: 3px;
    padding: 5px 10px;
    cursor: pointer;
    transition: background .12s, border-color .12s;
  }
  button:hover { background: #29313d; border-color: #4c5666; }
  button:active { background: #181d24; }
  button.primary { background: #1f3a5f; border-color: #38649c; }
  button.primary:hover { background: #264875; }
  button.danger { background: rgba(248,81,73,.14); border-color: rgba(248,81,73,.5); color: #ffa198; }
  button.danger:hover { background: rgba(248,81,73,.24); }
  button.active-tab { background: #243347; border-color: var(--trace); color: #fff; }

  /* Alert Banner */
  .alert-bar {
    display: none;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
    padding: 9px 14px;
    margin-bottom: 12px;
    background: var(--crit-bg);
    border: 1px solid var(--crit);
    border-radius: 4px;
    font-family: var(--mono);
    font-size: 12px;
    color: #ffa198;
    font-weight: 600;
  }
  .alert-bar.show { display: flex; }

  /* Grid */
  .grid {
    display: grid;
    grid-template-columns: repeat(12, 1fr);
    gap: 12px;
  }
  .panel {
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: 4px;
    display: flex;
    flex-direction: column;
  }
  .col-5 { grid-column: span 5; }
  .col-6 { grid-column: span 6; }
  .col-7 { grid-column: span 7; }
  .col-12 { grid-column: span 12; }
  @media (max-width: 960px) {
    .col-5, .col-6, .col-7, .col-12 { grid-column: span 12; }
  }
  .panel-hd {
    display: flex;
    align-items: center;
    justify-content: space-between;
    padding: 8px 12px;
    border-bottom: 1px solid var(--border);
    font-family: var(--mono);
    font-size: 11px;
    font-weight: 600;
    letter-spacing: 0.05em;
    text-transform: uppercase;
    color: var(--ink-dim);
  }
  .panel-bd { padding: 12px; flex: 1; }

  /* Attitude Canvas + Metrics */
  .attitude-layout {
    display: grid;
    grid-template-columns: 200px 1fr;
    gap: 14px;
    align-items: center;
  }
  @media (max-width: 540px) {
    .attitude-layout { grid-template-columns: 1fr; justify-items: center; }
  }
  .canvas-box {
    background: var(--well);
    border: 1px solid var(--border);
    border-radius: 3px;
    padding: 4px;
  }
  canvas { display: block; }

  .kv-grid {
    display: grid;
    grid-template-columns: repeat(2, minmax(0, 1fr));
    gap: 8px;
    width: 100%;
  }
  .kv-grid.three { grid-template-columns: repeat(3, minmax(0, 1fr)); }
  @media (max-width: 540px) { .kv-grid.three { grid-template-columns: repeat(2, minmax(0, 1fr)); } }
  .kv {
    background: var(--well);
    border: 1px solid var(--border);
    border-radius: 3px;
    padding: 7px 9px;
  }
  .kv-k {
    font-size: 10px;
    font-family: var(--mono);
    text-transform: uppercase;
    letter-spacing: 0.04em;
    color: var(--ink-dim);
    margin-bottom: 2px;
  }
  .kv-v {
    font-family: var(--mono);
    font-size: 16px;
    font-weight: 600;
    font-variant-numeric: tabular-nums;
    color: var(--ink);
  }
  .kv-u { font-size: 11px; color: var(--ink-dim); font-weight: 400; margin-left: 3px; }

  /* Meter Bar */
  .meter-wrap { margin-top: 10px; }
  .meter-label {
    display: flex;
    justify-content: space-between;
    font-family: var(--mono);
    font-size: 11px;
    color: var(--ink-dim);
    margin-bottom: 4px;
  }
  .meter-track {
    height: 8px;
    background: var(--well);
    border: 1px solid var(--border);
    border-radius: 2px;
    overflow: hidden;
  }
  .meter-fill {
    height: 100%;
    width: 0%;
    background: var(--trace);
    transition: width .12s linear, background .15s;
  }

  /* Controls & Sensor Table */
  .section-lbl {
    font-family: var(--mono);
    font-size: 10px;
    text-transform: uppercase;
    letter-spacing: 0.05em;
    color: var(--ink-muted);
    margin: 10px 0 6px;
  }
  .section-lbl:first-child { margin-top: 0; }
  .btn-row { display: flex; flex-wrap: wrap; gap: 6px; }
  .sensor-row {
    display: grid;
    grid-template-columns: repeat(4, minmax(0, 1fr));
    gap: 6px;
  }
  @media (max-width: 540px) { .sensor-row { grid-template-columns: repeat(2, minmax(0, 1fr)); } }
  .sensor-cell {
    background: var(--well);
    border: 1px solid var(--border);
    border-radius: 3px;
    padding: 6px 8px;
    display: flex;
    align-items: center;
    justify-content: space-between;
    font-family: var(--mono);
    font-size: 11px;
  }
  .tag-ok { color: #7ee787; }
  .tag-err { color: #ffa198; }

  /* Event Log Table */
  .log-table { width: 100%; border-collapse: collapse; font-family: var(--mono); font-size: 11px; }
  .log-table th, .log-table td {
    text-align: left;
    padding: 6px 8px;
    border-bottom: 1px solid var(--border);
    font-variant-numeric: tabular-nums;
  }
  .log-table th { color: var(--ink-dim); font-weight: 600; text-transform: uppercase; font-size: 10px; }
  .log-empty { color: var(--ink-muted); font-family: var(--mono); font-size: 11px; padding: 6px 0; }

  /* Modal */
  .modal-bg {
    display: none;
    position: fixed;
    inset: 0;
    background: rgba(0,0,0,.7);
    align-items: center;
    justify-content: center;
    padding: 16px;
    z-index: 50;
  }
  .modal-bg.open { display: flex; }
  .modal {
    width: 100%;
    max-width: 400px;
    background: var(--surface);
    border: 1px solid var(--border-strong);
    border-radius: 4px;
  }
  .modal-hd {
    display: flex;
    justify-content: space-between;
    align-items: center;
    padding: 10px 14px;
    border-bottom: 1px solid var(--border);
    font-family: var(--mono);
    font-size: 12px;
    font-weight: 600;
  }
  .modal-bd { padding: 14px; display: flex; flex-direction: column; gap: 10px; }
  .field label {
    display: block;
    font-family: var(--mono);
    font-size: 11px;
    color: var(--ink-dim);
    margin-bottom: 4px;
  }
  .field input {
    width: 100%;
    background: var(--well);
    border: 1px solid var(--border-strong);
    border-radius: 3px;
    padding: 7px 9px;
    color: var(--ink);
    font-family: var(--mono);
    font-size: 12px;
  }
  .field input:focus { outline: none; border-color: var(--trace); }
  .msg { font-family: var(--mono); font-size: 11px; color: var(--ink-dim); min-height: 16px; }
</style>
</head>
<body>
<div class="wrap">
  <header class="topbar">
    <div class="brand">
      <div>
        <div class="brand-title">SKY-MAST // STRUCTURAL MONITOR</div>
        <div class="brand-sub" id="net-info">MYOSA ESP32-D0WD-V3 · Initializing...</div>
      </div>
    </div>
    <div class="status-strip">
      <span class="pill" id="conn-pill"><span class="dot"></span><span id="conn-txt">CONNECTING</span></span>
      <span class="pill" id="mode-pill"><span class="dot"></span><span id="mode-txt">---</span></span>
      <span class="pill">UP <span id="uptime-txt">0s</span></span>
      <button type="button" id="wifi-btn">Wi-Fi Setup</button>
    </div>
  </header>

  <div class="alert-bar" id="alert-bar">
    <span id="alert-msg">SAFETY INTERLOCK TRIPPED</span>
    <span id="alert-sub">CRANE POWER CUT</span>
  </div>

  <main class="grid">
    <!-- Panel 1: Attitude & Reticle -->
    <section class="panel col-5">
      <div class="panel-hd">
        <span>Attitude &amp; Mast Deflection</span>
        <span id="motion-txt">STATIC</span>
      </div>
      <div class="panel-bd">
        <div class="attitude-layout">
          <div class="canvas-box">
            <canvas id="reticle" width="190" height="190"></canvas>
          </div>
          <div class="kv-grid">
            <div class="kv"><div class="kv-k">Pitch</div><div class="kv-v" id="v-pitch">0.0<span class="kv-u">deg</span></div></div>
            <div class="kv"><div class="kv-k">Roll</div><div class="kv-v" id="v-roll">0.0<span class="kv-u">deg</span></div></div>
            <div class="kv"><div class="kv-k">Deflection</div><div class="kv-v" id="v-defl">0.0<span class="kv-u">deg</span></div></div>
            <div class="kv"><div class="kv-k">Tilt X / Y</div><div class="kv-v" id="v-tiltxy">0 / 0<span class="kv-u">deg</span></div></div>
            <div class="kv"><div class="kv-k">Accel Z</div><div class="kv-v" id="v-az">1.00<span class="kv-u">g</span></div></div>
            <div class="kv"><div class="kv-k">Gyro Mag</div><div class="kv-v" id="v-gyro">0.0<span class="kv-u">d/s</span></div></div>
          </div>
        </div>
      </div>
    </section>

    <!-- Panel 2: FFT Resonance -->
    <section class="panel col-7">
      <div class="panel-hd">
        <span>Structural Resonance &amp; FFT Spectrum</span>
        <span id="res-state-txt">NOMINAL</span>
      </div>
      <div class="panel-bd">
        <div class="kv-grid three" style="margin-bottom:10px;">
          <div class="kv"><div class="kv-k">Baseline f_res</div><div class="kv-v" id="v-fres">12.5<span class="kv-u">Hz</span></div></div>
          <div class="kv"><div class="kv-k">Fast Peak (64pt)</div><div class="kv-v" id="v-fpeak">0.0<span class="kv-u">Hz</span></div></div>
          <div class="kv"><div class="kv-k">Fine Peak (256pt)</div><div class="kv-v" id="v-ffine">0.0<span class="kv-u">Hz</span></div></div>
          <div class="kv"><div class="kv-k">Freq Drift (Exp.)</div><div class="kv-v" id="v-drift">0.0<span class="kv-u">%</span></div></div>
          <div class="kv"><div class="kv-k">Band Energy</div><div class="kv-v" id="v-benergy">0.00</div></div>
          <div class="kv"><div class="kv-k">RMS / Peak G</div><div class="kv-v" id="v-rmspeak">0.00 / 0.00<span class="kv-u">g</span></div></div>
          <div class="kv"><div class="kv-k">Damping ζ</div><div class="kv-v" id="v-damping">FAST</div></div>
          <div class="kv"><div class="kv-k">Sway Load Cycles</div><div class="kv-v" id="v-fatigue">0</div></div>
          <div class="kv"><div class="kv-k">Sustained Cycles</div><div class="kv-v" id="v-cycles">0</div></div>
        </div>
        <div class="canvas-box">
          <canvas id="fft-chart" width="640" height="118" style="width:100%;height:118px;"></canvas>
        </div>
      </div>
    </section>

    <!-- Panel 3: Atmosphere & Experimental Wind Estimation -->
    <section class="panel col-6">
      <div class="panel-hd">
        <span>Atmosphere &amp; Wind Est. (Exp.)</span>
        <span id="wind-state-txt">NOMINAL</span>
      </div>
      <div class="panel-bd">
        <div class="kv-grid three">
          <div class="kv"><div class="kv-k">Wind Est. (Exp.)</div><div class="kv-v" id="v-windms">0.0<span class="kv-u">m/s</span></div></div>
          <div class="kv"><div class="kv-k">Wind Est. (km/h)</div><div class="kv-v" id="v-windkmh">0.0<span class="kv-u">km/h</span></div></div>
          <div class="kv"><div class="kv-k">Dyn Pressure</div><div class="kv-v" id="v-dynpa">0.0<span class="kv-u">Pa</span></div></div>
          <div class="kv"><div class="kv-k">Baro Pressure</div><div class="kv-v" id="v-press">0.0<span class="kv-u">hPa</span></div></div>
          <div class="kv"><div class="kv-k">Temperature</div><div class="kv-v" id="v-temp">0.0<span class="kv-u">C</span></div></div>
          <div class="kv"><div class="kv-k">Altitude / Rate</div><div class="kv-v" id="v-alt">0.0<span class="kv-u">m</span></div></div>
        </div>
        <div class="meter-wrap">
          <div class="meter-label">
            <span>WIND LOAD VS 17.0 m/s LIMIT</span>
            <span id="wind-pct">0%</span>
          </div>
          <div class="meter-track"><div class="meter-fill" id="wind-bar"></div></div>
        </div>
      </div>
    </section>

    <!-- Panel 4: Safety Interlock & Controls -->
    <section class="panel col-6">
      <div class="panel-hd">
        <span>Safety Interlock &amp; Hardware Control</span>
        <span id="interlock-txt">ENGAGED</span>
      </div>
      <div class="panel-bd">
        <div class="section-lbl">Sensor Bus Health</div>
        <div class="sensor-row">
          <div class="sensor-cell"><span>IMU</span><span id="s-imu">--</span></div>
          <div class="sensor-cell"><span>BARO</span><span id="s-baro">--</span></div>
          <div class="sensor-cell"><span>ACT</span><span id="s-act">--</span></div>
          <div class="sensor-cell"><span>GEST</span><span id="s-gest">--</span></div>
        </div>

        <div class="section-lbl">OLED Page</div>
        <div class="btn-row">
          <button type="button" data-page="1" id="pg-1">P1 Level</button>
          <button type="button" data-page="2" id="pg-2">P2 Wind / Env</button>
          <button type="button" data-page="3" id="pg-3">P3 FFT</button>
        </div>

        <div class="section-lbl">Actuator &amp; Safety Interlock</div>
        <div class="btn-row">
          <button type="button" class="primary" id="btn-reset" onclick="sendCmd('reset')">Acknowledge / Reset Trip</button>
          <button type="button" class="danger" onclick="sendCmd('estop')">Manual E-Stop</button>
          <button type="button" onclick="sendCmd('b')">Beep (3x)</button>
          <button type="button" onclick="sendCmd('r')">Relay ON</button>
          <button type="button" onclick="sendCmd('c')">Relay OFF</button>
          <button type="button" onclick="sendCmd('recalibrate')">Re-Calibrate (5s)</button>
          <button type="button" onclick="sendCmd('clear_fatigue')">Reset Cycles</button>
        </div>
        <div class="msg" id="cmd-msg" style="margin-top:8px;"></div>
      </div>
    </section>

    <!-- Panel 5: Black-Box Event Log -->
    <section class="panel col-12">
      <div class="panel-hd">
        <span>Black-Box Trip Event Log (NVS Persisted)</span>
        <div class="btn-row">
          <span id="log-count" style="align-self:center;margin-right:6px;">0 EVENTS</span>
          <button type="button" onclick="exportTelemetryCsv()">Export Telemetry CSV</button>
          <button type="button" onclick="exportEventsCsv()">Export Log CSV</button>
          <button type="button" onclick="exportPreTripCsv()">Export Pre-Trip CSV</button>
          <button type="button" class="danger" onclick="sendCmd('clear_log')">Clear Log</button>
        </div>
      </div>
      <div class="panel-bd">
        <div id="log-empty" class="log-empty">No safety interlock trips recorded in current session.</div>
        <table class="log-table" id="log-table" style="display:none;">
          <thead>
            <tr><th>Uptime</th><th>Trigger Reason</th><th>Peak Freq</th><th>Wind</th><th>Deflection</th></tr>
          </thead>
          <tbody id="log-body"></tbody>
        </table>
        <div class="section-lbl" style="margin-top:12px;">Last Trip 5-Second Pre-Trip Capture (<span id="pt-reason">NONE</span>)</div>
        <div class="canvas-box">
          <canvas id="pretrip-chart" width="900" height="84" style="width:100%;height:84px;"></canvas>
        </div>
      </div>
    </section>
  </main>
</div>

<!-- Wi-Fi Setup Modal -->
<div class="modal-bg" id="wifi-modal">
  <div class="modal">
    <div class="modal-hd">
      <span>WI-FI STATION CONFIGURATION</span>
      <button type="button" id="wifi-close">Close</button>
    </div>
    <div class="modal-bd">
      <div class="msg" id="wifi-current">Loading current Wi-Fi state...</div>
      <div class="field">
        <label for="ssid-in">Wi-Fi SSID</label>
        <input id="ssid-in" type="text" placeholder="Enter router SSID" autocomplete="off">
      </div>
      <div class="field">
        <label for="pass-in">Wi-Fi Password</label>
        <input id="pass-in" type="password" placeholder="Enter Wi-Fi password">
      </div>
      <div class="btn-row" style="justify-content:flex-end;">
        <button type="button" class="primary" id="wifi-save">Save &amp; Connect</button>
      </div>
      <div class="msg" id="wifi-status"></div>
    </div>
  </div>
</div>

<script>
const $ = id => document.getElementById(id);
const freqHist = [];
const MAX_HIST = 80;
const telemetryLog = [];
const MAX_TELEM_LOG = 600;
let cachedEvents = [];
let cachedPreTrip = { reason: 'NONE', samples: [] };
let lastEventCount = -1;

function setVal(id, num, unit, dec = 1) {
  const el = $(id);
  if (!el) return;
  const s = Number.isFinite(num) ? num.toFixed(dec) : '--';
  el.innerHTML = unit ? `${s}<span class="kv-u">${unit}</span>` : s;
}

function drawReticle(pitch, roll, defl, highTilt) {
  const c = $('reticle');
  const ctx = c.getContext('2d');
  const w = c.width, h = c.height, cx = w / 2, cy = h / 2, R = 80;
  ctx.clearRect(0, 0, w, h);

  // Rings: 45 deg outer, 15 deg warn
  ctx.strokeStyle = '#262c36';
  ctx.lineWidth = 1;
  ctx.beginPath(); ctx.arc(cx, cy, R, 0, Math.PI * 2); ctx.stroke();

  ctx.strokeStyle = 'rgba(210,153,34,0.45)';
  ctx.setLineDash([3, 3]);
  ctx.beginPath(); ctx.arc(cx, cy, R * (15 / 45), 0, Math.PI * 2); ctx.stroke();
  ctx.setLineDash([]);

  // Crosshairs
  ctx.strokeStyle = '#262c36';
  ctx.beginPath();
  ctx.moveTo(cx - R - 6, cy); ctx.lineTo(cx + R + 6, cy);
  ctx.moveTo(cx, cy - R - 6); ctx.lineTo(cx, cy + R + 6);
  ctx.stroke();

  // Deflection dot (clamp to 45 deg)
  const clamp = v => Math.max(-45, Math.min(45, v));
  const dx = (clamp(roll) / 45) * R;
  const dy = (clamp(pitch) / 45) * R;

  ctx.strokeStyle = highTilt ? '#f85149' : '#58a6ff';
  ctx.lineWidth = 1.5;
  ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(cx + dx, cy + dy); ctx.stroke();

  ctx.fillStyle = highTilt ? '#f85149' : (defl > 10 ? '#d29922' : '#2ea043');
  ctx.beginPath(); ctx.arc(cx + dx, cy + dy, 6, 0, Math.PI * 2); ctx.fill();
  ctx.strokeStyle = '#e6edf3';
  ctx.lineWidth = 1;
  ctx.stroke();
}

function drawFftChart(fRes, fPeak, hazard) {
  const c = $('fft-chart');
  const ctx = c.getContext('2d');
  const w = c.width, h = c.height;
  ctx.clearRect(0, 0, w, h);

  const maxHz = 50;
  const yOf = hz => h - 10 - (Math.max(0, Math.min(maxHz, hz)) / maxHz) * (h - 20);

  // Grid lines
  ctx.strokeStyle = '#1e232b';
  ctx.lineWidth = 1;
  ctx.fillStyle = '#5c6470';
  ctx.font = '10px monospace';
  [10, 20, 30, 40].forEach(hz => {
    const y = yOf(hz);
    ctx.beginPath(); ctx.moveTo(28, y); ctx.lineTo(w - 6, y); ctx.stroke();
    ctx.fillText(hz + 'Hz', 2, y + 3);
  });

  // Resonant tolerance band (fRes +/- 2.5 Hz)
  const yTop = yOf(fRes + 2.5);
  const yBot = yOf(fRes - 2.5);
  ctx.fillStyle = hazard ? 'rgba(248,81,73,0.18)' : 'rgba(210,153,34,0.12)';
  ctx.fillRect(28, yTop, w - 34, yBot - yTop);

  // fRes center dashed line
  const yRes = yOf(fRes);
  ctx.strokeStyle = '#d29922';
  ctx.setLineDash([4, 4]);
  ctx.beginPath(); ctx.moveTo(28, yRes); ctx.lineTo(w - 6, yRes); ctx.stroke();
  ctx.setLineDash([]);

  // Live fPeak trace
  if (freqHist.length > 1) {
    ctx.strokeStyle = hazard ? '#f85149' : '#58a6ff';
    ctx.lineWidth = 2;
    ctx.beginPath();
    freqHist.forEach((hz, i) => {
      const x = 28 + (i / (MAX_HIST - 1)) * (w - 34);
      const y = yOf(hz);
      if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    });
    ctx.stroke();
  }
}

function updateSensorTag(id, ok) {
  const el = $(id);
  el.textContent = ok ? 'OK' : 'OFF';
  el.className = ok ? 'tag-ok' : 'tag-err';
}

let telemetryTimer = null;
let telemetryCtrl = null;
let pollBusy = false;
let cmdBusy = false;

function schedulePoll(ms) {
  clearTimeout(telemetryTimer);
  telemetryTimer = setTimeout(pollTelemetry, ms);
}

async function pollTelemetry() {
  if (pollBusy || cmdBusy) return;
  pollBusy = true;
  clearTimeout(telemetryTimer);
  telemetryCtrl = new AbortController();
  const timeoutId = setTimeout(() => telemetryCtrl.abort(), 2500);
  try {
    const r = await fetch('/api/telemetry', { cache: 'no-store', signal: telemetryCtrl.signal });
    clearTimeout(timeoutId);
    if (!r.ok) throw new Error('HTTP ' + r.status);
    const d = await r.json();

    $('conn-pill').className = 'pill ok';
    $('conn-txt').textContent = 'LIVE';
    $('uptime-txt').textContent = d.uptime + 's';
    $('net-info').textContent = `ESP32-D0WD-V3 · ${d.wifiIp} · RSSI ${d.rssi} dBm`;

    const mp = $('mode-pill'), mt = $('mode-txt');
    if (d.mode === 'CALIBRATING') {
      mp.className = 'pill warn';
      const rem = ((d.calRemMs ?? 0) / 1000).toFixed(1);
      mt.textContent = d.structure.tap ? `CALIBRATING ${rem}s · TAP ✓` : `CALIBRATING ${rem}s · TAP RIG`;
    }
    else if (d.mode === 'SHUTDOWN' || !d.alerts.interlock) { mp.className = 'pill crit'; mt.textContent = 'LOCKOUT'; }
    else if (d.alerts.preWarn) { mp.className = 'pill warn'; mt.textContent = 'PRE-WARN: ' + (d.alerts.preWarnReason || 'CAUTION'); }
    else { mp.className = 'pill ok'; mt.textContent = 'MONITORING'; }

    // Orientation
    setVal('v-pitch', d.orientation.pitch, 'deg', 1);
    setVal('v-roll', d.orientation.roll, 'deg', 1);
    setVal('v-defl', d.orientation.deflection, 'deg', 1);
    $('v-tiltxy').innerHTML = `${d.orientation.tiltX.toFixed(0)} / ${d.orientation.tiltY.toFixed(0)}<span class="kv-u">deg</span>`;
    setVal('v-az', d.motion.az, 'g', 2);
    const gmag = Math.hypot(d.motion.gx, d.motion.gy, d.motion.gz);
    setVal('v-gyro', gmag, 'd/s', 1);
    $('motion-txt').textContent = d.motion.moving ? 'MOVING' : 'STATIC';
    drawReticle(d.orientation.pitch, d.orientation.roll, d.orientation.deflection, d.alerts.highTilt);

    // Resonance & Structural Health
    setVal('v-fres', d.structure.baselineHz ?? d.structure.resHz, 'Hz', 2);
    setVal('v-fpeak', d.structure.peakHz, 'Hz', 1);
    setVal('v-ffine', d.structure.fineHz ?? 0, 'Hz', 2);
    setVal('v-drift', d.structure.driftPct ?? 0, '%', 1);
    $('v-drift').style.color = d.structure.driftWarn ? '#e3b341' : 'var(--ink)';
    setVal('v-benergy', d.structure.bandEnergy, '', 2);
    $('v-rmspeak').innerHTML = `${(d.motion.rmsG ?? 0).toFixed(2)} / ${(d.motion.peakG ?? 0).toFixed(2)}<span class="kv-u">g</span>`;
    $('v-damping').textContent = (d.structure.damping > 0) ? `${d.structure.damping.toFixed(3)} (${(d.structure.decayS ?? 0).toFixed(2)}s)` : 'FAST';
    $('v-fatigue').textContent = d.structure.fatigueCycles ?? 0;
    $('v-cycles').textContent = d.structure.cycles;
    if (d.structure.hazard) {
      $('res-state-txt').textContent = 'HAZARD';
      $('res-state-txt').style.color = '#f85149';
    } else if (d.structure.driftWarn) {
      $('res-state-txt').textContent = 'STIFFNESS DRIFT';
      $('res-state-txt').style.color = '#e3b341';
    } else {
      $('res-state-txt').textContent = 'NOMINAL';
      $('res-state-txt').style.color = '#8b949e';
    }

    freqHist.push(d.structure.peakHz);
    if (freqHist.length > MAX_HIST) freqHist.shift();
    drawFftChart(d.structure.resHz, d.structure.peakHz, d.structure.hazard);

    // Environment & Wind
    setVal('v-windms', d.wind.ms, 'm/s', 1);
    setVal('v-windkmh', d.wind.kmh, 'km/h', 1);
    setVal('v-dynpa', d.wind.dynPa, 'Pa', 1);
    setVal('v-press', d.env.pressure, 'hPa', 1);
    setVal('v-temp', d.env.temp, 'C', 1);
    $('v-alt').innerHTML = `${d.env.altitude.toFixed(1)}<span class="kv-u">m (${d.env.altRate >= 0 ? '+' : ''}${d.env.altRate.toFixed(1)}/s)</span>`;
    $('wind-state-txt').textContent = d.wind.highWind ? 'HIGH WIND' : 'NOMINAL';
    $('wind-state-txt').style.color = d.wind.highWind ? '#f85149' : '#8b949e';

    const pct = Math.min(100, Math.round((d.wind.ms / 17.0) * 100));
    $('wind-pct').textContent = pct + '%';
    $('wind-bar').style.width = pct + '%';
    $('wind-bar').style.background = d.wind.highWind ? '#f85149' : (pct > 70 ? '#d29922' : '#58a6ff');

    // Sensors & Interlock
    updateSensorTag('s-imu', d.sensors.imu);
    updateSensorTag('s-baro', d.sensors.baro);
    updateSensorTag('s-act', d.sensors.actuator);
    updateSensorTag('s-gest', d.sensors.gesture);
    $('interlock-txt').textContent = d.alerts.interlock ? 'ENGAGED' : 'TRIPPED';
    $('interlock-txt').style.color = d.alerts.interlock ? '#7ee787' : '#ffa198';

    [1, 2, 3].forEach(p => {
      $('pg-' + p).classList.toggle('active-tab', d.page === p);
    });

    // Alert Banner
    const reasons = [];
    if (d.alerts.estop) reasons.push('MANUAL E-STOP');
    if (d.alerts.highTilt) reasons.push('HIGH TILT / DEFLECTION');
    if (d.wind.highWind) reasons.push('HIGH WIND (>17 m/s)');
    if (d.structure.hazard) reasons.push('STRUCTURAL RESONANCE');
    if (d.structure.driftWarn) reasons.push('STIFFNESS DRIFT (' + (d.structure.driftPct ?? 0).toFixed(1) + '%)');
    if (d.alerts.rapidAlt) reasons.push('RAPID ALTITUDE SHIFT');
    const bar = $('alert-bar');
    if (reasons.length > 0 || !d.alerts.interlock || d.alerts.latched) {
      bar.classList.add('show');
      $('alert-msg').textContent = 'ALARM: ' + (reasons.join(' · ') || d.alerts.reason || 'SAFETY LOCKOUT');
      $('alert-sub').textContent = d.alerts.latched ? 'LATCHED — ACKNOWLEDGE TO RESET' : 'WARNING';
    } else {
      bar.classList.remove('show');
    }

    if (typeof d.alerts.eventCount === 'number' && d.alerts.eventCount !== lastEventCount) {
      lastEventCount = d.alerts.eventCount;
      refreshEvents();
    }

    telemetryLog.push([
      d.uptime, d.mode, d.orientation.pitch.toFixed(2), d.orientation.roll.toFixed(2),
      d.orientation.deflection.toFixed(2), d.wind.ms.toFixed(2), d.env.pressure.toFixed(2),
      d.env.temp.toFixed(2), (d.structure.baselineHz ?? d.structure.resHz).toFixed(2),
      d.structure.peakHz.toFixed(2), (d.structure.fineHz ?? 0).toFixed(2),
      (d.structure.driftPct ?? 0).toFixed(1), d.alerts.interlock ? 1 : 0
    ].join(','));
    if (telemetryLog.length > MAX_TELEM_LOG) telemetryLog.shift();
  } catch (e) {
    if (e.name !== 'AbortError') {
      $('conn-pill').className = 'pill crit';
      $('conn-txt').textContent = 'OFFLINE';
    }
  } finally {
    clearTimeout(timeoutId);
    telemetryCtrl = null;
    pollBusy = false;
    if (!cmdBusy) schedulePoll(100);
  }
}

async function refreshEvents() {
  try {
    const r = await fetch('/api/events', { cache: 'no-store' });
    if (!r.ok) return;
    const list = await r.json();
    cachedEvents = list;
    $('log-count').textContent = list.length + (list.length === 1 ? ' EVENT' : ' EVENTS');
    if (list.length === 0) {
      $('log-empty').style.display = 'block';
      $('log-table').style.display = 'none';
      return;
    }
    $('log-empty').style.display = 'none';
    $('log-table').style.display = 'table';
    $('log-body').innerHTML = list.map(ev =>
      `<tr><td>${ev.t}s</td><td>${ev.reason}</td><td>${ev.hz.toFixed(2)} Hz</td><td>${ev.wind.toFixed(1)} m/s</td><td>${ev.defl.toFixed(1)} deg</td></tr>`
    ).join('');
  } catch (e) {}
  refreshPreTrip();
}

async function refreshPreTrip() {
  try {
    const r = await fetch('/api/pretrip', { cache: 'no-store' });
    if (!r.ok) return;
    cachedPreTrip = await r.json();
    $('pt-reason').textContent = cachedPreTrip.reason || 'NONE';
    drawPreTripChart(cachedPreTrip.samples || []);
  } catch (e) {}
}

function drawPreTripChart(samples) {
  const c = $('pretrip-chart');
  const ctx = c.getContext('2d');
  const w = c.width, h = c.height;
  ctx.clearRect(0, 0, w, h);
  if (!samples.length) {
    ctx.fillStyle = '#5c6470';
    ctx.font = '11px monospace';
    ctx.fillText('No pre-trip waveform captured yet.', 10, h / 2 + 4);
    return;
  }
  const n = samples.length;
  const plot = (vals, maxV, color) => {
    ctx.strokeStyle = color;
    ctx.lineWidth = 1.6;
    ctx.beginPath();
    vals.forEach((v, i) => {
      const x = 10 + (i / Math.max(1, n - 1)) * (w - 20);
      const y = h - 10 - (Math.min(maxV, Math.max(0, v)) / maxV) * (h - 20);
      if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    });
    ctx.stroke();
  };
  plot(samples.map(s => s.hz), 50, '#58a6ff');
  plot(samples.map(s => s.wind), 25, '#d29922');
  plot(samples.map(s => s.defl), 45, '#f85149');
  ctx.fillStyle = '#8b949e';
  ctx.font = '10px monospace';
  ctx.fillText('BLUE: Freq(Hz)  AMBER: Wind(m/s)  RED: Defl(deg)  [-5s .. Trip]', 10, 11);
}

function downloadCsv(filename, header, rows) {
  const blob = new Blob([header + '\n' + rows.join('\n')], { type: 'text/csv;charset=utf-8;' });
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = filename;
  a.click();
  URL.revokeObjectURL(a.href);
}

function exportTelemetryCsv() {
  downloadCsv('skymast-telemetry.csv',
    'uptime_s,mode,pitch_deg,roll_deg,deflection_deg,wind_ms,pressure_hpa,temp_c,baseline_hz,fast_peak_hz,fine_peak_hz,drift_pct,interlock',
    telemetryLog);
}

function exportEventsCsv() {
  const rows = cachedEvents.map(ev => `${ev.t},${ev.reason},${ev.hz.toFixed(2)},${ev.wind.toFixed(1)},${ev.defl.toFixed(1)}`);
  downloadCsv('skymast-events.csv', 'uptime_s,reason,peak_hz,wind_ms,deflection_deg', rows);
}

function exportPreTripCsv() {
  const rows = (cachedPreTrip.samples || []).map(s => `${s.dt.toFixed(2)},${cachedPreTrip.reason},${s.hz.toFixed(2)},${s.wind.toFixed(1)},${s.defl.toFixed(1)}`);
  downloadCsv('skymast-pretrip.csv', 'dt_sec,reason,peak_hz,wind_ms,deflection_deg', rows);
}

function getAuthToken(forcePrompt) {
  let tok = localStorage.getItem('skymast_token') || '';
  if (!tok || forcePrompt) {
    const entered = window.prompt('Enter Sky-Mast control PIN (default: skymast):', tok || 'skymast');
    if (entered === null) return null;
    tok = entered.trim();
    if (tok) localStorage.setItem('skymast_token', tok);
  }
  return tok;
}

async function sendCmd(cmd) {
  const tok = getAuthToken(false);
  if (!tok) return;
  cmdBusy = true;
  clearTimeout(telemetryTimer);
  if (telemetryCtrl) {
    telemetryCtrl.abort();
    telemetryCtrl = null;
  }
  $('cmd-msg').textContent = 'Sending: ' + cmd + '...';
  try {
    let r = await fetch('/api/cmd?c=' + encodeURIComponent(cmd), {
      method: 'POST',
      headers: { 'X-Auth-Token': tok },
      cache: 'no-store'
    });
    if (r.status === 401) {
      const retryTok = getAuthToken(true);
      if (!retryTok) { $('cmd-msg').textContent = 'Unauthorized.'; return; }
      r = await fetch('/api/cmd?c=' + encodeURIComponent(cmd), {
        method: 'POST',
        headers: { 'X-Auth-Token': retryTok },
        cache: 'no-store'
      });
    }
    const t = await r.text();
    $('cmd-msg').textContent = r.ok ? ('Command sent: ' + t) : ('Error (' + r.status + '): ' + t);
  } catch (e) {
    $('cmd-msg').textContent = 'Command failed: ' + e.message;
  } finally {
    cmdBusy = false;
    pollBusy = false;
    pollTelemetry();
  }
}

document.querySelectorAll('[data-page]').forEach(btn => {
  btn.addEventListener('click', () => sendCmd('page_' + btn.dataset.page));
});

// Wi-Fi modal
$('wifi-btn').addEventListener('click', async () => {
  $('wifi-modal').classList.add('open');
  $('wifi-status').textContent = '';
  try {
    const r = await fetch('/api/wifi');
    const w = await r.json();
    $('wifi-current').textContent = `Mode: ${w.mode} | SSID: ${w.ssid || '(none)'} | IP: ${w.ip}`;
    if (w.ssid) $('ssid-in').value = w.ssid;
  } catch (e) {
    $('wifi-current').textContent = 'Could not fetch Wi-Fi state.';
  }
});
$('wifi-close').addEventListener('click', () => $('wifi-modal').classList.remove('open'));
$('wifi-save').addEventListener('click', async () => {
  const ssid = $('ssid-in').value.trim();
  const pass = $('pass-in').value;
  if (!ssid) { $('wifi-status').textContent = 'SSID is required.'; return; }
  const tok = getAuthToken(false);
  if (!tok) return;
  $('wifi-status').textContent = 'Saving and connecting...';
  try {
    const body = new URLSearchParams({ ssid, pass });
    let r = await fetch('/api/wifi', { method: 'POST', headers: { 'X-Auth-Token': tok }, body });
    if (r.status === 401) {
      const retryTok = getAuthToken(true);
      if (!retryTok) { $('wifi-status').textContent = 'Unauthorized.'; return; }
      r = await fetch('/api/wifi', { method: 'POST', headers: { 'X-Auth-Token': retryTok }, body });
    }
    const res = await r.json();
    $('wifi-status').textContent = res.message || 'Saved.';
  } catch (e) {
    $('wifi-status').textContent = 'Request error: ' + e.message;
  }
});

pollTelemetry();
</script>
</body>
</html>
)rawliteral";

#endif // DASHBOARD_HTML_H
