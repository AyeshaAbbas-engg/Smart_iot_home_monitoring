# 🌡️ IoT Environment Monitor

A production-grade IoT environment monitoring system with 20 layers (4 sensor + 13 software + 3 bonus).

## Architecture

```
ESP32 ──MQTT──→ Mosquitto ──→ Telegraf ──→ InfluxDB ──→ Grafana
                    │                                      
                    ├──→ Node-RED ──→ Telegram Bot
                    │        └──→ WebSocket ──→ Web Dashboard
                    └──→ Python Anomaly Detector
```

## Hardware

| Component | Pin | Role |
|-----------|-----|------|
| DHT11 | GPIO4 | Temperature + Humidity |
| MQ-2 | GPIO34 (analog) | Gas/Smoke detection |
| PIR | GPIO27 | Motion detection |
| LCD 16x2 I2C | SDA=21, SCL=22 | Local display |
| 4x4 Keypad | Rows:13,12,14,19 Cols:18,5,23,15 | User input |
| Buzzer | GPIO26 | Audible alarm |

## Quick Start

### 1. Start Backend (Docker)

```bash
cd software
docker-compose up -d
```

Services available at:
- Grafana: http://192.168.100.199:3000 (admin/admin)
- Node-RED: http://192.168.100.199:1880
- InfluxDB: http://192.168.100.199:8086 (admin/iotpassword123)

### 2. Flash ESP32

1. Edit WiFi credentials in `hardware/iot_hardware/include/config.h`
2. Build and upload:
```bash
cd hardware/iot_hardware
pio run -t upload
```

### 3. Open Web Dashboard

Open `software/web_dashboard/index.html` in any browser.

### 4. Setup Telegram (optional)

Follow `docs/telegram_setup.md`

## Features

- **4 Sensor Types:** Temperature, humidity, gas/smoke, motion
- **Kalman Filter:** Smooths noisy MQ-2 analog readings
- **PIN Security:** 4-digit keypad arm/disarm with lockout
- **Local Alerts:** Buzzer with different patterns per alarm type
- **Gas alarm always active** (life safety override)
- **Threshold Adjustment:** Via keypad without reflashing
- **Anomaly Detection:** Z-score ML on rolling 100-sample window
- **Telegram Notifications:** Real-time alerts to phone
- **Grafana Dashboards:** Professional visualization with history
- **Web Dashboard:** Zero-install browser-based live view
- **Wokwi Simulation:** Test logic before hardware
- **Dockerized Backend:** One command to deploy all services

## Default Thresholds

| Sensor | Threshold | Alarm |
|--------|-----------|-------|
| Temperature | > 40°C | 3 short beeps |
| Humidity | > 80% | 2 long beeps |
| Gas | > 400 ADC | Continuous (always active) |
| Motion | Any (when armed) | Intermittent beeps |

## MQTT Topics

| Topic | Direction | Data |
|-------|-----------|------|
| `iot/sensors/temperature` | ESP→Broker | float |
| `iot/sensors/humidity` | ESP→Broker | float |
| `iot/sensors/gas` | ESP→Broker | int (filtered) |
| `iot/sensors/motion` | ESP→Broker | 0/1 |
| `iot/status/armed` | ESP→Broker | 0/1 |
| `iot/status/alarm` | ESP→Broker | type string |
| `iot/alerts/anomaly` | Detector→Broker | JSON |
| `iot/command/arm` | Broker→ESP | 0/1 |

## Project Structure

```
Smart_iot/
├── REQUIREMENTS.md
├── README.md
├── hardware/iot_hardware/
│   ├── platformio.ini
│   ├── src/main.cpp
│   ├── include/config.h
│   └── wokwi/diagram.json
├── software/
│   ├── docker-compose.yml
│   ├── mosquitto/mosquitto.conf
│   ├── telegraf/telegraf.conf
│   ├── nodered/flows.json
│   ├── anomaly_detection/{Dockerfile,detector.py}
│   ├── grafana/provisioning/
│   └── web_dashboard/index.html
└── docs/telegram_setup.md
```

## Wokwi Simulation

Import `hardware/iot_hardware/wokwi/diagram.json` into https://wokwi.com to test.  
Potentiometer simulates MQ-2, button simulates PIR.

## License

MIT
