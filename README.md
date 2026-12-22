# 🏡 Smart Home IoT Automation & Monitoring System
### College Project (Streamlined Scope) with ESP32 & Wokwi

This project implements a practical, highly demonstrative IoT Smart Home system focusing on:
1. **Smart Lighting** (PIR Motion automated + Manual override)
2. **Ceiling Fan Control** (App / Voice / Command control)
3. **Motion Detection** (HC-SR501 PIR Sensor)
4. **Automatic Water Tank Monitoring & Motor Pump Control** (Ultrasonic HC-SR04 + Relay)
5. **Smart Motorized Curtains** (SG90 Servo motor - 180° Open / 0° Close)
6. **Live Electricity Consumption Monitoring** (Real-time Watts + Accumulated kWh)
7. **Central Smart Dashboard** (0.96" I2C OLED Display)

---

## 📁 Project Files
- **[sketch.ino](file:///c:/Users/unais/Downloads/Antigravity/College%20Project/sketch.ino)** - Clean, error-free ESP32 Arduino C++ source code.
- **[diagram.json](file:///c:/Users/unais/Downloads/Antigravity/College%20Project/diagram.json)** - Updated schematic for Wokwi (only the 7 target features).
- **[libraries.txt](file:///c:/Users/unais/Downloads/Antigravity/College%20Project/libraries.txt)** - Minimal required libraries list.
- **[miniature_model.jpg](file:///c:/Users/unais/Downloads/Antigravity/College%20Project/miniature_model.jpg)** - 3D reference prototype illustration.

---

## 🚀 How to Run in Wokwi
1. Open your project on **[wokwi.com](https://wokwi.com)**.
2. In **`sketch.ino`**, replace all code with the new contents of **[sketch.ino](file:///c:/Users/unais/Downloads/Antigravity/College%20Project/sketch.ino)**.
3. In **`diagram.json`**, replace with the updated contents of **[diagram.json](file:///c:/Users/unais/Downloads/Antigravity/College%20Project/diagram.json)**.
4. In **`libraries.txt`**, make sure the 3 libraries are listed:
   - `Adafruit SSD1306`
   - `Adafruit GFX Library`
   - `ESP32Servo`
5. Click the green **Play (▶)** button!

---

## 📌 Pin Connection Reference

| Component | ESP32 GPIO | Description |
| :--- | :---: | :--- |
| **OLED Display** | `GPIO 21 (SDA), GPIO 22 (SCL)` | Central Live Dashboard |
| **Ultrasonic Sensor (Tank)** | `GPIO 4 (TRIG), GPIO 16 (ECHO)` | Water Level Sensor |
| **PIR Motion Sensor** | `GPIO 27` | Room Motion Sensor |
| **Curtain Servo Motor** | `GPIO 26` | Motorized Curtain Control |
| **Relay 1 (Light)** | `GPIO 23` | Room Light Relay |
| **Relay 2 (Fan)** | `GPIO 19` | Ceiling Fan Relay |
| **Relay 3 (Water Motor)** | `GPIO 5` | Water Pump Relay |
