# Email Notification Service
# sends alert emails when alarm triggers
# we use gmail SMTP with app password (had to enable 2FA first)
# only sends 1 email per minute to avoid spamming our inbox

import time
import os
import smtplib
from email.mime.text import MIMEText
import paho.mqtt.client as mqtt

# get config from environment variables (docker compose sets these)
MQTT_HOST = os.getenv("MQTT_HOST", "mosquitto")
SMTP_HOST = os.getenv("SMTP_HOST", "smtp.gmail.com")
SMTP_PORT = int(os.getenv("SMTP_PORT", "587"))
SMTP_USER = os.getenv("SMTP_USER")
SMTP_PASS = os.getenv("SMTP_PASS")
EMAIL_TO = os.getenv("EMAIL_TO").split(",")  # supports multiple recipients

# rate limiting - only 1 email per 60 seconds
COOLDOWN = 60
last_sent = 0


def send_email(alarm_type):
    """Send an alert email. Respects cooldown period."""
    global last_sent
    
    now = time.time()
    # check if we sent recently
    if now - last_sent < COOLDOWN:
        return  # skip, too soon
    
    last_sent = now
    
    # create email message
    body = f"ALARM TRIGGERED: {alarm_type}\nTime: {time.strftime('%Y-%m-%d %H:%M:%S')}"
    msg = MIMEText(body)
    msg["Subject"] = f"IoT Alert: {alarm_type.upper()}"
    msg["From"] = SMTP_USER
    msg["To"] = ", ".join(EMAIL_TO)
    
    # try to send
    try:
        server = smtplib.SMTP(SMTP_HOST, SMTP_PORT)
        server.starttls()  # encryption
        server.login(SMTP_USER, SMTP_PASS)
        server.send_message(msg)
        server.quit()
        print(f"Email sent: {alarm_type}")
    except Exception as e:
        print(f"Email failed: {e}")


# mqtt callbacks
def on_message(client, userdata, msg):
    alarm = msg.payload.decode()
    if alarm != "none":
        send_email(alarm)

def on_connect(client, userdata, flags, rc):
    print(f"Connected to MQTT (rc={rc})")
    client.subscribe("iot/status/alarm")


# main - connect to mqtt and listen forever
client = mqtt.Client()
client.on_connect = on_connect
client.on_message = on_message

# keep retrying connection
while True:
    try:
        client.connect(MQTT_HOST, 1883)
        client.loop_forever()
    except Exception as e:
        print(f"MQTT error: {e}, retrying in 5s")
        time.sleep(5)
