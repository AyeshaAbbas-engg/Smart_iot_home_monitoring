# Geo-Fencing Service
# this checks if the user's phone is on the home wifi network
# if phone leaves the network -> auto arm the system
# if phone comes back -> auto disarm
# 
# how it works: we just ping the phone IP every 30 seconds
# if ping fails, phone is not home
# found this idea from a home automation blog

import time
import subprocess
import os
import paho.mqtt.client as mqtt

MQTT_HOST = os.getenv("MQTT_HOST", "mosquitto")
PHONE_IP = os.getenv("PHONE_IP", "192.168.100.1")  # user's phone IP on local network
CHECK_INTERVAL = int(os.getenv("CHECK_INTERVAL", "30"))  # seconds between checks

# track previous state to detect changes
phone_home = None  # None = unknown (first run)

client = mqtt.Client()


def is_phone_on_network():
    """Ping the phone to check if its on the network"""
    try:
        # -c 1 = send 1 packet, -W 2 = wait max 2 seconds
        result = subprocess.run(
            ["ping", "-c", "1", "-W", "2", PHONE_IP],
            capture_output=True,
            timeout=5
        )
        return result.returncode == 0  # 0 means ping successful
    except:
        return False


def on_connect(c, userdata, flags, rc):
    print(f"Geo-fence connected, monitoring {PHONE_IP} every {CHECK_INTERVAL}s")


client.on_connect = on_connect

# connect to mqtt (keep retrying)
while True:
    try:
        client.connect(MQTT_HOST, 1883)
        client.loop_start()  # run mqtt in background thread
        break
    except:
        print("Cant connect to MQTT, retrying...")
        time.sleep(5)

# main loop - check phone presence periodically
while True:
    present = is_phone_on_network()
    
    # only act on state CHANGES (not every check)
    if phone_home is not None and present != phone_home:
        if present:
            # phone came back home
            client.publish("iot/command/arm", "0")
            client.publish("iot/status/geofence", "home")
            print("Phone HOME - system DISARMED")
        else:
            # phone left the network
            client.publish("iot/command/arm", "1")
            client.publish("iot/status/geofence", "away")
            print("Phone AWAY - system ARMED")
    
    phone_home = present
    time.sleep(CHECK_INTERVAL)
