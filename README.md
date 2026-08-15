# 💡 Smart Light Control System

> IoT-Based Automated Lighting with MQTT Remote Control — ESP32 Platform

[![Platform](https://img.shields.io/badge/platform-ESP32-blue)](https://www.espressif.com/en/products/socs/esp32)
[![Protocol](https://img.shields.io/badge/protocol-MQTT-green)](https://mqtt.org/)
[![License](https://img.shields.io/badge/license-MIT-yellow)](LICENSE)

---

## 📋 Overview

A smart home lighting system built on the **ESP32 microcontroller** that combines automated sensor-driven logic with full remote control over MQTT. Control your lights from anywhere via a self-contained web dashboard — no backend server required.

### Core Features
- **Automatic control** using PIR (motion) and LDR (ambient light) sensors
- **Manual override** with a physical push button
- **Remote control** via MQTT from any networked device
- **Real-time monitoring** — temperature, humidity, light level, motion
- **OLED display** showing live system status
- **EEPROM state persistence** — light state survives power cycles
- **Web dashboard** — browser-based, zero backend, WebSocket MQTT

---

## 🗂️ Repository Structure

```
smart-light-control/
├── firmware/
│   └── smart_light_esp32.ino   # Main ESP32 Arduino firmware
├── dashboard/
│   └── smart_light_dashboard.html  # Self-contained web UI
├── hardware/
│   └── wiring.md               # Wiring guide & component list
├── docs/
│   └── architecture.md         # System architecture details
└── README.md
```

---

## 🔧 Hardware Components

| Component | Model / Type | Purpose | GPIO Pin |
|-----------|-------------|---------|----------|
| Microcontroller | ESP32 (30-pin) | Main processor, WiFi & MQTT | — |
| Temperature / Humidity | DHT22 | Environmental monitoring | GPIO 4 |
| Motion Sensor | PIR (HC-SR501) | Detects human presence | GPIO 14 |
| Ambient Light | LDR (Photoresistor) | Measures room brightness | GPIO 34 (ADC) |
| Relay Module | Single Channel 5V | Switches the light circuit | GPIO 26 |
| Push Button | Momentary tactile | Manual light toggle | GPIO 27 |
| Display | 0.96" OLED SSD1306 | Local status readout | GPIO 21/22 (I2C) |

---

## 📡 MQTT Topics

| Topic | Direction | Payload | Description |
|-------|-----------|---------|-------------|
| `home/light/control` | Subscribe (IN) | `ON` / `OFF` | Remote command to toggle relay |
| `home/light/status` | Publish (OUT) | `ON` / `OFF` | Current relay state (retained) |
| `home/sensors/temp` | Publish (OUT) | Float (e.g. `28.50`) | Temperature in °C |
| `home/sensors/humidity` | Publish (OUT) | Float (e.g. `65.20`) | Relative humidity % |
| `home/sensors/ldr` | Publish (OUT) | Integer 0–4095 | Raw ADC value from LDR |
| `home/sensors/pir` | Publish (OUT) | `DETECTED` / `CLEAR` | Motion sensor state |

Default broker: **`broker.hivemq.com`** (public, no credentials required)

---

## 🚀 Getting Started

### 1. Required Arduino Libraries

Install via **Arduino IDE → Library Manager**:

| Library | Author | Purpose |
|---------|--------|---------|
| PubSubClient | Nick O'Leary | MQTT client for ESP32 |
| DHT sensor library | Adafruit | DHT22 temperature & humidity |
| Adafruit SSD1306 | Adafruit | OLED display driver |
| Adafruit GFX Library | Adafruit | Graphics primitives for OLED |
| WiFi *(built-in)* | Espressif | WiFi connectivity |
| EEPROM *(built-in)* | Espressif | Flash-backed state persistence |

### 2. Configure the Firmware

Open `firmware/smart_light_esp32.ino` and update these constants:

```cpp
const char* ssid        = "YOUR_WIFI_SSID";
const char* password    = "YOUR_WIFI_PASSWORD";
const char* mqtt_server = "broker.hivemq.com"; // or your own broker
const int   mqtt_port   = 1883;
const char* mqtt_user   = "";  // leave empty for public broker
const char* mqtt_pass   = "";
```

### 3. Upload

1. Install **Arduino IDE 2.x** and add the ESP32 board package via Board Manager
2. Select board: **ESP32 Dev Module**
3. Set baud rate: **115200**
4. Connect ESP32 via USB, select the correct COM port, and click **Upload**
5. Open **Serial Monitor** at 115200 baud to verify WiFi and MQTT connection logs

### 4. Use the Dashboard

1. Open `dashboard/smart_light_dashboard.html` in any modern browser (Chrome, Firefox, Edge)
2. The broker field defaults to `wss://broker.hivemq.com:8884/mqtt` — leave unchanged for the public broker
3. Click **Connect**
4. Once connected, sensor values populate automatically
5. Click the large circular button to toggle the relay **ON / OFF**

---

## 🏗️ System Architecture

```
┌─────────────────────────────┐
│        Web Dashboard        │  (Browser — WebSocket MQTT)
│  dashboard.html             │
└────────────┬────────────────┘
             │ WSS :8884
┌────────────▼────────────────┐
│        MQTT Broker          │  (broker.hivemq.com)
│  broker.hivemq.com :1883    │
└────────────┬────────────────┘
             │ TCP :1883
┌────────────▼────────────────┐
│         ESP32 Firmware      │
│  • DHT22 sensor reading     │
│  • PIR / LDR reading        │
│  • Relay control            │
│  • OLED display             │
│  • EEPROM state persistence │
└─────────────────────────────┘
```

---

## 💾 EEPROM Memory Map

| Address | What Is Stored | Values |
|---------|---------------|--------|
| 0 | Magic byte (validates data) | `0xAB` = valid; anything else = first boot |
| 1 | Light state | `0x01` = ON, `0x00` = OFF |
| 2 | Last button state | `0x01` = Released (HIGH), `0x00` = Pressed (LOW) |

> **Tip:** To wipe all saved state and force a fresh start, change `EEPROM_MAGIC_VAL` in the firmware and re-upload.

---

## ⚠️ Known Limitations

- Uses a **public MQTT broker** — messages are unencrypted and visible to anyone using the same topics. For production, use a private broker with TLS.
- The LDR provides a **raw ADC value** (0–4095) rather than a calibrated lux reading.
- **Auto-mode** (PIR + LDR threshold logic) is not yet implemented — relay responds only to button presses and MQTT commands.

---

## 🔮 Planned Enhancements

- [ ] Auto-mode: turn light ON when PIR detects motion AND LDR is below dark threshold
- [ ] TLS/SSL for secure MQTT communication
- [ ] OTA (Over-The-Air) firmware updates
- [ ] Home Assistant / Node-RED integration
- [ ] Multi-zone relay support

---

## 📄 License

MIT License — see [LICENSE](LICENSE) for details.
