#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <ESP32Servo.h>

// ====================== PIN DEFINITIONS ===========================
#define PIN_OLED_SDA      21
#define PIN_OLED_SCL      22

#define PIN_TRIG          4
#define PIN_ECHO          16
#define PIN_PIR           27

#define PIN_BED_SENSOR    33   // Floor-level sensor under bed
#define PIN_BED_LIGHT     18   // Foot-level soft night light LED

#define PIN_CURTAIN_LEFT  26   // Left End Curtain Servo
#define PIN_CURTAIN_RIGHT 25   // Right End Curtain Servo

#define PIN_RELAY_LIGHT   23   // Room Light
#define PIN_RELAY_FAN     19   // Ceiling Fan
#define PIN_RELAY_MOTOR   5    // Water Pump

// ====================== WI-FI & MQTT CONFIG =======================
const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;
const char* TOPIC_PREFIX = "unais_smarthome_2026/";

WiFiClient espClient;
PubSubClient mqttClient(espClient);

Adafruit_SSD1306 display(128, 64, &Wire, -1);
Servo curtainLeft;
Servo curtainRight;

// ====================== SYSTEM STATES =============================
int waterLevelPercent = 0;
long echoDuration = 0;
int distanceCm = 0;

bool lightState = false;
bool fanState = false;
bool motorState = false;
bool bedLightState = false;
bool curtainOpen = false;
int curtainPercent = 0;
bool wifiOnline = false;

unsigned long lastTelemetryTime = 0;

unsigned long lastMotionTime = 0;
const unsigned long motionTimeout = 8000;    // 8s room light timeout
unsigned long lastBedStepTime = 0;
const unsigned long bedLightTimeout = 10000; // 10s night light timeout

void connectWiFi();
void connectMQTT();
void mqttCallback(char* topic, byte* payload, unsigned int length);
void setCurtainPosition(int percent);
void readSensors();
void runAutomationLogic();
void publishTelemetry();
void updateOLED();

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

  curtainLeft.attach(PIN_CURTAIN_LEFT);
  curtainRight.attach(PIN_CURTAIN_RIGHT);
  setCurtainPosition(0); // Start closed (center-meeting)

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
}

void loop() {
  if (wifiOnline) {
    if (!mqttClient.connected()) {
      connectMQTT();
    }
    mqttClient.loop();
  }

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

// Non-blocking WiFi: prevents hanging if browser blocks WebSockets
void connectWiFi() {
  Serial.print("Connecting to WiFi: ");
  Serial.println(ssid);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, "", 6);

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
    lightState = (message == "1");
    digitalWrite(PIN_RELAY_LIGHT, lightState ? HIGH : LOW);
  } else if (topicStr.endsWith("/command/fan")) {
    fanState = (message == "1");
    digitalWrite(PIN_RELAY_FAN, fanState ? HIGH : LOW);
  } else if (topicStr.endsWith("/command/bedlight")) {
    bedLightState = (message == "1");
    digitalWrite(PIN_BED_LIGHT, bedLightState ? HIGH : LOW);
  } else if (topicStr.endsWith("/command/curtain")) {
    int val = message.toInt();
    if (val > 100) val = 100; // Backward compatibility if 180 is sent
    setCurtainPosition(val);
  }

  publishTelemetry();
  updateOLED();
}

void setCurtainPosition(int percent) {
  curtainPercent = constrain(percent, 0, 100);
  curtainOpen = (curtainPercent > 0);

  // Center-opening dual motors move in opposite directions
  int leftAngle = map(curtainPercent, 0, 100, 0, 180);
  int rightAngle = map(curtainPercent, 0, 100, 180, 0);

  curtainLeft.write(leftAngle);
  curtainRight.write(rightAngle);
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
      lightState = true;
      digitalWrite(PIN_RELAY_LIGHT, HIGH);
    }
  } else {
    if (lightState && (millis() - lastMotionTime > motionTimeout)) {
      lightState = false;
      digitalWrite(PIN_RELAY_LIGHT, LOW);
    }
  }

  // 3. Bed Foot-Level Night Light Automation
  int bedSensorVal = digitalRead(PIN_BED_SENSOR);
  if (bedSensorVal == LOW) {
    lastBedStepTime = millis();
    if (!bedLightState) {
      bedLightState = true;
      digitalWrite(PIN_BED_LIGHT, HIGH);
    }
  } else {
    if (bedLightState && (millis() - lastBedStepTime > bedLightTimeout)) {
      bedLightState = false;
      digitalWrite(PIN_BED_LIGHT, LOW);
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
  payload += "\"bed\":" + String(bedLightState ? 1 : 0) + ",";
  payload += "\"curtain\":" + String(curtainOpen ? 1 : 0) + ",";
  payload += "\"curtainPos\":" + String(curtainPercent);
  payload += "}";

  mqttClient.publish(pubTopic.c_str(), payload.c_str());
}

void updateOLED() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(8, 2);
  display.print("SMART HOME 5-IN-1");
  display.drawLine(0, 12, 128, 12, SSD1306_WHITE);

  // Line 1: Light & Fan
  display.setCursor(2, 18);
  display.print("Lgt:");
  display.print(lightState ? "ON " : "OFF");
  display.print(" Fan:");
  display.print(fanState ? "ON" : "OFF");

  // Line 2: Bed Night Light & Curtains
  display.setCursor(2, 29);
  display.print("Bed:");
  display.print(bedLightState ? "ON " : "OFF");
  display.print(" Crt:");
  display.print(curtainPercent);
  display.print("%");

  // Line 3: Water Tank & Pump
  display.setCursor(2, 42);
  display.print("Tank:");
  display.print(waterLevelPercent);
  display.print("% Pmp:");
  display.print(motorState ? "ON" : "OFF");

  display.display();
}
