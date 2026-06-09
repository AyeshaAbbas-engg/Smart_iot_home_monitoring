# Smart IoT Environment Monitor & Security System

## Complete Project Explanation Document

---

## 1. Problem Identification & Contribution to Society

### 1.1 Problem Statement

Home security and environmental monitoring remain significant challenges in Pakistan, particularly for middle-class households that cannot afford commercial smart home solutions. Key problems include:

- **Gas leaks (LPG/Natural Gas)**: Pakistan reports hundreds of gas-related incidents annually, many resulting in fatalities. Early detection is critical but commercial gas detectors lack smart notification capabilities.
- **Unauthorized intrusion**: Break-ins often occur when residents are away with no way to detect or respond in real-time.
- **Environmental hazards**: Unmonitored temperature and humidity can damage property, affect health, and indicate fire conditions.
- **Lack of remote monitoring**: Traditional alarm systems only alert locally. Residents have no awareness of home conditions while away.

### 1.2 Our Solution

A comprehensive IoT-based monitoring system that:
- Continuously monitors gas levels, temperature, humidity, motion, and ambient light
- Makes intelligent alarm decisions (e.g., motion in a dark room is more suspicious than in daylight)
- Alerts homeowners through multiple channels simultaneously (email, desktop popup, voice announcement)
- Allows remote control (arm/disarm) from anywhere via MQTT
- Auto-arms when the user's phone leaves the home network (geo-fencing)
- Provides historical data visualization for pattern analysis
- Detects statistical anomalies in sensor readings using machine learning

### 1.3 Social Impact

- **Life safety**: Gas leak detection can prevent explosions and poisoning
- **Property protection**: Motion + intrusion detection when armed
- **Accessibility**: Low-cost implementation (~$25 in hardware) makes it accessible to students and middle-class families
- **Scalability**: The architecture supports adding more sensors and rooms without redesigning
- **Educational value**: Demonstrates practical IoT, signal processing, ML, and full-stack development concepts

---

## 2. System Architecture

### 2.1 High-Level Architecture Diagram

```
┌─────────────────────────────────────────────────────────────────────┐
│                        HARDWARE LAYER                                │
│  ESP32 + DHT22 + MQ-2 + PIR + BH1750 + 4x4 Keypad + LCD + Buzzer  │
└─────────────────────────────┬───────────────────────────────────────┘
                              │ MQTT (WiFi)
                              ▼
┌─────────────────────────────────────────────────────────────────────┐
│                     COMMUNICATION LAYER                               │
│                   Eclipse Mosquitto MQTT Broker                       │
│              (Port 1883 TCP + Port 9001 WebSocket)                   │
└───┬─────┬─────┬──────┬──────┬──────┬──────┬──────┬─────────────────┘
    │     │     │      │      │      │      │      │
    ▼     ▼     ▼      ▼      ▼      ▼      ▼      ▼
┌──────┐┌────┐┌─────┐┌─────┐┌─────┐┌─────┐┌─────┐┌──────────┐
│Telegr││Grfn││Email││Voice││Geo- ││Anom-││REST ││Web       │
│ -af  ││-ana││Notif││Alert││Fence││aly  ││ API ││Dashboard │
│      ││    ││     ││(TTS)││     ││Det. ││     ││(Live)    │
└──┬───┘└──┬─┘└─────┘└─────┘└─────┘└─────┘└──┬──┘└──────────┘
   │       │                                    │
   ▼       ▼                                    ▼
┌──────┐┌──────────┐                    ┌───────────────┐
│Influx││ Grafana  │                    │ Health Monitor│
│  DB  ││Dashboards│                    │ (Watchdog)    │
└──────┘└──────────┘                    └───────────────┘
```

### 2.2 Data Flow

1. ESP32 reads sensors every 2 seconds
2. Data is published to MQTT topics (`iot/sensors/*`, `iot/status/*`)
3. Mosquitto broker distributes messages to all subscribers
4. Each microservice processes data independently
5. Alerts flow back to ESP32 via `iot/command/*` topics

---

## 3. Hardware Design

### 3.1 Components

| Component | Model | Purpose | Interface |
|-----------|-------|---------|-----------|
| Microcontroller | ESP32 NodeMCU-32S | Main processor, WiFi, BLE | - |
| Temperature/Humidity | DHT22 | Climate monitoring | Digital (GPIO 4) |
| Gas/Smoke Sensor | MQ-2 | LPG, methane, smoke detection | Analog (GPIO 34) |
| Motion Sensor | HC-SR501 PIR | Human presence detection | Digital (GPIO 27) |
| Light Sensor | BH1750 | Ambient light level (lux) | I2C (0x23) |
| Display | 16x2 LCD with PCF8574 | Status display | I2C (0x27) |
| Input | 4x4 Matrix Keypad | User interaction | GPIO Matrix |
| Actuator | Active Buzzer | Audible alarm | PWM (GPIO 26) |

