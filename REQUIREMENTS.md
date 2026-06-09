# IoT Environment Monitor — Full Requirements Document

## Project Overview

A complete IoT environment monitoring system using an ESP32 NodeMCU-32S that reads 4 sensor types (temperature, humidity, motion, gas/smoke), displays data locally on LCD, allows user interaction via 4x4 keypad with PIN security, triggers a buzzer on threshold breaches, and transmits all data via MQTT to a Docker-based backend stack (Mosquitto → Telegraf → InfluxDB → Grafana + Node-RED + Python anomaly detection + Telegram alerts + live web dashboard).

**Target grade:** A+ (20 layers total: 4 sensor + 13 software + 3 bonus)
**Cost:** $0 additional (all software is free/open-source)
**Host machine:** Kali Linux @ `192.168.100.199`

---

## 1. Hardware Components

| ID | Component | Role | GPIO/Interface | Notes |
|----|-----------|------|----------------|-------|
| H1 | ESP32 NodeMCU-32S | Microcontroller + WiFi | — | Dual-core 240MHz, 520KB SRAM |
| H2 | MQ-2 | Gas/smoke sensor (analog) | GPIO34 (analog), GPIO35 (digital) | Detects LPG, propane, methane, smoke, CO |
| H3 | DHT11 | Temperature + humidity | GPIO4 | Range: 0-50°C, 20-90% RH |
| H4 | PIR (HC-SR501) | Motion detection | GPIO27 | Digital HIGH when motion detected |
| H5 | LCD 16x2 I2C | Local display | SDA=GPIO21, SCL=GPIO22 | Address: 0x27 |
| H6 | Buzzer (active) | Audible alarm | GPIO26 | PWM-driven for tone control |
| H7 | 4x4 Matrix Keypad | User input | Rows: GPIO13,12,14,19 / Cols: GPIO18,5,23,15 | PIN entry + threshold config |

---

## 2. Sensor Layers (L1–L4)

### L1: Temperature (DHT11 → GPIO4)
- **Read interval:** Every 2 seconds (DHT11 minimum)
- **Default threshold:** > 40°C triggers alarm
- **Data format:** Float, 1 decimal place (e.g., `32.5`)
- **MQTT topic:** `iot/sensors/temperature`
- **Purpose:** Fire risk detection, HVAC control, comfort monitoring

### L2: Humidity (DHT11 → GPIO4)
- **Read interval:** Every 2 seconds (same sensor as L1)
- **Default threshold:** > 80% triggers alarm
- **Data format:** Float, 1 decimal place (e.g., `65.2`)
- **MQTT topic:** `iot/sensors/humidity`
- **Purpose:** Mold risk, comfort index, corrosion prevention

### L3: Motion/Occupancy (PIR → GPIO27)
- **Read interval:** Polled every 100ms
- **Behavior:** HIGH = motion detected, stays HIGH for ~2-3s (hardware re-trigger)
- **MQTT topic:** `iot/sensors/motion`
- **Data format:** `1` (motion) / `0` (no motion)
- **Security:** Only triggers alarm when system is ARMED
- **Purpose:** Occupancy awareness, security intrusion detection

### L4: Gas/Smoke (MQ-2 → GPIO34 analog, GPIO35 digital)
- **Read interval:** Every 1 second
- **Default threshold:** Analog value > 400 (raw ADC) triggers alarm
- **Preprocessing:** Kalman filter applied to smooth analog noise
- **MQTT topic:** `iot/sensors/gas`
- **Data format:** Integer (raw ADC 0–4095)
- **Purpose:** Gas leak detection, smoke/fire early warning — LIFE SAFETY

---

## 3. Software Layers — ESP32 Edge (S1–S6)

### S1: Firmware / HAL (Arduino C++)
- **Framework:** Arduino on PlatformIO
- **Board:** `nodemcu-32s` (ESP32)
- **Structure:**
  - `main.cpp` — setup/loop, orchestration
  - Modular functions for each subsystem
