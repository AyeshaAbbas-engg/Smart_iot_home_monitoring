#!/bin/bash
# Smart IoT Home Monitoring - Full Project Startup Script
# Run this whenever you move to a new network or restart your machine

PROJECT_DIR="$HOME/Desktop/Smart_iot"
HARDWARE_DIR="$PROJECT_DIR/hardware/iot_hardware"
SOFTWARE_DIR="$PROJECT_DIR/software"

echo "=========================================="
echo "  Smart IoT Home Monitoring - Startup"
echo "=========================================="

# Step 1: Get current IP
MY_IP=$(hostname -I | awk '{print $1}')
echo "[1/6] Your PC IP: $MY_IP"

# Step 2: Ask for network details
read -p "[2/6] WiFi SSID (current network name): " WIFI_SSID
read -p "      WiFi Password: " WIFI_PASS
read -p "      Phone IP (for geo-fence, or press Enter to skip): " PHONE_IP

# Step 3: Update config.h
echo "[3/6] Updating ESP32 config..."
CONFIG="$HARDWARE_DIR/include/config.h"
sed -i "s|#define WIFI_SSID .*|#define WIFI_SSID \"$WIFI_SSID\"|" "$CONFIG"
sed -i "s|#define WIFI_PASS .*|#define WIFI_PASS \"$WIFI_PASS\"|" "$CONFIG"
sed -i "s|#define MQTT_BROKER .*|#define MQTT_BROKER \"$MY_IP\"|" "$CONFIG"
echo "      Config updated: SSID=$WIFI_SSID, BROKER=$MY_IP"

# Step 4: Update .env
echo "[4/6] Updating .env..."
if [ -n "$PHONE_IP" ]; then
    sed -i "s|PHONE_IP=.*|PHONE_IP=$PHONE_IP|" "$SOFTWARE_DIR/.env"
    echo "      Phone IP set to $PHONE_IP"
fi

# Step 5: Start Docker services
echo "[5/6] Starting Docker services..."
cd "$SOFTWARE_DIR"
docker compose up -d --build 2>&1 | grep -E "(Started|Built|Error)"
echo "      Docker services running"

# Step 6: Build and flash ESP32
echo "[6/6] Building ESP32 firmware..."
cd "$HARDWARE_DIR"
~/.platformio/penv/bin/pio run --target upload 2>&1 | tail -5

echo ""
echo "=========================================="
echo "  All services running!"
echo "=========================================="
echo ""
echo "  Web Dashboard: open $SOFTWARE_DIR/web_dashboard/index.html"
echo "  Grafana:       http://localhost:3000 (admin/admin)"
echo "  Node-RED:      http://localhost:1880"
echo "  REST API:      http://localhost:5000/api/sensors"
echo "  MQTT Test:     mosquitto_sub -h localhost -t 'iot/#' -v"
echo ""
echo "  Desktop Notifier (run separately):"
echo "  python3 $SOFTWARE_DIR/desktop_notifier/notifier.py &"
echo ""
echo "=========================================="
