# Smart IoT Project — Complete Technical Deep Dive
## (Viva / Evaluation Preparation Guide)

---

# PART 1: HARDWARE

---

## File: `platformio.ini`

```ini
[env:nodemcu-32s]
platform = espressif32
board = nodemcu-32s
framework = arduino
monitor_speed = 115200
lib_deps =
    adafruit/DHT sensor library@1.4.6
    adafruit/Adafruit Unified Sensor@1.1.14
    chris--a/Keypad@3.1.1
    knolleary/PubSubClient@2.8
    claws/BH1750@1.3.0
    marcoschwartz/LiquidCrystal_I2C@1.1.4
```

### What it does:
This is the **build configuration file** for PlatformIO (our IDE/compiler). It tells the compiler:
- **platform**: We're using Espressif32 (ESP32 chip family)
- **board**: Specifically NodeMCU-32S (defines pin mappings, flash size 4MB, clock 240MHz)
- **framework**: Arduino (we use Arduino functions like `analogRead()`, `digitalWrite()`)
- **monitor_speed**: Serial monitor baud rate (115200 bits/sec)
- **lib_deps**: External libraries to auto-download

### Why this board?
ESP32 has WiFi + Bluetooth built-in, 18 ADC channels, 34 GPIO pins, I2C/SPI/UART, and costs ~$5. It's the most cost-effective IoT microcontroller.

### Evaluator Questions:
- **Q: Why Arduino framework and not ESP-IDF?**
  A: Arduino is simpler, has more community libraries, and is sufficient for our use case. ESP-IDF is lower-level (FreeRTOS), overkill for this project.

- **Q: What does `@1.4.6` mean?**
  A: Pinned version. Ensures reproducible builds — the code won't break if the library updates.

---

## File: `include/config.h`

```cpp
#ifndef CONFIG_H
#define CONFIG_H

// WiFi
#define WIFI_SSID "Abaas"
#define WIFI_PASS "*1122441979#"

// MQTT
#define MQTT_BROKER "192.168.100.199"
#define MQTT_PORT 1883
#define MQTT_CLIENT_ID "esp32_iot_monitor"
#define MQTT_PUB_INTERVAL 2000

// Pins
#define DHT_PIN 4
#define PIR_PIN 27
#define MQ2_ANALOG_PIN 34
#define BUZZER_PIN 26
#define LCD_ADDR 0x27

// Keypad pins
#define ROW1 19
#define ROW2 14
#define ROW3 12
#define ROW4 13
#define COL1 18
#define COL2 5
#define COL3 23
#define COL4 15

// Thresholds
#define TEMP_THRESHOLD 40.0
#define HUM_THRESHOLD 80.0
#define GAS_THRESHOLD 400
#define LUX_THRESHOLD 50.0

// Security
#define DEFAULT_PIN "1234"
#define MAX_PIN_ATTEMPTS 3
#define LOCKOUT_TIME 30000

// Kalman filter
#define KALMAN_Q 0.01
#define KALMAN_R 0.1

// OTA
#define OTA_HOSTNAME "esp32-iot-monitor"

// Heartbeat
#define HEARTBEAT_INTERVAL 10000

#endif
```

### What it does:
Separates **configuration from logic**. All tuneable parameters in one place. If we change WiFi network, we edit ONLY this file — `main.cpp` stays untouched.

### Key Concepts:

**`#ifndef CONFIG_H` / `#define CONFIG_H` / `#endif`** — This is an **include guard**. Prevents the file from being included twice during compilation (which would cause "redefinition" errors).

**`#define`** — Preprocessor macro. At compile time, every occurrence of `WIFI_SSID` is literally replaced with `"Abaas"`. No runtime memory cost.

**`0x27`** — Hexadecimal address for the LCD's I2C interface. The PCF8574 I/O expander on the LCD backpack has this 7-bit address.

**`KALMAN_Q 0.01` and `KALMAN_R 0.1`** — Kalman filter tuning:
- Q (process noise) = 0.01 → we assume the signal changes slowly
- R (measurement noise) = 0.1 → sensor has moderate noise
- Low Q/High R = more smoothing (slower response)
- High Q/Low R = less smoothing (faster response, more noise)

### Evaluator Questions:
- **Q: Why separate config from code?**
  A: Maintainability. When deploying to different environments (university, home), we only change one file.

