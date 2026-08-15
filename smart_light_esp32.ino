/*
  =========================================
  Smart Light Control System
  Hardware: ESP32, DHT22, PIR, LDR, OLED,
            Single Channel Relay, Push Button
  Protocol: MQTT for remote control
  =========================================

  WIRING:
  - DHT22  : GPIO 4
  - PIR    : GPIO 14
  - LDR    : GPIO 34 (ADC)
  - Relay  : GPIO 26 (LOW = ON for most relay modules)
  - Push Btn: GPIO 27 (INPUT_PULLUP)
  - OLED SDA: GPIO 21
  - OLED SCL: GPIO 22

  MQTT TOPICS:
  - Subscribe : home/light/control   (payload: "ON" / "OFF")
  - Publish   : home/light/status    (payload: "ON" / "OFF")
  - Publish   : home/sensors/temp    (payload: float)
  - Publish   : home/sensors/humidity (payload: float)
  - Publish   : home/sensors/ldr     (payload: int 0-4095)
  - Publish   : home/sensors/pir     (payload: "DETECTED" / "CLEAR")

  EEPROM MEMORY MAP:
  - Address 0 : Magic byte (0xAB) — confirms EEPROM has been written before
  - Address 1 : Light state (0x00 = OFF, 0x01 = ON)
  - Address 2 : Last btn state (0x00 = PRESSED/LOW, 0x01 = RELEASED/HIGH)
*/

#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <EEPROM.h>

// ─── EEPROM Config ────────────────────────────────────────────────
#define EEPROM_SIZE       4     // bytes to allocate
#define EEPROM_MAGIC_ADDR 0     // validity sentinel address
#define EEPROM_LIGHT_ADDR 1     // saved light state address
#define EEPROM_BTN_ADDR   2     // saved button state address
#define EEPROM_MAGIC_VAL  0xAB  // change this value to force a fresh start

// ─── WiFi Credentials ─────────────────────────────────────────────
const char* ssid     = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";

// ─── MQTT Broker ──────────────────────────────────────────────────
const char* mqtt_server = "broker.hivemq.com"; // Free public broker
const int   mqtt_port   = 1883;
const char* mqtt_user   = "";  // Leave empty for public broker
const char* mqtt_pass   = "";

// ─── MQTT Topics ──────────────────────────────────────────────────
#define TOPIC_CONTROL  "home/light/control"
#define TOPIC_STATUS   "home/light/status"
#define TOPIC_TEMP     "home/sensors/temp"
#define TOPIC_HUMIDITY "home/sensors/humidity"
#define TOPIC_LDR      "home/sensors/ldr"
#define TOPIC_PIR      "home/sensors/pir"

// ─── Pin Definitions ──────────────────────────────────────────────
#define DHT_PIN    4
#define PIR_PIN    14
#define LDR_PIN    34
#define RELAY_PIN  26
#define BUTTON_PIN 27

// ─── OLED ─────────────────────────────────────────────────────────
#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64
#define OLED_RESET    -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ─── DHT ──────────────────────────────────────────────────────────
#define DHT_TYPE DHT22
DHT dht(DHT_PIN, DHT_TYPE);

// ─── Objects ──────────────────────────────────────────────────────
WiFiClient   espClient;
PubSubClient client(espClient);

// ─── State Variables ──────────────────────────────────────────────
bool lightState   = false;  // false = OFF
bool lastBtnState = HIGH;   // HIGH = released (INPUT_PULLUP)
bool pirDetected  = false;

unsigned long lastSensorPublish = 0;
unsigned long lastOledUpdate    = 0;
unsigned long lastReconnect     = 0;

const unsigned long SENSOR_INTERVAL = 5000;
const unsigned long OLED_INTERVAL   = 2000;

float temperature = 0;
float humidity    = 0;
int   ldrValue    = 0;

// ═════════════════════════════════════════════════════════════════
// EEPROM HELPERS
// ═════════════════════════════════════════════════════════════════

// Saves light state and button state to EEPROM.
// EEPROM.update() only writes if the byte has actually changed,
// protecting flash from unnecessary wear (rated ~100,000 cycles).
// EEPROM.commit() is mandatory on ESP32 to flush to flash.
void saveStateToEEPROM() {
  EEPROM.update(EEPROM_MAGIC_ADDR, EEPROM_MAGIC_VAL);
  EEPROM.update(EEPROM_LIGHT_ADDR, lightState   ? 0x01 : 0x00);
  EEPROM.update(EEPROM_BTN_ADDR,   lastBtnState ? 0x01 : 0x00);
  EEPROM.commit();
  Serial.printf("[EEPROM] Saved Light=%-3s Btn=%s\n",
    lightState   ? "ON"  : "OFF",
    lastBtnState ? "REL" : "PRE");
}

