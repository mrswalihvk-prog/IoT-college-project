#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <SinricPro.h>
#include <SinricProSwitch.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ====================== PIN DEFINITIONS ===========================
#define PIN_OLED_SDA      21
#define PIN_OLED_SCL      22

#define PIN_TRIG          4
#define PIN_ECHO          16
#define PIN_PIR           27

#define PIN_BED_SENSOR    33   // Floor-level sensor under bed
#define PIN_BED_LIGHT     18   // Foot-level soft night light LED

#define PIN_SW_LIGHT      32   // Physical Manual Switch for Room Light
#define PIN_SW_FAN        25   // Physical Manual Switch for Ceiling Fan

#define PIN_RELAY_LIGHT   23   // Room Light
#define PIN_RELAY_FAN     19   // Ceiling Fan
#define PIN_RELAY_MOTOR   5    // Water Pump

// ====================== WI-FI & MQTT CONFIG =======================
const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;
const char* TOPIC_PREFIX = "unais_smarthome_2026/";

// ====================== SINRIC PRO (GOOGLE ASSISTANT / ALEXA) =====
// Replace these with your free keys from https://sinric.pro
#define APP_KEY           "YOUR_APP_KEY"
#define APP_SECRET        "YOUR_APP_SECRET"
#define LIGHT_ID          "YOUR_LIGHT_DEVICE_ID"
#define FAN_ID            "YOUR_FAN_DEVICE_ID"
#define BEDLIGHT_ID       "YOUR_BEDLIGHT_DEVICE_ID"

WiFiClient espClient;
PubSubClient mqttClient(espClient);
Adafruit_SSD1306 display(128, 64, &Wire, -1);

// ====================== SYSTEM STATES =============================
int waterLevelPercent = 0;
long echoDuration = 0;
int distanceCm = 0;

bool lightState = false;
bool fanState = false;
bool motorState = false;
bool bedLightState = false;
bool pirTriggeredLight = false;
bool wifiOnline = false;
bool sinricEnabled = false;

int lastLightBtn = HIGH;
int lastFanBtn = HIGH;
unsigned long lastLightPressTime = 0;
unsigned long lastFanPressTime = 0;

unsigned long lastTelemetryTime = 0;
unsigned long lastMotionTime = 0;
const unsigned long motionTimeout = 8000;    // 8s room light timeout
unsigned long lastBedStepTime = 0;
const unsigned long bedLightTimeout = 10000; // 10s night light timeout

void connectWiFi();
void connectMQTT();
void setupSinricPro();
void mqttCallback(char* topic, byte* payload, unsigned int length);
void checkManualSwitches();
void readSensors();
void runAutomationLogic();
void publishTelemetry();
void updateOLED();
void setRoomLight(bool state, bool notifySinric = true);
void setCeilingFan(bool state, bool notifySinric = true);
void setBedLight(bool state, bool notifySinric = true);

bool onLightPowerState(const String &deviceId, bool &state) {
  Serial.printf("[Voice] Room Light -> %s\n", state ? "ON" : "OFF");
  pirTriggeredLight = false;
  setRoomLight(state, false);
  if (wifiOnline) publishTelemetry();
  updateOLED();
  return true;
}

bool onFanPowerState(const String &deviceId, bool &state) {
  Serial.printf("[Voice] Ceiling Fan -> %s\n", state ? "ON" : "OFF");
  setCeilingFan(state, false);
  if (wifiOnline) publishTelemetry();
  updateOLED();
  return true;
}

bool onBedLightPowerState(const String &deviceId, bool &state) {
  Serial.printf("[Voice] Bed Night Light -> %s\n", state ? "ON" : "OFF");
  setBedLight(state, false);
  if (wifiOnline) publishTelemetry();
  updateOLED();
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(PIN_RELAY_LIGHT, OUTPUT);
  pinMode(PIN_RELAY_FAN, OUTPUT);
  pinMode(PIN_RELAY_MOTOR, OUTPUT);
  digitalWrite(PIN_RELAY_LIGHT, LOW);
  digitalWrite(PIN_RELAY_FAN, LOW);
  digitalWrite(PIN_RELAY_MOTOR, LOW);

  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_BED_SENSOR, INPUT_PULLUP);
  pinMode(PIN_BED_LIGHT, OUTPUT);
  digitalWrite(PIN_BED_LIGHT, LOW);

  pinMode(PIN_SW_LIGHT, INPUT_PULLUP);
  pinMode(PIN_SW_FAN, INPUT_PULLUP);

  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(10, 25);
  display.println("Connecting WiFi...");
  display.display();

  connectWiFi();

  mqttClient.setServer(mqtt_server, mqtt_port);
  mqttClient.setCallback(mqttCallback);

  setupSinricPro();
}