### 3.2 Wiring Diagram

```
ESP32 GPIO 4  ────────── DHT22 DATA
ESP32 GPIO 27 ────────── PIR OUT
ESP32 GPIO 34 ────────── MQ-2 ANALOG OUT
ESP32 GPIO 26 ────────── BUZZER (via LEDC PWM)
ESP32 GPIO 21 (SDA) ──── BH1750 SDA ──── LCD SDA
ESP32 GPIO 22 (SCL) ──── BH1750 SCL ──── LCD SCL
ESP32 GPIO 19,14,12,13 ── Keypad ROWS
ESP32 GPIO 18,5,23,15 ─── Keypad COLS
```

### 3.3 Signal Processing - Kalman Filter

The MQ-2 gas sensor produces noisy analog readings. We apply a 1D Kalman filter to smooth the signal:

```
Prediction:  error_estimate += Q (process noise)
Update:      K = error_estimate / (error_estimate + R)
             estimate += K * (measurement - estimate)  
             error_estimate *= (1 - K)
```

Parameters: Q = 0.01 (slow-changing signal), R = 0.1 (moderate noise)

This reduces false alarms from electrical noise while maintaining fast response to actual gas presence.

### 3.4 Alarm Decision Logic

```
Priority 1 (ALWAYS): Gas > threshold → ALARM (safety critical, never disabled)
Priority 2 (ARMED):  Temperature > threshold → ALARM
Priority 3 (ARMED):  Humidity > threshold → ALARM  
Priority 4 (ARMED):  Motion + Lux < threshold → INTRUSION (high severity)
Priority 5 (ARMED):  Motion alone → MOTION alarm

Buzzer Output:
- Intrusion: Siren effect (alternating 4kHz/1kHz every 150ms)
- Other alarms: Steady 2kHz tone
- No alarm: Silent
```

The intrusion detection combines PIR motion with BH1750 light level — motion in a dark room (below 50 lux) indicates a likely break-in and triggers the more aggressive siren pattern.

---

## 4. Software Architecture

### 4.1 Microservices Overview

Each service runs in its own Docker container, communicating via MQTT:

#### 4.1.1 Email Notifier (`email_notifier/`)
- **Purpose**: Send Gmail alerts on alarm events
- **Rate limiting**: Maximum 1 email per 60 seconds
- **Supports**: Multiple recipients (comma-separated)
- **Protocol**: SMTP with TLS encryption

#### 4.1.2 Voice Alert (`voice_alert/`)
- **Purpose**: Text-to-speech announcements through PC speakers
- **Engine**: espeak TTS
- **Rate limiting**: 30-second cooldown between announcements
- **Messages**: Customized per alarm type for clarity

#### 4.1.3 Geo-Fencing (`geo_fence/`)
- **Purpose**: Auto arm/disarm based on user's phone presence
- **Method**: ICMP ping to phone's static IP every 30 seconds
- **Logic**: Phone leaves network → arm; Phone returns → disarm
- **State tracking**: Only acts on state changes (not every ping)

#### 4.1.4 Anomaly Detection (`anomaly_detection/`)
- **Purpose**: Detect unusual sensor readings using statistical analysis
- **Algorithm**: Z-score calculation on sliding window (100 samples)
- **Threshold**: Z > 3.0 (99.7% confidence interval)
- **Sensors monitored**: temperature, humidity, gas, gas_raw

#### 4.1.5 Health Monitor (`health_monitor/`)
- **Purpose**: Detect if ESP32 goes offline
- **Method**: Watches heartbeat messages (sent every 10s)
- **Timeout**: 30 seconds without heartbeat = offline alert

#### 4.1.6 REST API (`rest_api/`)
- **Purpose**: HTTP interface for external integrations
- **Framework**: Flask
- **Endpoints**:
  - `GET /api/sensors` - All current readings
  - `GET /api/sensors/<name>` - Specific sensor
  - `GET /api/health` - Device online status

#### 4.1.7 Desktop Notifier (`desktop_notifier/`)
- **Purpose**: Linux desktop popup notifications
- **Method**: `notify-send` command
- **Rate limiting**: 1 notification per 30 seconds
- **Auto-dismiss**: 5 seconds

