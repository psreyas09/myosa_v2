# Sky-Mast - Structural & Environmental Monitor
**MYOSA ESP32 Multi-Sensor Platform System Documentation**

---

## 📖 Overview

**Sky-Mast** is a structural vibration and environmental monitoring prototype built for the **MYOSA (Make Your Own Sensors Applications)** modular hardware kit on the **ESP32** platform. It provides 100 Hz MPU6050 sampling with dual-rate FFT analysis (64-pt fast / 256-pt fine, $\ge 2\text{ Hz}$ scaled-rig band), experimental BMP180 pressure-based wind estimation, a 3-page OLED dashboard, a prototype PCA9536 relay interlock, and a local Wi-Fi Web Dashboard (`http://skymast.local/` or `SkyMast-Setup` AP). Bluetooth Classic SPP (`MYOSA_1`) is disabled by default (`ENABLE_BT_SPP 0` in `main.cpp`).

---

## 🛠️ Hardware Architecture & Sensor Map

| Hardware Module | Sensor Chip | I2C Address | Function / Features |
| :--- | :--- | :--- | :--- |
| **Microcontroller** | ESP32-D0WD-V3 | — | Dual-core 240MHz MCU with Bluetooth Classic & WiFi |
| **OLED Display** | SSD1306 | `0x3C` | 128x64 Mono OLED (3 Active Dashboard Pages + Hazard Overlay) |
| **IMU Motion** | MPU6050 | `0x68` / `0x69` | 3-Axis Accel & Gyro ($\pm 2g$, $\pm 250^\circ/\text{s}$, 100 Hz FFT & Tilt) |
| **Barometer** | BMP180 / BMP085 | `0x77` | Air Pressure ($\text{hPa}$), Temp ($^\circ\text{C}$), Pressure Altitude ($\text{m}$), Exp. Wind Est. |
| **Gesture & Light** | APDS9960 | `0x39` | Optional / bypassed in autonomous `BOOT`-button mode (Chip ID `0x9E` patched) |
| **Actuator Expansion** | PCA9536 | `0x41` | 4-Pin I2C IO Expander driving Relay (`AC_SWITCH_IO`) & Active Buzzer (`BUZZER_IO`) |
| **Buzzer Pins** | Active Buzzer | GPIO D4, D12, D13, D27 | Multi-pin fail-safe active DC buzzer drive |

---

## 📁 Software Architecture & Code Directory

```
/home/sreyas/myosa-accel-demo/
├── myosa-accel-demo.ino   # Main sketch entry point (calls setup & loop)
├── main.cpp                # Application setup, 100 Hz FreeRTOS IMU task & control loop
├── fft_analyzer.h / .cpp   # Dual-rate (64-pt fast / 256-pt fine) Radix-2 FFT engine
├── utils.h / utils.cpp     # SystemState containers, I2CGuard & StateGuard mutexes, timers
├── display.h / display.cpp # OLED dashboard renderer (3 pages, warning overlay, horizon)
├── imu.h / imu.cpp         # MPU6050 100 Hz sampling, complementary filter, FFT & sway counter
├── barometer.h / barometer.cpp # BMP180 pressure, temp, pressure altitude & exp. wind estimator
├── gesture.h / gesture.cpp # Non-blocking APDS9960 probe (bypassed in autonomous mode)
├── alerts.h / alerts.cpp   # Prototype PCA9536 relay interlock, buzzer & NVS trip log
├── web_dashboard.h / .cpp  # Local Wi-Fi WebServer, REST API (/api/*) & X-Auth-Token auth
├── dashboard_html.h        # Embedded HTML/JS telemetry dashboard
└── bt.h / bt.cpp           # Optional Bluetooth SPP engine (ENABLE_BT_SPP 0 by default)
```

---

## 🖥️ OLED Dashboard Navigation (3 Pages)

Press the onboard `BOOT` button (GPIO 0) to cycle pages (hold 2 s for manual E-Stop):

| Page | Dashboard Screen | Key Metrics Displayed |
| :---: | :--- | :--- |
| **P1** | **Level & Tilt** | 2D Level Reticle & Bubble, Pitch ($^\circ$), Roll ($^\circ$), 3D Deflection ($^\circ$) |
| **P2** | **Wind & Env** | Exp. Wind Est. ($\text{m/s}$, $\text{km/h}$), $\Delta P$ ($\text{Pa}$), Pressure ($\text{hPa}$), Temp ($^\circ\text{C}$) |
| **P3** | **FFT Resonance** | Locked $f_{\text{res}}$ ($\text{Hz}$), Live Peak ($\text{Hz}$), Band Energy Bar, Sway / Drift Status |

