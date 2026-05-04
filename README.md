# SafeDrive — Driver Drowsiness Detection System

Real-time driver drowsiness detection using Edge AI on ESP32-S3 + Android companion app.

## Project Structure

```
SafeDrive/
├── firmware/          # ESP32-S3 firmware (PlatformIO / Arduino)
├── android-app/       # Android companion app (Kotlin)
└── wifi-reference/    # Legacy WiFi-only Arduino sketch
```

## Hardware

- **MCU:** Freenove ESP32-S3-WROOM (16MB Flash / 8MB PSRAM)
- **Camera:** OV2640 2MP
- **IR LED:** 850nm array (GPIO 48 via MOSFET)
- **Alert LED:** Red 5mm (GPIO 21)
- **Buzzer:** Piezo (GPIO 47)

## Features

- Edge AI face detection (HumanFaceDetectMSR01 + MNP01)
- Eye variance drowsiness classification
- 3-level escalating alerts (buzzer + LED)
- WiFi AP mode — MJPEG stream on port 81
- Android app with live stream + Google ML Kit verification

## Firmware Setup

1. Install [PlatformIO](https://platformio.org/)
2. Open `firmware/` folder
3. Flash: `pio run -e freenove-esp32-s3-wroom-n16r8 -t upload`

## Android App Setup

1. Open `android-app/` in Android Studio
2. Build & run on device (Android 10+)
3. Connect phone to WiFi `ESP32-CAM-AP` (password: `fiwi@768FU$#Nooo`)

## WiFi Credentials

| SSID | Password |
|------|----------|
| `ESP32-CAM-AP` | `fiwi@768FU$#Nooo` |

## Stream Endpoints

| Endpoint | Description |
|----------|-------------|
| `http://192.168.4.1:81/stream` | MJPEG video stream |
| `http://192.168.4.1/led?state=blink` | Start LED blink |
| `http://192.168.4.1/led?state=off` | Stop LED |
