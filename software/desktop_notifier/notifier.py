# Desktop Notification Service
# shows popup notifications on the linux desktop when alarms trigger
# uses notify-send command (comes with most linux distros)
# 
# this runs on the HOST machine (not in docker) because it needs
# access to the desktop notification system
#
# only shows 1 notification every 30 seconds to avoid spam

import paho.mqtt.client as mqtt
import subprocess
import json
import time

BROKER = "localhost"  # running on same machine

# rate limiting
last_notify = 0
COOLDOWN = 30  # seconds between notifications


def notify(title, message):
    """Show a desktop notification popup"""
    global last_notify
    
    now = time.time()
    if now - last_notify < COOLDOWN:
        return  # too soon, skip
    last_notify = now
    
    # -t 5000 = auto close after 5 seconds
    subprocess.Popen(["notify-send", "-t", "5000", title, message])


def on_connect(client, userdata, flags, rc):
    # subscribe to topics we want notifications for
    client.subscribe("iot/status/alarm")
    client.subscribe("iot/alerts/#")
    client.subscribe("iot/sensors/temperature")
    client.subscribe("iot/sensors/gas")
    print("Desktop notifier connected")


def on_message(client, userdata, msg):
    topic = msg.topic.split("/")[-1]
    payload = msg.payload.decode()
    
    # alarm notification
    if topic == "alarm" and payload != "none":
        notify("🚨 IoT ALARM", f"Type: {payload.upper()}")
    
    # anomaly notification
    elif topic == "anomaly":
        try:
            data = json.loads(payload)
            notify("⚠️ Anomaly Detected", 
                   f"{data['sensor']}: {data['value']} (Z={data['z_score']})")
        except:
            notify("⚠️ Anomaly", payload)
    
    # high temperature warning
    elif topic == "temperature":
        val = float(payload)
        if val > 40:
            notify("🌡️ High Temperature", f"{val}°C exceeds threshold!")
    
    # gas level warning
    elif topic == "gas":
        val = int(float(payload))
        if val > 400:
            notify("💨 Gas Alert", f"Level: {val} (threshold: 400)")
    
    # device health alert
    elif topic == "health":
        notify("❌ Device Offline", "ESP32 stopped responding!")


# connect and run
client = mqtt.Client()
client.on_connect = on_connect
client.on_message = on_message
client.connect(BROKER, 1883)
client.loop_forever()
