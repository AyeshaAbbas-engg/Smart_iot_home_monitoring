# Voice Alert Service
# uses espeak TTS to speak out alarms through the computer speakers
# when alarm triggers, it says what type of alarm it is
# has 30 second cooldown so it doesnt keep repeating

import time
import subprocess
import os
import paho.mqtt.client as mqtt

MQTT_HOST = os.getenv("MQTT_HOST", "mosquitto")

# cooldown so it doesnt repeat every 2 seconds
COOLDOWN = 30
last_spoken = 0

# predefined messages for each alarm type
# we tried to make them clear and urgent sounding
MESSAGES = {
    "gas": "Warning! Gas leak detected. Evacuate immediately.",
    "intrusion": "Alert! Intrusion detected. Dark room motion sensed.",
    "motion": "Alert! Motion detected in secured area.",
    "temperature": "Warning! Temperature has exceeded safe threshold.",
    "humidity": "Warning! Humidity has exceeded safe threshold.",
}


def speak(text):
    """Use espeak to say the text out loud"""
    global last_spoken
    
    now = time.time()
    if now - last_spoken < COOLDOWN:
        return  # still in cooldown
    last_spoken = now
    
    try:
        # -s 140 = speed, -v en = english voice
        subprocess.run(["espeak", "-s", "140", "-v", "en", text], timeout=10)
        print(f"Spoken: {text}")
    except Exception as e:
        print(f"TTS error: {e}")


def on_connect(client, userdata, flags, rc):
    client.subscribe("iot/status/alarm")
    print("Voice alert connected to MQTT")

def on_message(client, userdata, msg):
    alarm = msg.payload.decode()
    # only speak if its a real alarm and we have a message for it
    if alarm != "none" and alarm in MESSAGES:
        speak(MESSAGES[alarm])


# connect and run
client = mqtt.Client()
client.on_connect = on_connect
client.on_message = on_message

while True:
    try:
        client.connect(MQTT_HOST, 1883)
        client.loop_forever()
    except Exception as e:
        print(f"MQTT error: {e}, retrying in 5s")
        time.sleep(5)
