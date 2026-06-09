#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <Keypad.h>
#include <ArduinoOTA.h>
#include <Wire.h>
#include <BH1750.h>
#include <LiquidCrystal_I2C.h>
#include "config.h"

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
DHT dht(DHT_PIN, DHT22);
BH1750 lightMeter;
LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);  // 16 columns 2 rows

// keypad setup - 4x4 matrix keypad
const byte ROWS = 4;
const byte COLS = 4;
char hexaKeys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
byte rowPins[ROWS] = {ROW1, ROW2, ROW3, ROW4};
byte colPins[COLS] = {COL1, COL2, COL3, COL4};
Keypad keypad = Keypad(makeKeymap(hexaKeys), rowPins, colPins, ROWS, COLS);

// ---------- Global Variables ----------

// sensor readings
float temperature = 0;
float humidity = 0;
float heatIndex = 0;
float lux = 0;        // light level from BH1750
int gasFiltered = 0;  // after kalman filter
int gasRaw = 0;       // raw analog reading
bool motionDetected = false;
int pirCount = 0;

// system state
bool armed = false;
bool alarmActive = false;
String alarmType = "none";

// thresholds - these can be changed from keypad
float tempThreshold = TEMP_THRESHOLD;
float humThreshold = HUM_THRESHOLD;
int gasThreshold = GAS_THRESHOLD;
float luxThreshold = LUX_THRESHOLD;

// PIN entry stuff
String pinInput = "";
bool pinMode_ = false;   // true when user is entering pin
bool thresholdMode = false;  // true when setting threshold
char thresholdTarget = 0;
String thresholdInput = "";
int pinAttempts = 0;
unsigned long lockoutStart = 0;

// for kalman filter (we learned this from signal processing class)
float kalmanEstimate = 0;
float kalmanError = 1.0;
bool kalmanInit = false;

// timing variables so we dont spam mqtt
unsigned long lastPublish = 0;
unsigned long lastSensorRead = 0;
unsigned long lastHeartbeat = 0;
unsigned long lastLcdUpdate = 0;

// lcd flag for showing thresholds
bool showThresholds = false;


// ========== HELPER FUNCTIONS ==========

// this function shows text on LCD, clears it first
void lcdShow(const char* line1, const char* line2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1);
  lcd.setCursor(0, 1);
  lcd.print(line2);
}

// overload without second line
void lcdShow(const char* line1) {
  lcdShow(line1, "");
}

/*
 * Kalman Filter - smooths out the noisy gas sensor readings
 * we studied this in DSP class, basically it predicts the next value
 * and then corrects it with the actual measurement
 * Q = process noise, R = measurement noise (defined in config.h)
 */