---

## 📱 MYOSA Mobile App Protocol Integration

### 1. Bluetooth Connection
- **Device Broadcast Name**: **`MYOSA_1`**
- **Protocol**: Bluetooth Classic SPP (Serial Port Profile at 115200 baud).

### 2. Telemetry Packet Stream (`send_data()`)
Streams a **33-value comma-separated string** every 100 ms with CRLF (`\r\n`) line endings:
```csv
*,*,*,*,*,23.50,19.05,0.03,2540.00,*,*,*,*,*,*,*,*,*,0.02,-0.01,0.98,0.10,-0.05,0.02,1.20,-0.80,1.44,23.50,77.72,50.00,23.50\r\n
```

### 3. Actuator Control Commands
Control commands received from the MYOSA Mobile App (via Bluetooth or Wi-Fi with prefix `'w'`):

| Command | Action | Technical Detail |
| :---: | :--- | :--- |
| **`r`** / **`wr`** | **Relay ON for 30 Seconds** | Activates `AC_SWITCH_IO` (Relay) with 30,000 ms auto-off timer |
| **`c`** / **`wc`** | **Relay OFF** | Immediately deactivates `AC_SWITCH_IO` and clears timer |
| **`b`** / **`wb`** | **Buzz 5 Times** | Triggers 5 sequential beep pulses (120 ms interval) |
| **`1`** / **`w1`** | **Output Pin 1 HIGH** | Sets PCA9536 `IO2` (User Pin 1) to `HIGH` |
| **`2`** / **`w2`** | **Output Pin 2 HIGH** | Sets PCA9536 `IO3` (User Pin 2) to `HIGH` |
| **`3`** / **`w3`** | **Output Pin 1 LOW** | Sets PCA9536 `IO2` (User Pin 1) to `LOW` |
| **`4`** / **`w4`** | **Output Pin 2 LOW** | Sets PCA9536 `IO3` (User Pin 2) to `LOW` |

---

## ⚡ Buzzer & Hazard Warning Logic

- **Normal Level Operation (Tilt $\le$ 45°)**: Buzzer pins (D4, D12, D13, D27 & `BUZZER_IO`) driven **0V LOW (100% Silence)**.
- **High Tilt Alarm (Tilt > 45°)**: Flashes `WARNING: HIGH TILT > 45 deg` overlay on OLED and drives buzzer **5V HIGH in 150ms pulses**.
- **Startup / Interaction**: Plays a 150ms startup beep on boot, and 80ms confirmation beeps on gesture page switches.

---

## 🚀 Building & Flashing via `arduino-cli`

### 1. Compile Sketch (`PartitionScheme=huge_app` required)
```bash
arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=huge_app /home/sreyas/myosa-accel-demo
```

### 2. Upload to Board
```bash
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32:PartitionScheme=huge_app /home/sreyas/myosa-accel-demo
```

### 3. Monitor Serial Output
```bash
arduino-cli monitor -p /dev/ttyUSB0 -c baudrate=115200
```

---

## 🔍 Hardware Troubleshooting & Multimeter Guide

### 1. Power Test (VCC)
- **Multimeter Mode**: DC Voltage ($V\overline{\dots}$ 20V range)
- **Probes**: Black on **GND**, Red on **VCC**
- **Expected Reading**: **`+3.3V DC`** ($\pm 0.1\text{V}$)

### 2. I2C Bus Test (SDA & SCL)
- **Multimeter Mode**: DC Voltage ($V\overline{\dots}$)
- **Probes**: Black on **GND**, Red on **SDA** / **SCL**
- **Expected Reading**: **`2.7V to 2.9V DC`** (Indicates active 100 kHz I2C clock/data pulses)

### 3. Smartphone Camera IR Emitter Test
- Open smartphone camera app (use **front selfie camera** without IR filter).
- Point camera at the black APDS9960 sensor chip while powered on.
- **Working IR LED**: Visible **faint purple/pink glowing light** inside the lens.
- **Defective IR LED**: Completely dark under camera (IR emitter burnt out).