// Reads saved state from EEPROM on boot.
// Returns true if valid data was found (magic byte matches).
// Returns false on first boot or after a magic byte change —
// leaves lightState / lastBtnState at their safe defaults.
bool loadStateFromEEPROM() {
  if (EEPROM.read(EEPROM_MAGIC_ADDR) != EEPROM_MAGIC_VAL) {
    Serial.println("[EEPROM] No valid save found — using defaults");
    return false;
  }
  lightState   = (EEPROM.read(EEPROM_LIGHT_ADDR) == 0x01);
  lastBtnState = (EEPROM.read(EEPROM_BTN_ADDR)   == 0x01) ? HIGH : LOW;
  Serial.printf("[EEPROM] Loaded Light=%-3s Btn=%s\n",
    lightState   ? "ON"  : "OFF",
    lastBtnState ? "REL" : "PRE");
  return true;
}

// ═════════════════════════════════════════════════════════════════
// RELAY CONTROL
// ═════════════════════════════════════════════════════════════════

// Single function that handles ALL relay changes.
// Always saves to EEPROM so a power cut never loses state.
void setRelay(bool state) {
  lightState = state;
  digitalWrite(RELAY_PIN, state ? LOW : HIGH); // Active-low relay module
  saveStateToEEPROM();                          // Persist immediately
  if (client.connected()) {
    client.publish(TOPIC_STATUS, state ? "ON" : "OFF", true); // retained
  }
  Serial.printf("[RELAY] Light → %s\n", state ? "ON" : "OFF");
}

// ═════════════════════════════════════════════════════════════════
// MQTT
// ═════════════════════════════════════════════════════════════════

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String message = "";
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  message.trim();
  Serial.printf("[MQTT] <- %s : %s\n", topic, message.c_str());

  if (String(topic) == TOPIC_CONTROL) {
    if (message == "ON")  setRelay(true);
    if (message == "OFF") setRelay(false);
  }
}

void connectWiFi() {
  Serial.print("[WiFi] Connecting");
  WiFi.begin(ssid, password);
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(0, 24);
  display.println("Connecting WiFi...");
  display.display();

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\n[WiFi] Connected! IP: %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("\n[WiFi] Failed — restarting");
    ESP.restart();
  }
}

bool connectMQTT() {
  String clientId = "ESP32-SmartLight-" + String(random(0xffff), HEX);
  Serial.printf("[MQTT] Connecting as %s\n", clientId.c_str());

  bool ok = strlen(mqtt_user) > 0
    ? client.connect(clientId.c_str(), mqtt_user, mqtt_pass)
    : client.connect(clientId.c_str());

  if (ok) {
    Serial.println("[MQTT] Connected!");
    client.subscribe(TOPIC_CONTROL);
    // Publish restored state so dashboard syncs immediately
    client.publish(TOPIC_STATUS, lightState ? "ON" : "OFF", true);
  } else {
    Serial.printf("[MQTT] Failed rc=%d\n", client.state());
  }
  return ok;
}

// ═════════════════════════════════════════════════════════════════
// OLED
// ═════════════════════════════════════════════════════════════════

void updateOLED() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(0, 0);
  display.println("Smart Light System");
  display.drawLine(0, 9, 127, 9, WHITE);

  display.setTextSize(2);
  display.setCursor(0, 13);
  display.print("LIGHT:");
  display.println(lightState ? "ON" : "OFF");

  display.setTextSize(1);
  display.setCursor(0, 33);
  display.printf("T:%.1fC H:%.0f%%", temperature, humidity);
  display.setCursor(0, 43);
  display.printf("LDR:%d PIR:%s", ldrValue, pirDetected ? "ON" : "OFF");
  display.setCursor(0, 55);
  display.printf("W:%s M:%s E:OK",
    WiFi.status() == WL_CONNECTED ? "OK" : "NO",
    client.connected()            ? "OK" : "NO");
  display.display();
}

// ═════════════════════════════════════════════════════════════════
// SENSOR PUBLISH
// ═════════════════════════════════════════════════════════════════