### 4.2 Data Pipeline

```
ESP32 → MQTT → Telegraf → InfluxDB → Grafana
                                    ↓
                              Historical dashboards
                              Trend analysis
                              Data retention (30 days)
```

### 4.3 Web Dashboard

- Real-time live data via MQTT WebSocket (port 9001)
- Cyberpunk-themed responsive UI
- Shows all sensor readings, alarm status, system state
- Works on mobile and desktop browsers

### 4.4 Node-RED

- Visual flow-based automation engine
- Custom rules can be created without coding
- Integrates with all MQTT topics

---

## 5. MQTT Topic Structure

### 5.1 Published by ESP32

| Topic | Data | Frequency |
|-------|------|-----------|
| `iot/sensors/temperature` | Float (°C) | Every 2s |
| `iot/sensors/humidity` | Float (%) | Every 2s |
| `iot/sensors/heat_index` | Float (°C) | Every 2s |
| `iot/sensors/gas` | Integer (filtered) | Every 2s |
| `iot/sensors/gas_raw` | Integer (raw ADC) | Every 2s |
| `iot/sensors/lux` | Float (lux) | Every 2s |
| `iot/sensors/motion` | "1" or "0" | Every 2s |
| `iot/status/armed` | "1" or "0" | Every 2s |
| `iot/status/alarm` | Alarm type or "none" | Every 2s |
| `iot/status/heartbeat` | Uptime (seconds) | Every 10s |

### 5.2 Commands (Subscribed by ESP32)

| Topic | Payload | Action |
|-------|---------|--------|
| `iot/command/arm` | "1" or "0" | Arm/disarm system |
| `iot/command/buzzer` | "off" | Silence buzzer |

### 5.3 Published by Backend Services

| Topic | Source | Purpose |
|-------|--------|---------|
| `iot/alerts/anomaly` | Anomaly detector | Statistical anomaly alert |
| `iot/alerts/health` | Health monitor | Device offline alert |
| `iot/status/device` | Health monitor | "online"/"offline" |
| `iot/status/geofence` | Geo-fence | "home"/"away" |

---

## 6. Security Features

### 6.1 Physical Security
- 4-digit PIN required to arm/disarm locally
- 3 failed attempts → 30-second lockout
- PIN masked on LCD display (shows `****`)
- Wrong PIN audible feedback (3kHz beep)

### 6.2 Network Security
- MQTT broker allows anonymous access (local network only)
- Gmail uses App Password with TLS encryption
- Docker network isolation between services
- No ports exposed to internet (local network only)

### 6.3 System Resilience
- ESP32 operates offline if MQTT/WiFi fails
- Non-blocking MQTT reconnection (5s retry)
- Gas alarm always active regardless of system state
- OTA updates available without physical access
- Health monitoring detects device failures

---

## 7. Development Stack & Tools

| Category | Technology |
|----------|-----------|
| Hardware Platform | ESP32 (Espressif32) |
| Firmware IDE | PlatformIO (VS Code) |
| Firmware Language | C++ (Arduino framework) |
| Backend Language | Python 3.11 |
| Containerization | Docker & Docker Compose |
| MQTT Broker | Eclipse Mosquitto 2 |
| Time-Series DB | InfluxDB 2 |
| Data Collector | Telegraf |
| Dashboards | Grafana |
| Automation | Node-RED |
| Web Frontend | HTML/CSS/JavaScript (vanilla) |
| Version Control | Git |

---

## 8. Docker Compose Services

```yaml
Services (10 total):
├── mosquitto        (MQTT broker)
├── influxdb         (time-series database)
├── telegraf         (MQTT → InfluxDB bridge)
├── grafana          (historical dashboards)
├── nodered          (flow automation)
├── anomaly_detector (ML-based anomaly detection)
├── rest_api         (HTTP API)
├── health_monitor   (device watchdog)
├── email_notifier   (Gmail alerts)
├── voice_alert      (TTS announcements)
└── geo_fence        (auto arm/disarm)
```

---

## 9. How to Run

### 9.1 Hardware Setup
1. Wire components as per Section 3.2
2. Flash firmware: `pio run --target upload`
3. Monitor serial: `pio device monitor`

### 9.2 Software Setup
```bash
cd software/
# Create .env file with credentials
cp .env.example .env
# Edit .env with your Gmail app password and phone IP

# Start all services
docker compose up -d

# Check status
docker compose ps

# View logs
docker compose logs -f
```