- **Q: Why is GPIO 34 used for MQ-2?**
  A: GPIO 34-39 on ESP32 are input-only pins with ADC capability. Since MQ-2 is analog input only, we use these pins. They can't do output but have the cleanest ADC readings.

---

## File: `src/main.cpp` — The Firmware

### Section-by-Section Breakdown:

---

### 1. Includes and Objects

```cpp
#include <Arduino.h>      // Core Arduino functions
#include <WiFi.h>         // ESP32 WiFi driver
#include <PubSubClient.h> // MQTT client library
#include <DHT.h>          // Temperature/humidity sensor
#include <Keypad.h>       // 4x4 matrix keypad
#include <ArduinoOTA.h>   // Over-the-air firmware updates
#include <Wire.h>         // I2C communication protocol
#include <BH1750.h>       // Light sensor
#include <LiquidCrystal_I2C.h> // LCD display
#include "config.h"       // Our configuration

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
DHT dht(DHT_PIN, DHT22);
BH1750 lightMeter;
LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);
```

**Why these libraries?**
Each library abstracts complex hardware protocols:
- `Wire.h` handles I2C timing/addressing (bit-banging SCL/SDA would be 100+ lines)
- `PubSubClient` handles MQTT protocol (connect, subscribe, publish, keepalive)
- `DHT.h` handles the custom one-wire protocol of the DHT22

**Object creation:**
- `WiFiClient wifiClient` — creates a TCP socket for network communication
- `PubSubClient mqtt(wifiClient)` — MQTT uses TCP underneath, so it takes the WiFi socket
- `DHT dht(DHT_PIN, DHT22)` — tells the library which pin and which sensor type

---

### 2. I2C Bus Explanation

```cpp
Wire.begin(21, 22);  // SDA=GPIO21, SCL=GPIO22
```

**What is I2C?**
I2C (Inter-Integrated Circuit) is a 2-wire communication bus:
- **SDA** (Serial Data) — carries data bits
- **SCL** (Serial Clock) — clock signal that synchronizes data transfer

**How it works:**
1. Master (ESP32) sends START condition
2. Master sends 7-bit device address + read/write bit
3. Device with matching address sends ACK
4. Data transfer happens
5. Master sends STOP condition

**Our I2C bus:**
```
ESP32 (Master)
  │
  ├── SDA (GPIO 21) ─── BH1750 (address 0x23) ─── LCD (address 0x27)
  │
  └── SCL (GPIO 22) ─── BH1750 (address 0x23) ─── LCD (address 0x27)
```

Both devices share the SAME two wires. They coexist because they have DIFFERENT addresses. When ESP32 sends `0x23`, only BH1750 responds. When it sends `0x27`, only LCD responds.

**Evaluator Questions:**
- **Q: Can two I2C devices have the same address?**
  A: No. They'd both respond and corrupt data. BH1750 has ADDR pin — connect to GND for 0x23 or VCC for 0x5C.

- **Q: Why not use SPI instead?**
  A: SPI needs 4 wires + 1 extra chip-select per device. I2C needs only 2 wires for up to 127 devices. For slow sensors, I2C is simpler.

- **Q: What's the speed?**
  A: Standard mode = 100 kHz, Fast mode = 400 kHz. Both are fine for our sensor readings.

---

### 3. Keypad Matrix

```cpp
const byte ROWS = 4, COLS = 4;
char hexaKeys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
byte rowPins[ROWS] = {ROW1, ROW2, ROW3, ROW4};  // 19, 14, 12, 13
byte colPins[COLS] = {COL1, COL2, COL3, COL4};  // 18, 5, 23, 15
Keypad keypad = Keypad(makeKeymap(hexaKeys), rowPins, colPins, ROWS, COLS);
```

**How a matrix keypad works:**
Instead of 16 separate wires (one per key), we use 4 rows + 4 columns = 8 wires.

```
        COL1  COL2  COL3  COL4
ROW1  [  1  ] [  2  ] [  3  ] [  A  ]
ROW2  [  4  ] [  5  ] [  6  ] [  B  ]
ROW3  [  7  ] [  8  ] [  9  ] [  C  ]
ROW4  [  *  ] [  0  ] [  #  ] [  D  ]
```

**Scanning algorithm:**
1. Set ROW1 HIGH, ROW2-4 LOW
2. Read all columns — if COL3 is HIGH, key at (ROW1, COL3) = '3' is pressed
3. Repeat for each row
4. This happens thousands of times per second

