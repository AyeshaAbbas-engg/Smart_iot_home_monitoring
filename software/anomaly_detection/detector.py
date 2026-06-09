# Anomaly Detection Service
# uses Z-score method to detect unusual sensor readings
# we learned about this in statistics class
# 
# how it works:
# - keep a sliding window of last 100 readings
# - calculate mean and standard deviation
# - if new reading is more than 3 std devs from mean, its anomalous
# - publish alert to mqtt when anomaly detected

import json
import time
from collections import deque
import numpy as np
import paho.mqtt.client as mqtt

BROKER = "mosquitto"

# which sensors to monitor
SENSORS = ["temperature", "humidity", "gas", "gas_raw"]

# sliding window size (keep last 100 readings)
WINDOW = 100

# z-score threshold - 3 means 99.7% of normal data falls within this range
# anything outside is considered anomalous
Z_THRESHOLD = 3.0

# create a deque (fixed-size queue) for each sensor
windows = {s: deque(maxlen=WINDOW) for s in SENSORS}


def on_connect(client, userdata, flags, rc):
    client.subscribe("iot/sensors/#")
    print("Anomaly detector connected")


def on_message(client, userdata, msg):
    # get sensor name from topic (e.g. "iot/sensors/temperature" -> "temperature")
    sensor = msg.topic.split("/")[-1]
    
    if sensor not in SENSORS:
        return  # not a sensor we monitor
    
    try:
        value = float(msg.payload)
    except ValueError:
        return  # not a number, skip
    
    # add to sliding window
    windows[sensor].append(value)
    
    # need at least 20 readings before we can detect anomalies
    if len(windows[sensor]) < 20:
        return
    
    # calculate statistics
    mean = np.mean(windows[sensor])
    std = np.std(windows[sensor])
    
    if std == 0:
        return  # all values are same, cant calculate z-score
    
    # calculate z-score (how many std devs from mean)
    z = abs((value - mean) / std)
    
    # check if anomalous
    if z > Z_THRESHOLD:
        alert = json.dumps({
            "sensor": sensor,
            "value": value,
            "z_score": round(z, 2),
            "message": f"Anomalous {sensor} reading detected"
        })
        client.publish("iot/alerts/anomaly", alert)
        print(f"ANOMALY: {alert}")


# connect and run
client = mqtt.Client()
client.on_connect = on_connect
client.on_message = on_message

while True:
    try:
        client.connect(BROKER, 1883)
        client.loop_forever()
    except Exception as e:
        print(f"Connection failed: {e}, retrying...")
        time.sleep(5)
