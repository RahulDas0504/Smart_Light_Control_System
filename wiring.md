# 🔌 Wiring Guide

Complete wiring reference for the Smart Light Control System.

## ESP32 Pin Map

| Component | Component Pin | ESP32 Pin | Notes |
|-----------|--------------|-----------|-------|
| DHT22 | DATA | GPIO 4 | Add 10K pull-up resistor DATA → VCC |
| DHT22 | VCC / GND | 3.3V / GND | |
| PIR Sensor | OUT | GPIO 14 | Most PIR modules output 3.3V logic |
| PIR Sensor | VCC / GND | 5V / GND | PIR needs 5V supply |
| LDR | Analog out | GPIO 34 | Use voltage divider: LDR + 10K to GND |
| Relay Module | IN | GPIO 26 | Active LOW — LOW triggers relay |
| Relay Module | VCC / GND | 5V / GND | Use 5V for relay coil power |
| Push Button | Pin 1 | GPIO 27 | Other pin to GND; uses INPUT_PULLUP |
| OLED SSD1306 | SDA | GPIO 21 | I2C data line |
| OLED SSD1306 | SCL | GPIO 22 | I2C clock line |
| OLED SSD1306 | VCC / GND | 3.3V / GND | |

## Key Notes

- **Relay is active-low**: `LOW` on GPIO 26 = relay energized (light ON). `HIGH` = relay off.
- **LDR voltage divider**: Connect LDR between 3.3V and GPIO 34, with a 10K resistor from GPIO 34 to GND.
- **DHT22 pull-up**: A 10K resistor between DATA and VCC is required for reliable readings.
- **PIR supply**: Use 5V for the PIR module; its output signal is 3.3V compatible with the ESP32.
- **OLED I2C address**: Default is `0x3C`. If the display doesn't initialize, try `0x3D`.