The `Keypad` library does this automatically inside `keypad.getKey()`.

---

### 4. Kalman Filter

```cpp
float kalmanFilter(float measurement) {
  if (!kalmanInit) {
    kalmanEstimate = measurement;
    kalmanInit = true;
    return measurement;
  }
  // prediction step
  kalmanError = kalmanError + KALMAN_Q;
  // update step
  float gain = kalmanError / (kalmanError + KALMAN_R);
  kalmanEstimate = kalmanEstimate + gain * (measurement - kalmanEstimate);
  kalmanError = (1 - gain) * kalmanError;
  return kalmanEstimate;
}
```

**Why do we need this?**
The MQ-2 gas sensor outputs noisy analog voltage. Raw ADC readings fluctuate ±50 even in clean air. Without filtering, we'd get false alarms.

**How Kalman filter works (simplified):**
1. **Predict**: Assume the value didn't change much → `error grows by Q`
2. **Update**: Get new measurement → blend it with prediction
3. **Kalman Gain** = how much to trust the measurement vs prediction
   - If error is high → trust measurement more (gain → 1)
   - If noise is high (R large) → trust prediction more (gain → 0)

**Result:**
```
Raw readings:   232, 169, 250, 145, 195, 280, 160
Filtered:       232, 200, 205, 199, 198, 206, 201
```
Smooth output, fast response to real changes, rejects noise.

**Evaluator Questions:**
- **Q: Why not just use a moving average?**
  A: Moving average adds delay. Kalman adapts its gain — responds fast to real changes, smooths noise. It's optimal for Gaussian noise.

- **Q: What if there's a real gas leak?**
  A: The value stays high across multiple readings. Kalman converges to the true value within 3-5 samples (~6-10 seconds). That's fast enough for safety.

---

### 5. WiFi Connection

```cpp
void connectWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  int tries = 0;
  while (WiFi.status() != WL_CONNECTED && tries < 20) {
    delay(500);
    tries++;
  }
}
```

**What happens inside `WiFi.begin()`:**
1. ESP32's radio module scans for the SSID
2. Sends authentication frame (WPA2 4-way handshake)
3. Gets IP address via DHCP
4. Now has a TCP/IP stack ready for connections

**Why 20 retries?** 20 × 500ms = 10 seconds max wait. If WiFi isn't available, the system continues offline — sensors and keypad still work.

---

### 6. MQTT Communication

```cpp
mqtt.setServer(MQTT_BROKER, MQTT_PORT);
mqtt.setCallback(mqttCallback);
mqtt.subscribe("iot/command/#");
mqtt.publish("iot/sensors/temperature", String(temperature, 1).c_str());
```

**What is MQTT?**
Message Queuing Telemetry Transport — lightweight publish/subscribe messaging protocol designed for IoT.

**Key concepts:**
- **Broker**: Central server (Mosquitto). All messages go through it.
- **Topic**: Named channel like `iot/sensors/temperature`. Hierarchical with `/`.
- **Publish**: Send a message to a topic.
- **Subscribe**: Listen to a topic (supports wildcards: `#` = all subtopics).
- **QoS**: Quality of Service (0 = fire-and-forget, 1 = at least once, 2 = exactly once). We use 0 for speed.

**Why MQTT over HTTP?**
- MQTT packet overhead: ~2 bytes. HTTP: ~200+ bytes headers.
- MQTT maintains persistent TCP connection. HTTP opens/closes per request.
- MQTT supports push (broker pushes to subscribers). HTTP requires polling.
- MQTT uses ~10x less bandwidth — critical for IoT.

**Our topic structure:**
```
iot/
├── sensors/
│   ├── temperature    (ESP32 publishes)
│   ├── humidity       (ESP32 publishes)
│   ├── gas            (ESP32 publishes)
│   ├── lux            (ESP32 publishes)
│   └── motion         (ESP32 publishes)
├── status/
│   ├── armed          (ESP32 publishes)
│   ├── alarm          (ESP32 publishes)
│   ├── heartbeat      (ESP32 publishes)
│   ├── device         (Health monitor publishes)
│   └── geofence       (Geo-fence publishes)
├── command/
│   ├── arm            (Services publish, ESP32 subscribes)
│   └── buzzer         (Services publish, ESP32 subscribes)
└── alerts/
    ├── anomaly        (Anomaly detector publishes)
    └── health         (Health monitor publishes)
```