float kalmanFilter(float measurement) {
  if (!kalmanInit) {
    // first time, just use the measurement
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


// ========== WIFI & MQTT ==========

void connectWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  lcdShow("WiFi...", WIFI_SSID);
  Serial.print("WiFi connecting");
  
  int tries = 0;
  while (WiFi.status() != WL_CONNECTED && tries < 20) {
    delay(500);
    Serial.print(".");
    tries++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.print("WiFi OK - IP: ");
    Serial.println(WiFi.localIP());
    lcdShow("WiFi OK", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("\nWiFi FAILED - will run offline");
    lcdShow("WiFi FAILED", "Running offline");
  }
  delay(1000);
}

// this handles messages coming from MQTT (remote commands)
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  // convert payload to string
  String msg = "";
  for (unsigned int i = 0; i < length; i++) {
    msg += (char)payload[i];
  }
  
  String t = String(topic);
  
  // remote arm/disarm command
  if (t == "iot/command/arm") {
    if (msg == "1") {
      armed = true;
    } else {
      armed = false;
      alarmActive = false;
      ledcWriteTone(0, 0);  // turn off buzzer
    }
    lcdShow("Remote Command", armed ? ">>> ARMED <<<" : ">>> DISARMED <<<");
    Serial.print("Remote ");
    Serial.println(armed ? "ARMED" : "DISARMED");
  }
  // remote buzzer off
  else if (t == "iot/command/buzzer" && msg == "off") {
    alarmActive = false;
    ledcWriteTone(0, 0);
    lcdShow("Buzzer OFF", "Remote silence");
  }
}

void connectMQTT() {
  if (mqtt.connected()) return;  // already connected
  
  // dont try too often - every 5 seconds max
  static unsigned long lastAttempt = 0;
  static bool firstTry = true;
  static bool reported = false;
  
  if (!firstTry && millis() - lastAttempt < 5000) return;
  firstTry = false;
  lastAttempt = millis();
  
  if (mqtt.connect(MQTT_CLIENT_ID)) {
    mqtt.subscribe("iot/command/#");  // subscribe to all commands
    Serial.println("MQTT connected!");
    reported = false;
  } else {
    if (!reported) {
      Serial.println("MQTT unavailable - running offline");
      reported = true;
    }
  }
}


// ========== SENSOR READING ==========

void readSensors() {
  // PIR is checked every loop iteration (needs to be fast)
  // our PIR module is active LOW so we invert it
  motionDetected = !digitalRead(PIR_PIN);
  
  // other sensors only every 2 seconds (DHT22 is slow)
  if (millis() - lastSensorRead < 2000) return;
  lastSensorRead = millis();
  
  // read temperature and humidity
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  
  // only update if reading is valid (sometimes DHT gives NaN)
  if (!isnan(t)) temperature = t;
  if (!isnan(h)) humidity = h;
  if (!isnan(t) && !isnan(h)) {
    heatIndex = dht.computeHeatIndex(temperature, humidity, false);  // false = celsius
  }
  
  // read gas sensor (analog)
  gasRaw = analogRead(MQ2_ANALOG_PIN);
  gasFiltered = (int)kalmanFilter((float)gasRaw);  // smooth it out
  
  // read light sensor
  if (lightMeter.measurementReady()) {
    lux = lightMeter.readLightLevel();
  }
}


// ========== ALARM LOGIC ==========
/*
 * Priority system for alarms:
 * 1. Gas is ALWAYS checked (even when disarmed) - safety first
 * 2. Other alarms only when armed
 * 3. Motion + dark = "intrusion" (more serious than just motion)
 */
void checkAlarms() {
  alarmType = "none";
  
  // gas alarm - always active regardless of arm state
  if (gasFiltered > gasThreshold) {
    alarmType = "gas";
    alarmActive = true;
  }
  else if (armed) {
    // these only trigger when system is armed
    if (temperature > tempThreshold) {
      alarmType = "temperature";
      alarmActive = true;
    }
    else if (humidity > humThreshold) {
      alarmType = "humidity";
      alarmActive = true;
    }
    else if (motionDetected && lux < luxThreshold) {
      // motion in dark room = intrusion (more serious)
      alarmType = "intrusion";
      alarmActive = true;
    }
    else if (motionDetected) {
      alarmType = "motion";
      alarmActive = true;
    }
    else {
      alarmActive = false;
    }
  }
  else {
    alarmActive = false;
  }
  
  // buzzer control using PWM (ledc)
  if (alarmActive) {
    if (alarmType == "intrusion") {
      // siren effect - alternates between high and low frequency
      // this makes it more noticeable than a steady tone
      if ((millis() / 150) % 2 == 0) {
        ledcWriteTone(0, 4000);  // high pitch
      } else {
        ledcWriteTone(0, 1000);  // low pitch
      }
    } else {
      ledcWriteTone(0, 2000);  // steady tone for other alarms
    }
  } else {
    ledcWriteTone(0, 0);  // off
  }
}


// ========== LCD UPDATE ==========

void updateLcd() {
  // dont update LCD when user is typing something
  if (pinMode_ || thresholdMode) return;
  if (millis() - lastLcdUpdate < 2000) return;
  lastLcdUpdate = millis();
  
  char line1[17];
  char line2[17];
  
  if (alarmActive) {
    snprintf(line1, 17, "!! ALARM !!");
    snprintf(line2, 17, "%s", alarmType.c_str());
  }
  else if (showThresholds) {
    // show threshold values when A is toggled
    snprintf(line1, 17, "T>%.0f H>%.0f", tempThreshold, humThreshold);
    snprintf(line2, 17, "G>%d L<%.0f", gasThreshold, luxThreshold);
  }
  else {
    // normal display - show sensor readings
    snprintf(line1, 17, "T:%.1fC H:%.0f%%", temperature, humidity);
    snprintf(line2, 17, "G:%d %s %s", gasFiltered, motionDetected ? "MOT" : "---", armed ? "ARM" : "");
  }
  
  // print to lcd (clear each line first)
  lcd.setCursor(0, 0);
  lcd.print("                ");  // clear line
  lcd.setCursor(0, 0);
  lcd.print(line1);
  lcd.setCursor(0, 1);
  lcd.print("                ");
  lcd.setCursor(0, 1);
  lcd.print(line2);
}


// ========== MQTT PUBLISHING ==========

void publishData() {
  if (millis() - lastPublish < MQTT_PUB_INTERVAL) return;
  lastPublish = millis();
  
  // always print to serial for debugging
  Serial.printf("Gas:%d T:%.1f H:%.1f HI:%.1f Lux:%.1f Motion:%s %s\n",
    gasFiltered, temperature, humidity, heatIndex, lux,
    motionDetected ? "YES" : "no", armed ? "[ARMED]" : "");
  
  // only publish to mqtt if connected
  if (!mqtt.connected()) return;
  
  // publish all sensor data
  mqtt.publish("iot/sensors/temperature", String(temperature, 1).c_str());
  mqtt.publish("iot/sensors/humidity", String(humidity, 1).c_str());
  mqtt.publish("iot/sensors/heat_index", String(heatIndex, 1).c_str());
  mqtt.publish("iot/sensors/gas", String(gasFiltered).c_str());
  mqtt.publish("iot/sensors/gas_raw", String(gasRaw).c_str());
  mqtt.publish("iot/sensors/lux", String(lux, 1).c_str());
  mqtt.publish("iot/sensors/motion", motionDetected ? "1" : "0");
  mqtt.publish("iot/status/armed", armed ? "1" : "0");
  mqtt.publish("iot/status/alarm", alarmType.c_str());
  
  // heartbeat every 10 seconds so backend knows we're alive
  if (millis() - lastHeartbeat >= HEARTBEAT_INTERVAL) {
    lastHeartbeat = millis();
    mqtt.publish("iot/status/heartbeat", String(millis() / 1000).c_str());
  }
}


// ========== KEYPAD HANDLING ==========
/*
 * Keypad controls:
 * # = enter PIN to arm/disarm
 * A = show/hide thresholds on LCD
 * B = set gas threshold
 * C = set temperature threshold  
 * D = set humidity threshold
 * * = set lux threshold (in idle) or cancel (during input)
 * 
 * PIN is 4 digits, 3 wrong attempts = 30 second lockout
 */
void handleKeypad() {
  char key = keypad.getKey();
  if (!key) return;  // no key pressed
  
  // check if locked out
  if (pinAttempts >= MAX_PIN_ATTEMPTS) {
    if (millis() - lockoutStart < LOCKOUT_TIME) {
      lcdShow("LOCKED!", "Wait 30s");
      Serial.println("LOCKED 30s");
      return;
    }
    pinAttempts = 0;  // lockout expired
  }
  
  // ---- PIN ENTRY MODE ----
  if (pinMode_) {
    if (key == '*') {
      // cancel pin entry
      pinMode_ = false;
      pinInput = "";
      lcdShow("Cancelled");
      return;
    }
    if (key >= '0' && key <= '9') {
      pinInput += key;
      
      // show masked pin on LCD
      char mask[17];
      snprintf(mask, 17, "PIN: %s", String("****").substring(0, pinInput.length()).c_str());
      lcdShow("Enter PIN:", mask);
      Serial.printf("PIN: %s\n", String("****").substring(0, pinInput.length()).c_str());
      
      // check when 4 digits entered
      if (pinInput.length() == 4) {
        if (pinInput == DEFAULT_PIN) {
          // correct pin - toggle armed state
          armed = !armed;
          pinAttempts = 0;
          lcdShow(armed ? ">>> ARMED <<<" : ">>> DISARMED <<<", "PIN accepted");
          Serial.printf(">>> %s <<<\n", armed ? "ARMED" : "DISARMED");
        } else {
          // wrong pin
          pinAttempts++;
          lockoutStart = millis();
          lcdShow("Wrong PIN!", "Try again");
          Serial.println("Wrong PIN!");
          // beep for wrong pin
          ledcWriteTone(0, 3000);
          delay(300);
          ledcWriteTone(0, 0);
        }
        pinMode_ = false;
        pinInput = "";
      }
    }
    return;
  }
  
  // ---- THRESHOLD SETTING MODE ----
  if (thresholdMode) {
    if (key == '*') {
      // cancel
      thresholdMode = false;
      thresholdInput = "";
      lcdShow("Cancelled");
      return;
    }
    if (key == '#') {
      // confirm threshold value
      int val = thresholdInput.toInt();
      
      if (thresholdTarget == 'B') gasThreshold = val;
      else if (thresholdTarget == 'C') tempThreshold = val;
      else if (thresholdTarget == 'D') humThreshold = val;
      else if (thresholdTarget == 'L') luxThreshold = val;
      
      char msg[17];
      snprintf(msg, 17, "Set to: %d", val);
      lcdShow("Threshold saved", msg);
      Serial.printf("Threshold set: %d\n", val);
      thresholdMode = false;
      thresholdInput = "";
      return;
    }
    if (key >= '0' && key <= '9') {
      thresholdInput += key;
      char msg[17];
      snprintf(msg, 17, "Value: %s", thresholdInput.c_str());
      lcdShow("Enter value:", msg);
      Serial.printf("Val: %s\n", thresholdInput.c_str());
    }
    return;
  }
  
  // ---- IDLE MODE (main menu) ----
  switch (key) {
    case '#':
      // start pin entry
      pinMode_ = true;
      pinInput = "";
      lcdShow("Enter PIN:", "PIN: ");
      Serial.println("Enter PIN:");
      break;
      
    case 'A':
      // toggle threshold display
      showThresholds = !showThresholds;
      Serial.printf("Thresholds T>%.0f H>%.0f G>%d L<%.0f\n", 
        tempThreshold, humThreshold, gasThreshold, luxThreshold);
      break;
      
    case 'B':
    case 'C':
    case 'D':
      // enter threshold setting mode
      thresholdMode = true;
      thresholdTarget = key;
      thresholdInput = "";
      {
        char msg[17];
        snprintf(msg, 17, "Set %s:", key=='B' ? "Gas" : key=='C' ? "Temp" : "Hum");
        lcdShow(msg, "Enter value:");
      }
      Serial.printf("Set %s threshold:\n", key=='B' ? "Gas" : key=='C' ? "Temp" : "Hum");
      break;
      
    case '*':
      // set lux threshold
      thresholdMode = true;
      thresholdTarget = 'L';
      thresholdInput = "";
      lcdShow("Set Lux:", "Enter value:");
      Serial.println("Set Lux threshold:");
      break;
      
    default:
      Serial.printf("Key: %c\n", key);
      break;
  }
}


// ========== SETUP ==========

void setup() {
  Serial.begin(115200);
  
  // configure pins
  pinMode(PIR_PIN, INPUT_PULLDOWN);
  pinMode(MQ2_ANALOG_PIN, INPUT);
  
  // setup buzzer using LEDC (ESP32 doesnt have normal tone function)
  ledcSetup(0, 2000, 8);       // channel 0, 2000Hz default, 8-bit
  ledcAttachPin(BUZZER_PIN, 0); // attach buzzer pin to channel 0
  
  // init I2C bus (shared between BH1750 and LCD)
  Wire.begin(21, 22);  // SDA=21, SCL=22
  
  // init LCD
  lcd.init();
  lcd.backlight();
  lcdShow("IoT Monitor", "Starting...");
  
  Serial.println("\n=== IoT Environment Monitor ===");
  Serial.println("Final Year Project - Smart Home Security");
  Serial.println();
  
  // init sensors
  dht.begin();
  if (lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE, 0x23)) {
    Serial.println("BH1750 light sensor OK");
  } else {
    Serial.println("BH1750 FAILED - check wiring!");
  }
  
  // connect to network
  connectWiFi();
  
  // setup MQTT
  mqtt.setServer(MQTT_BROKER, MQTT_PORT);
  mqtt.setCallback(mqttCallback);
  mqtt.setSocketTimeout(3);
  
  // setup OTA for wireless firmware updates
  ArduinoOTA.setHostname(OTA_HOSTNAME);
  ArduinoOTA.begin();
  
  lcdShow("System Ready", armed ? "ARMED" : "DISARMED");
  Serial.println("System Ready - All sensors initialized\n");
}


// ========== MAIN LOOP ==========

void loop() {
  ArduinoOTA.handle();           // check for OTA updates
  
  if (!mqtt.connected()) {
    connectMQTT();               // reconnect if disconnected
  }
  mqtt.loop();                   // handle mqtt messages
  
  readSensors();                 // read all sensors
  checkAlarms();                 // check alarm conditions
  publishData();                 // send data to mqtt
  handleKeypad();                // handle keypad input
  updateLcd();                   // update lcd display
  
  yield();  // let ESP32 handle background tasks
}
