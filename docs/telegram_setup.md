# Telegram Bot Setup Guide

## Step 1: Create the Bot

1. Open Telegram and search for **@BotFather**
2. Send `/newbot`
3. Choose a name: `IoT Environment Monitor`
4. Choose a username: `iot_env_monitor_bot` (must end in `bot`)
5. **Copy the token** (format: `123456789:ABCdefGHI-jklMNOpqrSTUvwxYZ`)

## Step 2: Get Your Chat ID

1. Send any message to your new bot
2. Open in browser:
   ```
   https://api.telegram.org/bot<YOUR_TOKEN>/getUpdates
   ```
3. Find `"chat":{"id":XXXXXXX}` — that number is your **Chat ID**

## Step 3: Configure Node-RED

1. Open Node-RED: http://192.168.100.199:1880
2. Double-click the **"Telegram API"** node
3. Set the URL to:
   ```
   https://api.telegram.org/bot<YOUR_TOKEN>/sendMessage
   ```
4. Double-click the **"Format Telegram"** function node
5. Replace `YOUR_CHAT_ID` with your actual Chat ID
6. Click **Deploy**

## Step 4: Test

Run this in terminal to trigger a test alert:
```bash
mosquitto_pub -h 192.168.100.199 -t "iot/sensors/gas" -m "500"
```

You should receive a Telegram message within seconds.

## Alternative: Direct HTTP in Node-RED

If you prefer, replace the Telegram function node code with:
```javascript
var token = 'YOUR_BOT_TOKEN';
var chatId = 'YOUR_CHAT_ID';
msg.url = `https://api.telegram.org/bot${token}/sendMessage`;
msg.payload = { chat_id: chatId, text: msg.payload, parse_mode: 'HTML' };
return msg;
```

## Troubleshooting

- **No message received?** Make sure you messaged the bot first (it can't initiate)
- **401 error?** Token is wrong — regenerate via BotFather `/token`
- **Chat ID not found?** Send another message, then refresh getUpdates