void publishSensors() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (!isnan(t)) temperature = t;
  if (!isnan(h)) humidity    = h;

  ldrValue    = analogRead(LDR_PIN);
  pirDetected = digitalRead(PIR_PIN);

  char buf[16];
  snprintf(buf, sizeof(buf), "%.2f", temperature);
  client.publish(TOPIC_TEMP, buf);
  snprintf(buf, sizeof(buf), "%.2f", humidity);
  client.publish(TOPIC_HUMIDITY, buf);
  snprintf(buf, sizeof(buf), "%d", ldrValue);
  client.publish(TOPIC_LDR, buf);
  client.publish(TOPIC_PIR, pirDetected ? "DETECTED" : "CLEAR");

  Serial.printf("[SENSOR] T=%.1f H=%.1f LDR=%d PIR=%s\n",
    temperature, humidity, ldrValue, pirDetected ? "DET" : "CLR");
}

// ═════════════════════════════════════════════════════════════════
// SETUP
// ═════════════════════════════════════════════════════════════════

void setup() {
  Serial.begin(115200);
  delay(100);

  // GPIO
  pinMode(RELAY_PIN,  OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(PIR_PIN,    INPUT);
  digitalWrite(RELAY_PIN, HIGH); // Safe default: relay OFF

  // OLED
  Wire.begin(21, 22);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("[OLED] Init failed!");
  }
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(8, 16);
  display.println("Smart Light v1.0");
  display.setCursor(8, 30);
  display.println("Loading EEPROM...");
  display.display();
  delay(800);

  // EEPROM — restore last saved state
  EEPROM.begin(EEPROM_SIZE);
  bool restored = loadStateFromEEPROM();

  // Apply restored relay state directly (MQTT not ready yet)
  digitalWrite(RELAY_PIN, lightState ? LOW : HIGH);

  // Show restore result on OLED
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 8);
  display.println(restored ? "EEPROM: Loaded OK" : "EEPROM: First boot");
  display.setCursor(0, 24);
  display.printf("Light restored: %s", lightState ? "ON" : "OFF");
  display.setCursor(0, 38);
  display.printf("Button was: %s", lastBtnState == HIGH ? "RELEASED" : "PRESSED");
  display.display();
  delay(2000);

  // DHT
  dht.begin();

  // WiFi & MQTT
  connectWiFi();
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(mqttCallback);
  connectMQTT();

  Serial.println("[BOOT] Ready!");
}

// ═════════════════════════════════════════════════════════════════
// MAIN LOOP
// ═════════════════════════════════════════════════════════════════

void loop() {
  unsigned long now = millis();

  // WiFi watchdog
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[WiFi] Lost — reconnecting");
    connectWiFi();
  }

  // MQTT keepalive / reconnect (non-blocking, every 5 s)
  if (!client.connected() && now - lastReconnect > 5000) {
    lastReconnect = now;
    connectMQTT();
  }
  client.loop();

  // ── Push Button ─────────────────────────────────────────────────
  // Detects falling edge (HIGH -> LOW) = button pressed.
  // setRelay() handles relay + EEPROM save for lightState.
  // Any button state change (press OR release) also saves
  // lastBtnState separately so it's always current in EEPROM.
  bool currentBtnState = digitalRead(BUTTON_PIN);
  if (currentBtnState == LOW && lastBtnState == HIGH) {
    delay(50); // debounce
    if (digitalRead(BUTTON_PIN) == LOW) {
      Serial.println("[BTN] Pressed — toggling light");
      setRelay(!lightState); // saves lightState to EEPROM inside
    }
  }
  // Track and save any button state change (press or release)
  if (currentBtnState != lastBtnState) {
    lastBtnState = currentBtnState;
    EEPROM.update(EEPROM_BTN_ADDR, lastBtnState ? 0x01 : 0x00);
    EEPROM.commit();
    Serial.printf("[EEPROM] Btn state saved: %s\n",
      lastBtnState == HIGH ? "RELEASED" : "PRESSED");
  }

  // Sensor publish every 5 s
  if (now - lastSensorPublish >= SENSOR_INTERVAL) {
    lastSensorPublish = now;
    if (client.connected()) publishSensors();
  }

  // OLED refresh every 2 s
  if (now - lastOledUpdate >= OLED_INTERVAL) {
    lastOledUpdate = now;
    pirDetected = digitalRead(PIR_PIN);
    ldrValue    = analogRead(LDR_PIN);
    updateOLED();
  }
}