- **Boot sequence:**
  1. Init Serial (115200 baud)
  2. Init LCD → show "Booting..."
  3. Init WiFi → show IP on LCD
  4. Init MQTT connection
  5. Init sensors (DHT, MQ-2, PIR)
  6. Init Keypad
  7. Show "System Ready" → enter main loop

### S2: Sensor Protocols
- **ADC:** MQ-2 analog read on GPIO34 (12-bit, 0–4095)
- **Digital GPIO:** PIR on GPIO27, MQ-2 digital on GPIO35
- **I2C:** LCD at address 0x27, SDA=21, SCL=22
- **One-Wire style:** DHT11 on GPIO4 (using DHT library)

### S3: Edge Preprocessing — Kalman Filter
- **Applied to:** MQ-2 analog readings only
- **Purpose:** Smooth noisy analog signal, reduce false alarms
- **Parameters:**
  - Process noise (Q): 0.01
  - Measurement noise (R): 0.1
  - Initial estimate: first reading
- **Output:** Filtered gas value used for threshold comparison

### S4: Local HMI (LCD + Keypad)
- **LCD displays (rotating every 3s):**
  - Line 1: `T:32.5C H:65.2%`
  - Line 2: `Gas:250 Motion:N`
  - Line 2 (alt): `[ARMED] PIN:****`
- **Keypad functions:**
  - `#` → Enter PIN mode
  - Enter 4 digits → if `1234`, toggle ARM/DISARM
  - `*` → Cancel current input
  - `A` → Show current thresholds on LCD
  - `B` → Enter threshold adjustment mode (gas threshold)
  - `C` → Enter threshold adjustment mode (temp threshold)
  - `D` → Enter threshold adjustment mode (humidity threshold)

### S5: Local Alert (Buzzer PWM)
- **GPIO26** — active buzzer
- **Alarm conditions (when ARMED):**
  - Temperature > threshold → 3 short beeps
  - Humidity > threshold → 2 long beeps
  - Gas > threshold → continuous alarm (most critical)
  - Motion detected → intermittent beeps
- **Silence:** Disarm via correct PIN
- **Always active (even when disarmed):** Gas alarm (life safety overrides)

### S6: Transport — MQTT over WiFi
- **WiFi:** Hardcoded SSID + password in `config.h`
- **MQTT Broker:** `192.168.100.199:1883`
- **Client ID:** `esp32_iot_monitor`
- **Publish topics:**
  - `iot/sensors/temperature` — float
  - `iot/sensors/humidity` — float
  - `iot/sensors/gas` — integer (filtered)
  - `iot/sensors/gas_raw` — integer (unfiltered)
  - `iot/sensors/motion` — 0 or 1
  - `iot/status/armed` — 0 or 1
  - `iot/status/alarm` — alarm type string or "none"
- **Subscribe topics:**
  - `iot/command/arm` — remote arm/disarm
  - `iot/command/buzzer` — remote buzzer silence
- **QoS:** 1 (at least once delivery)
- **Reconnect:** Auto-reconnect every 5 seconds on disconnect
- **Publish interval:** Every 2 seconds (batch all sensor data)

---

## 4. Software Layers — Docker Backend (S7–S13)

### S7: Message Broker — Mosquitto
- **Image:** `eclipse-mosquitto:2`
- **Port:** 1883 (MQTT), 9001 (WebSocket)
- **Config:** Anonymous access allowed (local network only)
- **Persistence:** Enabled (survives restarts)
- **Purpose:** Central message bus for all MQTT traffic

### S8: DB Bridge — Telegraf
- **Image:** `telegraf:latest`
- **Input plugin:** MQTT consumer
  - Subscribe to: `iot/sensors/#`, `iot/status/#`
  - Data format: value (plain number/string)
- **Output plugin:** InfluxDB v2
  - Bucket: `iot_data`
  - Org: `smart_iot`
- **Purpose:** Automatically pipes MQTT messages into InfluxDB

