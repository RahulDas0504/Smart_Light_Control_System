# 🏗️ System Architecture

## Overview

The system is divided into three tiers: the **hardware layer** on the ESP32, the **MQTT communication layer**, and the **web dashboard layer**.

---

## 1. Hardware Layer (ESP32 Firmware)

The ESP32 firmware is written in **Arduino C++** and handles:
- All sensor interfacing (DHT22, PIR, LDR)
- Relay control (active-low, single channel)
- OLED display updates (128×64, SSD1306)
- MQTT publish/subscribe communication
- EEPROM-based state persistence

The main loop runs **non-blocking** using `millis()`-based timers — no blocking `delay()` calls in steady state.

### Boot Sequence

1. Configure all GPIO pins; set relay to safe OFF (`HIGH`)
2. Initialize OLED over I2C, show splash screen
3. `EEPROM.begin(4)` → call `loadStateFromEEPROM()`
4. Immediately apply restored relay state to hardware pin
5. Show EEPROM result on OLED: `Loaded OK` or `First boot`
6. Start DHT22 sensor library
7. Connect to WiFi (retry up to 30 times)
8. Connect to MQTT broker, subscribe to `home/light/control`
9. Publish restored light state as retained message

### Main Loop Tasks (millis-based, non-blocking)

| Task | Interval | Description |
|------|----------|-------------|
| WiFi watchdog | Continuous | Detects drops and reconnects |
| MQTT keepalive | Every 5 s | Calls `client.loop()`, reconnects if needed |
| Push button | Every cycle | 50 ms debounce, toggles relay on press |
| Sensor publish | Every 5 s | Reads DHT22, PIR, LDR; publishes all |
| OLED update | Every 2 s | Refreshes display with current values |

---

## 2. Communication Layer (MQTT)

**MQTT** (Message Queuing Telemetry Transport) is a lightweight publish/subscribe protocol ideal for IoT devices.

- Broker: `broker.hivemq.com` (public, free)
- Port: `1883` (TCP) for ESP32 firmware
- Port: `8884` (WebSocket Secure) for the browser dashboard

### Retained Messages

The `home/light/status` topic is published with the **retained flag**. This means any newly connecting client (dashboard or other) immediately receives the current light state without waiting for the next publish cycle.

---

## 3. Web Dashboard Layer

A **single-file HTML** page that runs entirely in the browser. No backend server required.

- Connects to the MQTT broker via **WebSocket (WSS)**
- Uses the [MQTT.js](https://github.com/mqttjs/MQTT.js) library (loaded from CDN)
- Subscribes to all sensor and status topics
- Publishes `ON`/`OFF` to `home/light/control` on button click

### Dashboard Features

| Feature | Description |
|---------|-------------|
| Connection panel | Configurable broker URL, username, password |
| Relay toggle button | Large circular button with animated ON/OFF state |
| Sensor cards | Temperature, Humidity, LDR, PIR with progress bars |
| Event log | Live timestamped log of all incoming MQTT messages |
| Status indicator | Animated dot showing connection state |

---

## 4. EEPROM Design

The ESP32 uses flash-backed EEPROM emulation to persist state across power cycles.

### Memory Map

| Address | Content | Values |
|---------|---------|--------|
| 0 | Magic byte sentinel | `0xAB` = valid data written |
| 1 | Light state | `0x01` = ON, `0x00` = OFF |
| 2 | Last button state | `0x01` = Released, `0x00` = Pressed |

### Design Decisions

- **`EEPROM.update()` over `EEPROM.write()`** — only writes bytes that changed, protecting flash rated at ~100,000 write cycles.
- **`EEPROM.commit()` after every update** — mandatory on ESP32 as writes are buffered in RAM until committed.
- **`setRelay()` always calls `saveStateToEEPROM()`** — every relay change (button or MQTT) is immediately persisted.
- **Relay restored before WiFi connects** — light resumes saved state within milliseconds of power-up.
- **Magic byte sentinel** — change `EEPROM_MAGIC_VAL` and re-upload to force a fresh start.

---

## 5. OLED Display Layout (128×64)

| Rows (pixels) | Content |
|--------------|---------|
| 0–9 | Title: "Smart Light System" + divider line |
| 13–29 | `LIGHT: ON` or `LIGHT: OFF` (2× text size) |
| 33–41 | Temperature (°C) and Humidity (%) |
| 43–51 | LDR raw value and PIR state (ON/OFF) |
| 55–63 | WiFi (OK/NO), MQTT (OK/NO), EEPROM (E:OK) |