void loop() {
  if (wifiOnline) {
    if (!mqttClient.connected()) {
      connectMQTT();
    }
    mqttClient.loop();

    if (sinricEnabled) {
      SinricPro.handle();
    }
  }

  checkManualSwitches();

  unsigned long currentMillis = millis();

  // Runs every 1 second: sensors, automation & OLED update
  if (currentMillis - lastTelemetryTime >= 1000) {
    lastTelemetryTime = currentMillis;
    readSensors();
    runAutomationLogic();
    if (wifiOnline) {
      publishTelemetry();
    }
    updateOLED();
  }
}

void checkManualSwitches() {
  unsigned long now = millis();

  int lightBtn = digitalRead(PIN_SW_LIGHT);
  if (lightBtn == LOW && lastLightBtn == HIGH && (now - lastLightPressTime > 250)) {
    lastLightPressTime = now;
    pirTriggeredLight = false;
    setRoomLight(!lightState);
    Serial.printf("[Manual Switch] Room Light -> %s\n", lightState ? "ON" : "OFF");
    if (wifiOnline) publishTelemetry();
    updateOLED();
  }
  lastLightBtn = lightBtn;

  int fanBtn = digitalRead(PIN_SW_FAN);
  if (fanBtn == LOW && lastFanBtn == HIGH && (now - lastFanPressTime > 250)) {
    lastFanPressTime = now;
    setCeilingFan(!fanState);
    Serial.printf("[Manual Switch] Ceiling Fan -> %s\n", fanState ? "ON" : "OFF");
    if (wifiOnline) publishTelemetry();
    updateOLED();
  }
  lastFanBtn = fanBtn;
}

void setRoomLight(bool state, bool notifySinric) {
  lightState = state;
  digitalWrite(PIN_RELAY_LIGHT, lightState ? HIGH : LOW);
  if (notifySinric && sinricEnabled && wifiOnline) {
    SinricProSwitch &myLight = SinricPro[LIGHT_ID];
    myLight.sendPowerStateEvent(lightState);
  }
}

void setCeilingFan(bool state, bool notifySinric) {
  fanState = state;
  digitalWrite(PIN_RELAY_FAN, fanState ? HIGH : LOW);
  if (notifySinric && sinricEnabled && wifiOnline) {
    SinricProSwitch &myFan = SinricPro[FAN_ID];
    myFan.sendPowerStateEvent(fanState);
  }
}

void setBedLight(bool state, bool notifySinric) {
  bedLightState = state;
  digitalWrite(PIN_BED_LIGHT, bedLightState ? HIGH : LOW);
  if (notifySinric && sinricEnabled && wifiOnline) {
    SinricProSwitch &myBed = SinricPro[BEDLIGHT_ID];
    myBed.sendPowerStateEvent(bedLightState);
  }
}

void setupSinricPro() {
  if (!wifiOnline || String(APP_KEY) == "YOUR_APP_KEY") {
    sinricEnabled = false;
    Serial.println("[SinricPro] Keys not set yet -> Voice Sync Standby");
    return;
  }

  SinricProSwitch &myLight = SinricPro[LIGHT_ID];
  myLight.onPowerState(onLightPowerState);

  SinricProSwitch &myFan = SinricPro[FAN_ID];
  myFan.onPowerState(onFanPowerState);

  SinricProSwitch &myBed = SinricPro[BEDLIGHT_ID];
  myBed.onPowerState(onBedLightPowerState);

  SinricPro.onConnected([]() { Serial.println("[SinricPro] Connected to Google/Alexa!"); });
  SinricPro.onDisconnected([]() { Serial.println("[SinricPro] Disconnected!"); });
  SinricPro.begin(APP_KEY, APP_SECRET);
  sinricEnabled = true;
}