### S9: Time-Series DB — InfluxDB
- **Image:** `influxdb:2`
- **Port:** 8086
- **Setup:**
  - Org: `smart_iot`
  - Bucket: `iot_data`
  - Retention: 30 days
  - Admin user: `admin` / password: `iotpassword123`
- **Token:** Auto-generated on first run (used by Telegraf + Grafana)
- **Purpose:** Stores all historical sensor data with timestamps

### S10: Rule Engine — Node-RED
- **Image:** `nodered/node-red:latest`
- **Port:** 1880
- **Flows:**
  - MQTT input → threshold check → Telegram notification
  - MQTT input → WebSocket output (for live dashboard)
  - Dashboard controls → MQTT publish (remote arm/disarm)
- **Purpose:** Visual logic engine — triggers actions on conditions without code changes

### S11: Anomaly Detection — Python Z-Score
- **Runs as:** Custom Docker container (Python 3 + paho-mqtt + numpy)
- **Logic:**
  - Subscribes to `iot/sensors/#`
  - Maintains rolling window (last 100 readings per sensor)
  - Calculates Z-score for each new reading
  - If |Z| > 3 → publishes to `iot/alerts/anomaly`
- **MQTT publish format:** `{"sensor": "gas", "value": 850, "z_score": 3.2, "message": "Anomalous gas reading detected"}`
- **Purpose:** Detects unusual patterns that fixed thresholds miss

### S12: Notifications — Telegram Bot
- **Setup instructions included** (create bot via @BotFather)
- **Triggers (via Node-RED):**
  - Any threshold breach
  - Anomaly detected (from S11)
  - System armed/disarmed
  - Motion detected while armed
- **Message format:**
  ```
  🚨 IoT ALERT
  Sensor: Gas
  Value: 520 (threshold: 400)
  Time: 2026-06-06 14:30:00
  Status: ARMED
  ```
- **Purpose:** Real-time phone alerts anywhere in the world

### S13: Visualization — Grafana
- **Image:** `grafana/grafana:latest`
- **Port:** 3000
- **Datasource:** InfluxDB (Flux query language)
- **Dashboard panels:**
  - Temperature gauge (0–50°C)
  - Humidity gauge (0–100%)
  - Gas level graph (time series)
  - Motion events timeline
  - System status (armed/disarmed)
  - Alert history table
- **Purpose:** Professional live dashboard with historical data

---

## 5. Bonus Layers (B1–B3)

### B1: Wokwi Simulation
- **Platform:** https://wokwi.com (browser-based)
- **Components simulated:** ESP32 + DHT22 (substitute for DHT11) + LCD I2C + Keypad
- **Limitation:** MQ-2 and PIR not natively supported — use potentiometer + button as substitutes
- **Deliverable:** Shareable Wokwi project link + `diagram.json`
- **Purpose:** Demonstrates testing discipline, validates logic before hardware

### B2: PIN Security System
- **Default PIN:** `1234` (hardcoded)
- **Behavior:**
  - Press `#` → LCD shows "Enter PIN:"
  - Enter 4 digits (shown as `*` on LCD)
  - Correct → toggle ARM/DISARM, LCD confirms
  - Incorrect → LCD shows "Wrong PIN!", buzzer beep, 3-attempt lockout (30s)
- **MQTT:** Publishes arm/disarm state to `iot/status/armed`
- **Purpose:** Real-world security feature, prevents unauthorized disarming