### 9.3 Access Points
| Service | URL |
|---------|-----|
| Web Dashboard | Open `web_dashboard/index.html` |
| Grafana | http://localhost:3000 (admin/admin) |
| Node-RED | http://localhost:1880 |
| REST API | http://localhost:5000/api/sensors |
| InfluxDB | http://localhost:8086 |

---

## 10. Keypad Interface

| Key | Function |
|-----|----------|
| `#` | Enter PIN mode (arm/disarm) |
| `A` | Toggle threshold display on LCD |
| `B` | Set gas threshold (enter value, confirm with #) |
| `C` | Set temperature threshold |
| `D` | Set humidity threshold |
| `*` | Set lux threshold (idle) / Cancel (during input) |
| `0-9` | Numeric input |

---

## 11. Testing & Validation

### 11.1 Hardware Testing
- Each sensor tested individually before integration
- BH1750 verified with I2C scanner (address 0x23)
- LCD contrast adjusted via potentiometer
- Buzzer tested with different PWM frequencies
- Keypad matrix validated key-by-key

### 11.2 Software Testing
- MQTT message flow verified with `mosquitto_sub -t "iot/#" -v`
- Email delivery confirmed with test publish
- Geo-fence tested by toggling phone WiFi
- Voice alert verified with manual alarm trigger
- Desktop notifications tested with mock alarm
- REST API tested with curl/browser

### 11.3 Integration Testing
- Full end-to-end: Sensor → ESP32 → MQTT → Services → Notification
- Remote arm/disarm via MQTT commands
- Alarm triggering with armed system
- Auto arm/disarm via geo-fence

---

## 12. Challenges Faced

1. **ESP32 `tone()` function**: Unlike Arduino Uno, ESP32 doesn't have a native `tone()`. Had to use LEDC (LED Control) peripheral for PWM buzzer control.

2. **I2C bus sharing**: BH1750 (0x23) and LCD (0x27) share the same I2C bus. Required careful initialization order and address management.

3. **MQ-2 warm-up**: Gas sensor reads high values for first 2-3 minutes. Kalman filter helps smooth this, but initial readings are unreliable.

4. **Docker audio access**: Voice alert container needed PulseAudio socket mounting to access host speakers.

5. **MQTT reconnection**: Initial implementation blocked the main loop. Switched to non-blocking reconnect with 5s retry interval.

6. **PIR inverted logic**: Our PIR module outputs LOW when motion detected (active-low), requiring signal inversion in code.

7. **Network isolation**: Geo-fence container needs `network_mode: host` to ping devices on the local network (Docker's bridge network doesn't allow this).

---

## 13. Future Improvements

- **Camera integration**: Add ESP32-CAM for visual verification of intrusions
- **Deep sleep mode**: Battery-powered operation with wake-on-motion
- **Mobile app**: Native Android app instead of web dashboard
- **Multi-zone**: Support multiple rooms with multiple ESP32 nodes
- **Database logging**: Store all alarm events with timestamps for forensic analysis
- **Machine learning**: Predict sensor failures before they happen
- **Solar power**: Outdoor deployment with solar charging

---

## 14. Team Contributions

| Member | Responsibility |
|--------|---------------|
| [Name 1] | Hardware wiring, sensor calibration, testing |
| [Name 2] | ESP32 firmware development, alarm logic |
| [Name 3] | Backend services, Docker setup, MQTT architecture |
| [Name 4] | Web dashboard, Grafana, documentation |

---

## 15. References

1. ESP32 Arduino Core Documentation - https://docs.espressif.com/
2. Eclipse Mosquitto MQTT Broker - https://mosquitto.org/
3. PlatformIO Documentation - https://docs.platformio.org/
4. DHT22 Datasheet - Aosong Electronics
5. MQ-2 Gas Sensor Datasheet - Hanwei Electronics
6. BH1750 Digital Light Sensor Datasheet - ROHM Semiconductor
7. Kalman Filter Tutorial - https://www.kalmanfilter.net/
8. Docker Documentation - https://docs.docker.com/
9. InfluxDB Documentation - https://docs.influxdata.com/
10. Flask Web Framework - https://flask.palletsprojects.com/

---

## 16. Conclusion

This project demonstrates a complete IoT ecosystem from physical sensors to cloud-level analytics. It addresses real societal problems (gas safety, home security) with an affordable, scalable, and intelligent solution. The multi-layered architecture — combining hardware signal processing, real-time communication, machine learning, and multiple notification channels — represents a comprehensive approach to smart home automation that goes beyond simple sensor-to-display projects.

The system's modular microservice design allows individual components to be upgraded, replaced, or scaled independently, making it suitable for real-world deployment scenarios.
