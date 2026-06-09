# Health Monitor Service
# checks if the ESP32 is still alive by watching heartbeat messages
# if no heartbeat received for 30 seconds, device is considered offline
# publishes alert so other services can react

import time
import json
import paho.mqtt.client as mqtt

BROKER = "mosquitto"
TIMEOUT = 30  # seconds before we consider device offline

last_heartbeat = 0
device_online = False


def on_connect(client, userdata, flags, rc):
    client.subscribe("iot/status/heartbeat")
    print("Health monitor connected")


def on_message(client, userdata, msg):
    global last_heartbeat, device_online
    
    last_heartbeat = time.time()
    
    # device just came online (was offline before)
    if not device_online:
        device_online = True
        client.publish("iot/status/device", "online")
        print("Device ONLINE")


def check_health(client):
    """Check if device has gone offline"""
    global device_online
    
    # if we had a heartbeat before but its been too long
    if last_heartbeat and time.time() - last_heartbeat > TIMEOUT and device_online:
        device_online = False
        client.publish("iot/status/device", "offline")
        
        # send alert with timestamp
        alert = json.dumps({
            "alert": "ESP32 offline",
            "last_seen": int(last_heartbeat)
        })
        client.publish("iot/alerts/health", alert)
        print("Device OFFLINE - alert sent")


# connect to mqtt
client = mqtt.Client()
client.on_connect = on_connect
client.on_message = on_message

while True:
    try:
        client.connect(BROKER, 1883)
        break
    except:
        print("Cant connect to MQTT, retrying...")
        time.sleep(5)

# main loop - check health every second
while True:
    client.loop(timeout=1.0)
    check_health(client)