### B3: Live Web Dashboard
- **Type:** Static HTML/JS file served from PC (opened in browser)
- **Connection:** WebSocket to Node-RED (ws://192.168.100.199:1880/ws/sensors)
- **Features:**
  - Real-time gauges for temp, humidity, gas
  - Motion indicator (green/red dot)
  - Arm/Disarm button (sends MQTT command via Node-RED)
  - Alert log (last 10 alerts)
  - Responsive design (works on mobile)
- **Stack:** Pure HTML + CSS + JavaScript (no framework, no build tools)
- **Purpose:** Zero-install browser dashboard, accessible from any device on LAN

---

## 6. Project File Structure

```
Smart_iot/
├── REQUIREMENTS.md              ← This file
├── README.md                    ← Project overview + setup guide
├── hardware/
│   └── iot_hardware/            ← PlatformIO project
│       ├── platformio.ini
│       ├── src/
│       │   └── main.cpp         ← All ESP32 firmware
│       ├── include/
│       │   └── config.h         ← WiFi, MQTT, thresholds, PIN
│       └── wokwi/
│           └── diagram.json     ← Wokwi simulation layout
├── software/
│   ├── docker-compose.yml       ← All backend services
│   ├── mosquitto/
│   │   └── mosquitto.conf
│   ├── telegraf/
│   │   └── telegraf.conf
│   ├── influxdb/                ← Data volume (auto-created)
│   ├── nodered/
│   │   └── flows.json           ← Node-RED flow definitions
│   ├── anomaly_detection/
│   │   ├── Dockerfile
│   │   ├── requirements.txt
│   │   └── detector.py          ← Z-score anomaly detector
│   ├── grafana/
│   │   └── provisioning/
│   │       ├── datasources/
│   │       │   └── influxdb.yml
│   │       └── dashboards/
│   │           ├── dashboard.yml
│   │           └── iot_dashboard.json
│   └── web_dashboard/
│       └── index.html           ← Live web dashboard (B3)
└── docs/
    └── telegram_setup.md        ← Telegram bot setup guide
```

---

## 7. Configuration Defaults

```
WiFi SSID:          <YOUR_SSID>          ← User must set
WiFi Password:      <YOUR_PASS>          ← User must set
MQTT Broker IP:     192.168.100.199
MQTT Port:          1883
PIN Code:           1234
Temp Threshold:     40.0 °C
Humidity Threshold: 80.0 %
Gas Threshold:      400 (ADC raw)
Publish Interval:   2000 ms
Sensor Read Rate:   DHT=2s, MQ2=1s, PIR=100ms
```

---

## 8. Build & Deploy Order

| Step | Action | Verification |
|------|--------|--------------|
| 1 | Set up Docker backend (`docker-compose up -d`) | All containers running |
| 2 | Verify Mosquitto (`mosquitto_pub/sub` test) | Messages flow |
| 3 | Verify InfluxDB (web UI at :8086) | Bucket exists |
| 4 | Configure Telegraf → check data in InfluxDB | Data appears |
| 5 | Import Grafana dashboard | Panels show data |
| 6 | Set up Node-RED flows | Flows deployed |
| 7 | Set up Telegram bot | Test message received |
| 8 | Start anomaly detector | Subscribing to MQTT |
| 9 | Flash ESP32 firmware | Serial monitor shows readings |
| 10 | Test full pipeline | Sensor → MQTT → DB → Grafana → Telegram |
| 11 | Open web dashboard | Real-time data in browser |
| 12 | Test Wokwi simulation | Logic verified in browser |

---

## 9. Telegram Bot Setup (Summary)

1. Open Telegram → search `@BotFather`
2. Send `/newbot` → name it `IoT Environment Monitor`
3. Copy the bot token (format: `123456:ABC-DEF...`)
4. Send a message to your bot
5. Get your chat ID: `https://api.telegram.org/bot<TOKEN>/getUpdates`
6. Add token + chat ID to Node-RED Telegram node

---

## 10. Success Criteria

- [ ] All 4 sensors reading correctly
- [ ] LCD showing live data
- [ ] Keypad PIN arm/disarm working
- [ ] Buzzer triggers on threshold breach
- [ ] Gas alarm works even when disarmed
- [ ] MQTT messages visible in Mosquitto
- [ ] Data stored in InfluxDB
- [ ] Grafana dashboard showing live + historical data
- [ ] Node-RED rules triggering correctly
- [ ] Telegram alerts received on phone
- [ ] Anomaly detection catching unusual values
- [ ] Web dashboard showing real-time data
- [ ] Wokwi simulation link shareable
- [ ] Full system recovers from WiFi/MQTT disconnect

---

**Ready to build. Awaiting user confirmation to proceed with implementation.**