**Evaluator Questions:**
- **Q: What if MQTT broker goes down?**
  A: ESP32 continues reading sensors, checking alarms, accepting keypad input — just doesn't publish. Non-blocking reconnect every 5 seconds.

- **Q: Why port 1883 AND 9001?**
  A: 1883 = standard MQTT over TCP (for ESP32, Python services). 9001 = MQTT over WebSocket (for web browser dashboard — browsers can't do raw TCP).

---

### 7. Alarm Logic

```cpp
void checkAlarms() {
  if (gasFiltered > gasThreshold) { alarmType = "gas"; alarmActive = true; }
  else if (armed) {
    if (motionDetected && lux < luxThreshold) { alarmType = "intrusion"; }
    else if (motionDetected) { alarmType = "motion"; }
  }
}
```

**Why is gas ALWAYS active?**
Gas leaks can kill regardless of whether the system is "armed". It's a safety-critical alarm that overrides all other logic.

**Why combine motion + light for "intrusion"?**
Context-aware intelligence:
- Daytime motion with lights on = probably normal activity
- Motion in a dark room while armed = suspicious (someone sneaking in without turning lights on)

This is **sensor fusion** — combining multiple sensors for better decision-making.

---

### 8. Buzzer PWM (LEDC)

```cpp
ledcSetup(0, 2000, 8);       // channel 0, 2000Hz, 8-bit resolution
ledcAttachPin(BUZZER_PIN, 0);
ledcWriteTone(0, 4000);       // output 4000Hz tone
```

**Why not `digitalWrite(HIGH)`?**
`digitalWrite` gives a constant voltage — buzzer just clicks once. To make sound, we need a FREQUENCY — the buzzer membrane must vibrate at audible rates (20Hz-20kHz).

**ESP32 LEDC (LED Control):**
Originally designed for LED dimming, but it's a general-purpose PWM generator. It has 16 channels, each can generate independent frequencies.

**Our siren effect:**
```cpp
ledcWriteTone(0, (millis() / 150) % 2 == 0 ? 4000 : 1000);
```
Every 150ms, switches between 4000Hz and 1000Hz. Human ear perceives this as an urgent siren.

---

### 9. OTA (Over-The-Air Updates)

```cpp
ArduinoOTA.setHostname("esp32-iot-monitor");
ArduinoOTA.begin();
// In loop:
ArduinoOTA.handle();
```

**What it does:**
Allows uploading new firmware over WiFi instead of USB cable. PlatformIO detects the device on the network and can flash it wirelessly.

**Why?**
In a deployed system (sensor mounted on wall/ceiling), you can't easily plug in USB. OTA lets you update code remotely.

---

### 10. Sensor Reading Timing

```cpp
void readSensors() {
  motionDetected = !digitalRead(PIR_PIN);  // every loop (instant)
  
  if (millis() - lastSensorRead < 2000) return;  // rest every 2s
  lastSensorRead = millis();
  // ... read DHT, gas, light
}
```

**Why different timing?**
- **PIR**: Must be checked every loop iteration (~1ms). Motion events are momentary — if we only check every 2s, we might miss a quick motion.
- **DHT22**: Physically cannot read faster than every 2 seconds (internal capacitor needs time to charge). Reading too fast gives NaN.
- **MQ-2**: Analog read is instant, but 2s intervals are enough for gas detection (gas doesn't appear/disappear in milliseconds).

**`millis()` vs `delay()`:**
We use `millis()` for non-blocking timing. `delay(2000)` would freeze EVERYTHING for 2 seconds — no keypad, no MQTT, no alarms. `millis()` lets us check "has 2 seconds passed?" while doing other work.

---

# PART 2: SOFTWARE BACKEND

---

## File: `docker-compose.yml`

### What is Docker?
Docker packages an application + all its dependencies into an isolated **container**. Each container thinks it's the only process running.

### What is Docker Compose?
Defines and runs **multiple containers** as one system. One command (`docker compose up`) starts all 10 services.

### Key concepts in our compose file:

```yaml
services:
  mosquitto:
    image: eclipse-mosquitto:2     # Pre-built image from Docker Hub
    ports:
      - "1883:1883"               # Map host port to container port
    volumes:
      - ./mosquitto/mosquitto.conf:/mosquitto/config/mosquitto.conf  # Mount config
    restart: unless-stopped        # Auto-restart on crash

  email_notifier:
    build: ./email_notifier        # Build from local Dockerfile
    depends_on:
      - mosquitto                  # Start AFTER mosquitto is running
    environment:
      - SMTP_USER=${EMAIL_USER}    # Read from .env file
```

**`image` vs `build`:**
- `image: eclipse-mosquitto:2` — download ready-made container from Docker Hub
- `build: ./email_notifier` — build container from our Dockerfile

**`ports: "1883:1883"`:**
Format is `host_port:container_port`. Makes the container's port 1883 accessible from outside Docker.

**`depends_on`:**
Ensures services start in correct order. Email notifier won't start until Mosquitto is ready.

**`volumes`:**
- Named volumes (`mosquitto_data:`) — persistent storage that survives container restarts
- Bind mounts (`./mosquitto.conf:/...`) — map a host file into the container

**`network_mode: host` (geo_fence):**
Normally Docker creates an isolated network. Geo-fence needs `host` mode to ping devices on the real local network.

**`${EMAIL_USER}`:**
Reads from `.env` file. Keeps secrets out of the compose file (which is in git).

**Evaluator Questions:**
- **Q: Why Docker instead of running directly?**
  A: Isolation (services can't interfere), reproducibility (works same on any machine), easy deployment (one command starts everything), dependency management (each service has its own Python version/packages).

- **Q: What happens if one service crashes?**
  A: `restart: unless-stopped` auto-restarts it. Other services are unaffected — microservice isolation.

---

## File: `mosquitto/mosquitto.conf`

```conf
listener 1883
listener 9001
protocol websockets
allow_anonymous true
persistence true
persistence_location /mosquitto/data/
log_dest stdout
```

**Line by line:**
- `listener 1883` — accept TCP connections on port 1883 (standard MQTT)
- `listener 9001` + `protocol websockets` — accept WebSocket connections on 9001 (for browsers)
- `allow_anonymous true` — no username/password required (OK for local network)
- `persistence true` — save retained messages to disk (survive broker restart)
- `log_dest stdout` — send logs to Docker's log system

**Evaluator Questions:**
- **Q: Is `allow_anonymous true` secure?**
  A: For local network, yes. For internet-facing deployment, we'd add username/password authentication and TLS encryption.

---

## File: `telegraf/telegraf.conf`

```toml
[agent]
  interval = "5s"
  flush_interval = "5s"

[[inputs.mqtt_consumer]]
  servers = ["tcp://mosquitto:1883"]
  topics = ["iot/sensors/#", "iot/status/#", "iot/alerts/#"]
  data_format = "value"
  data_type = "float"

[[outputs.influxdb_v2]]
  urls = ["http://influxdb:8086"]
  token = "$INFLUX_TOKEN"
  organization = "smart_iot"
  bucket = "iot_data"
```

**What Telegraf does:**
It's a **data pipeline** — takes data from one place (MQTT) and puts it in another (InfluxDB). We don't write any code for this.

**Why?**
Without Telegraf, we'd need to write a custom Python script to read MQTT and insert into InfluxDB. Telegraf does this with zero code — just configuration.

**`"tcp://mosquitto:1883"`** — Uses Docker's internal DNS. Container name "mosquitto" resolves to that container's IP automatically.

---

## File: `anomaly_detection/detector.py`

```python
WINDOW = 100        # keep last 100 readings
Z_THRESHOLD = 3.0   # alert if z-score exceeds 3

windows = {s: deque(maxlen=WINDOW) for s in SENSORS}

# on each message:
windows[sensor].append(value)
mean = np.mean(windows[sensor])
std = np.std(windows[sensor])
z = abs((value - mean) / std)
if z > Z_THRESHOLD:
    publish alert
```

**What is Z-score?**
Z = (value - mean) / standard_deviation

It tells us "how many standard deviations is this value from the average?"
- Z = 1: within 68% of normal data
- Z = 2: within 95% of normal data
- Z = 3: within 99.7% of normal data → **anything beyond is highly unusual**

**Why 100-sample window?**
Too small (10) → too sensitive, false alarms on normal variation.
Too large (1000) → too slow to detect real anomalies.
100 samples × 2s interval = 200 seconds of context. Good balance.

**Why `deque(maxlen=100)`?**
A deque with maxlen automatically removes the oldest element when full. We always have the latest 100 readings — no memory growth.

**Evaluator Questions:**
- **Q: What's the difference between threshold alarms and anomaly detection?**
  A: Threshold: "Is temperature > 40?" Anomaly: "Is temperature unusual compared to recent history?" A sudden jump from 25→35 is anomalous even though it's below 40.

- **Q: Why not use machine learning like neural networks?**
  A: Z-score is simple, interpretable, and works in real-time with minimal resources. Neural networks need training data and GPU. For IoT edge computing, statistical methods are appropriate.

---

## File: `email_notifier/notifier.py`

```python
COOLDOWN = 60
last_sent = 0

def send_email(alarm_type):
    global last_sent
    now = time.time()
    if now - last_sent < COOLDOWN:
        return  # rate limiting
    last_sent = now
    # ... SMTP send
```

**Rate Limiting Concept:**
The alarm topic fires every 2 seconds while alarm is active. Without rate limiting, you'd get 30 emails per minute. We implement a **cooldown** — after sending one email, ignore all triggers for 60 seconds.

**SMTP Flow:**
```
Our script → TCP connection → smtp.gmail.com:587
  → STARTTLS (encrypt connection)
  → LOGIN (app password)
  → SEND message
  → QUIT
```

---

## File: `geo_fence/fence.py`

```python
def is_phone_on_network():
    result = subprocess.run(["ping", "-c", "1", "-W", "2", PHONE_IP])
    return result.returncode == 0
```

**How geo-fencing works:**
1. Every 30 seconds, send one ICMP ping packet to phone's IP
2. If phone responds → it's on the WiFi → user is home
3. If no response → phone left the network → user is away
4. Only act on STATE CHANGES (not every check)

**Why ping?**
- Simplest possible network presence detection
- Works with any phone (no app needed)
- No configuration on the phone
- ICMP is universal protocol

**`network_mode: host` in Docker:**
Normally Docker containers have their own virtual network. They can't ping devices on your real local network (192.168.x.x). `host` mode gives the container direct access to the host's network interfaces.

**Evaluator Questions:**
- **Q: What if the phone goes to sleep and stops responding to pings?**
  A: Most phones respond to pings even in sleep mode (WiFi stays connected). If a phone has aggressive WiFi-off-during-sleep, it would appear "away" — system would arm. This is actually desirable (phone sleeping = user likely sleeping = should be armed).

---

## File: `voice_alert/alert.py`

```python
subprocess.run(["espeak", "-s", "140", "-v", "en", text], timeout=10)
```

**What is TTS (Text-to-Speech)?**
Converts text string to audible speech through the computer's speakers.

**espeak:**
Open-source speech synthesizer. `-s 140` = speed (words per minute), `-v en` = English voice.

**Docker audio access:**
```yaml
volumes:
  - /run/user/1000/pulse:/run/user/1000/pulse  # PulseAudio socket
  - /dev/snd:/dev/snd                          # Sound devices
```
We mount the host's PulseAudio socket into the container so it can play audio through the host speakers.

---

## File: `health_monitor/monitor.py`

```python
TIMEOUT = 30

def check_health(client):
    if time.time() - last_heartbeat > TIMEOUT and device_online:
        device_online = False
        client.publish("iot/status/device", "offline")
```

**Heartbeat Pattern:**
- ESP32 sends "I'm alive" every 10 seconds
- Health monitor listens
- If no message for 30 seconds → 3 missed heartbeats → assume dead

**Why 3 missed heartbeats?**
1 missed = could be network glitch. 3 missed = device is truly down. This avoids false offline alerts from temporary WiFi hiccups.

---

## File: `rest_api/app.py`

```python
app = Flask(__name__)
latest = {}

@app.route("/api/sensors")
def sensors():
    return jsonify(latest)
```

**Why REST API when we have MQTT?**
- MQTT is push-based (great for real-time)
- REST is pull-based (great for mobile apps, one-time checks, third-party integrations)
- Not all clients support MQTT. Any HTTP client (curl, browser, Postman) can use REST.

**How it bridges:**
Python thread subscribes to MQTT in background → stores latest values → Flask serves them on HTTP request.

---

## File: `web_dashboard/index.html`

Connects to MQTT broker via **WebSocket** (port 9001):
```javascript
client = mqtt.connect('ws://localhost:9001');
client.subscribe('iot/sensors/#');
client.on('message', function(topic, msg) {
  // update DOM with new values
});
```

**Why WebSocket?**
Browsers can't make raw TCP connections (security restriction). WebSocket is a browser-compatible protocol that maintains a persistent connection — perfect for real-time data streaming.

---

# PART 3: COMMUNICATION ARCHITECTURE

## Full Data Flow Diagram

```
┌──────────┐   WiFi/TCP    ┌────────────┐   Docker Network   ┌──────────────┐
│  ESP32   │──────────────→│  Mosquitto │──────────────────→│  Telegraf    │
│(sensors) │  MQTT:1883    │  (Broker)  │                   │  (Bridge)    │
└──────────┘               └────────────┘                   └──────┬───────┘
                                 │                                  │
                    ┌────────────┼────────────┐                    ▼
                    │            │            │            ┌──────────────┐
                    ▼            ▼            ▼            │  InfluxDB    │
             ┌───────────┐┌──────────┐┌──────────┐       │  (Database)  │
             │  Email    ││  Voice   ││  Anomaly │       └──────┬───────┘
             │  Notifier ││  Alert   ││  Detect. │              │
             └───────────┘└──────────┘└──────────┘              ▼
                    │            │            │            ┌──────────────┐
                    ▼            ▼            ▼            │   Grafana    │
              ┌─────────┐  ┌────────┐  ┌──────────┐      │ (Dashboards) │
              │  Gmail  │  │Speaker │  │  MQTT    │      └──────────────┘
              └─────────┘  └────────┘  │  Alert   │
                                       └──────────┘
```

## Protocol Stack

```
Application:    MQTT messages (JSON/string payloads)
Transport:      TCP (reliable, ordered delivery)
Network:        IP (IPv4, 192.168.x.x addressing)
Data Link:      WiFi (802.11n, 2.4GHz)
Physical:       Radio waves (ESP32 antenna)
```

---

# PART 4: KEY CONCEPTS EVALUATORS ASK

### Q: What is a microservice architecture?
A: Each service does ONE thing, runs independently, communicates via messages (MQTT). If one fails, others continue. Easy to scale, update, and debug individually.

### Q: What is pub/sub pattern?
A: Publishers don't know who subscribes. Subscribers don't know who publishes. The broker handles routing. This **decouples** services — we can add new subscribers without changing the publisher (ESP32).

### Q: What is a Docker volume?
A: Persistent storage that survives container restarts/rebuilds. Our InfluxDB data lives in a volume — even if we rebuild the container, historical data is preserved.

### Q: What is sensor fusion?
A: Combining data from multiple sensors to make better decisions than any single sensor alone. Our example: PIR (motion) + BH1750 (light) = intrusion detection (motion in dark is more suspicious than motion in light).

### Q: Why I2C and not SPI for BH1750 and LCD?
A: I2C uses 2 wires for any number of devices. SPI needs 3 wires + 1 per device. For 2 slow devices (sensor reads 1/sec, LCD updates 1/2sec), I2C's lower speed is irrelevant and wiring is simpler.

### Q: What is OTA and why is it important?
A: Over-The-Air firmware update. In real deployment, sensors are mounted in hard-to-reach places. OTA lets us push code updates via WiFi without physical USB access.

### Q: What is rate limiting and why is it needed?
A: Restricting how often an action occurs. Our alarm publishes every 2 seconds — without rate limiting, email would send 30/minute, voice would speak continuously. 60s email cooldown + 30s voice cooldown keeps notifications useful without spam.

### Q: What is signal processing in this context?
A: Raw sensor data has noise (random fluctuations). Signal processing (Kalman filter) extracts the true value from noisy measurements. This is the difference between a prototype and a production system.

### Q: What makes this different from a simple Arduino alarm?
A: 
1. **Intelligence**: Context-aware decisions (not just threshold comparison)
2. **Connectivity**: Cloud integration, remote access, historical analytics
3. **Resilience**: Works offline, auto-reconnects, health monitoring
4. **Architecture**: Microservices, not monolithic — professional engineering approach
5. **Signal processing**: Kalman filter, anomaly detection
6. **Automation**: Geo-fencing, auto arm/disarm
7. **Multi-channel alerts**: Email, voice, desktop, web — not just a buzzer
