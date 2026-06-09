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
#define MQ2_DIGITAL_PIN 35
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