// Non-blocking WiFi: prevents hanging if browser blocks WebSockets
void connectWiFi() {
  Serial.print("Connecting to WiFi: ");
  Serial.println(ssid);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password, 6);

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start < 8000)) {
    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    wifiOnline = true;
    Serial.println("\n[WiFi] Connected successfully!");
  } else {
    wifiOnline = false;
    Serial.println("\n[WiFi] Gateway Busy -> Running in Offline / Local Mode!");
  }
}

void connectMQTT() {
  if (!wifiOnline) return;

  if (!mqttClient.connected()) {
    Serial.print("[MQTT] Connecting to Cloud Broker...");
    String clientId = "ESP32_Swalih_" + String(random(0xffff), HEX);
    if (mqttClient.connect(clientId.c_str())) {
      Serial.println(" Connected!");
      String subTopic = String(TOPIC_PREFIX) + "command/#";
      mqttClient.subscribe(subTopic.c_str());
    } else {
      Serial.println(" Retry later...");
    }
  }
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String message = "";
  for (unsigned int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  String topicStr = String(topic);

  if (topicStr.endsWith("/command/light")) {
    pirTriggeredLight = false;
    setRoomLight(message == "1");
  } else if (topicStr.endsWith("/command/fan")) {
    setCeilingFan(message == "1");
  } else if (topicStr.endsWith("/command/bedlight")) {
    setBedLight(message == "1");
  }

  publishTelemetry();
  updateOLED();
}

void readSensors() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);

  echoDuration = pulseIn(PIN_ECHO, HIGH, 30000);
  if (echoDuration > 0) {
    distanceCm = echoDuration * 0.034 / 2;
    int level = map(distanceCm, 180, 20, 0, 100);
    waterLevelPercent = constrain(level, 0, 100);
  }
}

void runAutomationLogic() {
  // 1. Water Pump Automation (<=20% ON, >=95% OFF)
  if (waterLevelPercent <= 20 && !motorState) {
    motorState = true;
    digitalWrite(PIN_RELAY_MOTOR, HIGH);
  } else if (waterLevelPercent >= 95 && motorState) {
    motorState = false;
    digitalWrite(PIN_RELAY_MOTOR, LOW);
  }

  // 2. PIR Motion Light Automation
  int motion = digitalRead(PIN_PIR);
  if (motion == HIGH) {
    lastMotionTime = millis();
    if (!lightState) {
      pirTriggeredLight = true;
      setRoomLight(true);
    }
  } else {
    if (lightState && pirTriggeredLight && (millis() - lastMotionTime > motionTimeout)) {
      pirTriggeredLight = false;
      setRoomLight(false);
    }
  }

  // 3. Bed Foot-Level Night Light Automation
  int bedSensorVal = digitalRead(PIN_BED_SENSOR);
  if (bedSensorVal == LOW) {
    lastBedStepTime = millis();
    if (!bedLightState) {
      setBedLight(true);
    }
  } else {
    if (bedLightState && (millis() - lastBedStepTime > bedLightTimeout)) {
      setBedLight(false);
    }
  }
}

void publishTelemetry() {
  String pubTopic = String(TOPIC_PREFIX) + "telemetry";
  String payload = "{";
  payload += "\"water\":" + String(waterLevelPercent) + ",";
  payload += "\"dist\":" + String(distanceCm) + ",";
  payload += "\"light\":" + String(lightState ? 1 : 0) + ",";
  payload += "\"fan\":" + String(fanState ? 1 : 0) + ",";
  payload += "\"pump\":" + String(motorState ? 1 : 0) + ",";
  payload += "\"bed\":" + String(bedLightState ? 1 : 0);
  payload += "}";

  mqttClient.publish(pubTopic.c_str(), payload.c_str());
}

void updateOLED() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(8, 2);
  display.print("SMART HOME 5-IN-1");
  display.drawLine(0, 12, 128, 12, SSD1306_WHITE);

  display.setCursor(2, 18);
  display.print("Light : ");
  display.print(lightState ? "[ON]" : "OFF");

  display.setCursor(2, 29);
  display.print("Fan   : ");
  display.print(fanState ? "[ON]" : "OFF");

  display.setCursor(2, 40);
  display.print("Bed   : ");
  display.print(bedLightState ? "[ON]" : "OFF");

  display.setCursor(2, 52);
  display.print("Tank:");
  display.print(waterLevelPercent);
  display.print("% Pmp:");
  display.print(motorState ? "[ON]" : "OFF");

  display.display();
}
