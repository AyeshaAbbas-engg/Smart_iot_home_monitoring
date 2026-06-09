# REST API Service
# provides HTTP endpoints to get sensor data
# useful for mobile apps or other services that prefer REST over MQTT
# uses Flask (simple python web framework)

from flask import Flask, jsonify
import paho.mqtt.client as mqtt
import threading
import time

app = Flask(__name__)

# store latest sensor values in a dictionary
latest = {}


def on_message(client, userdata, msg):
    """Store each mqtt message in the latest dict"""
    topic = msg.topic.split("/")[-1]  # get last part of topic
    
    try:
        latest[topic] = {"value": float(msg.payload), "timestamp": time.time()}
    except ValueError:
        # not a number (like "none" for alarm status)
        latest[topic] = {"value": msg.payload.decode(), "timestamp": time.time()}


def mqtt_thread():
    """Run MQTT client in background thread"""
    client = mqtt.Client()
    client.on_message = on_message
    
    while True:
        try:
            client.connect("mosquitto", 1883)
            client.subscribe("iot/sensors/#")
            client.subscribe("iot/status/#")
            client.loop_forever()
        except:
            print("MQTT connection failed, retrying...")
            time.sleep(5)


# start mqtt in background
threading.Thread(target=mqtt_thread, daemon=True).start()


# --- API Routes ---

@app.route("/api/sensors")
def sensors():
    """Get all sensor readings"""
    return jsonify(latest)


@app.route("/api/sensors/<name>")
def sensor(name):
    """Get specific sensor reading"""
    if name in latest:
        return jsonify(latest[name])
    return jsonify({"error": "not found"}), 404


@app.route("/api/health")
def health():
    """Check if ESP32 is online"""
    hb = latest.get("heartbeat")
    if hb and time.time() - hb["timestamp"] < 30:
        return jsonify({"status": "online", "uptime": hb["value"]})
    return jsonify({"status": "offline"}), 503


if __name__ == "__main__":
    app.run(host="0.0.0.0", port=5000)
