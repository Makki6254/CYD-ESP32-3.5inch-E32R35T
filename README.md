ESP32 Smart Home Control Center
An all-in-one ESP32-based home automation system featuring a TFT Touch UI, NeoPixel RGB control, DHT11 sensor monitoring, and a Mobile-responsive Web Dashboard with a captive portal.

✨ Features
Dual Interface: Control via the physical 3.5" TFT Touch screen or any smartphone.

Captive Portal: Automatically opens the login page when connecting to the "SmartHome-Control" WiFi.

RGB Effects: Solid, Rainbow, Pulse, Chase, and Strobe modes for NeoPixel strips.

Environment Tracking: Real-time Temperature and Humidity display (DHT11).

Security: Password-protected web dashboard (Default: 21026).

Auto-Dim/Sleep: Automatically switches to the sensor screen after 5 minutes of inactivity.

🛠️ Hardware Requirements
ESP32 (Development Board CYD 3.5inch)

TFT LCD Screen (Compatible with ILI9488 or similar SPI drivers)

DHT11 Temperature/Humidity Sensor

WS2812B NeoPixel Strip

Relay Module (For Lights and Fan)

🚀 Installation & Setup
1. Libraries Required
Install the following libraries via the Arduino Library Manager:

TFT_eSPI by Bodmer

Adafruit_NeoPixel

DHT sensor library by Adafruit

Adafruit Unified Sensor

2. CRITICAL: Library Configuration
The TFT_eSPI library requires manual configuration to match your specific screen pins.

Locate your Arduino library folder (usually Documents/Arduino/libraries).

Open the TFT_eSPI folder.

Replace the existing User_Setup.h file inside that folder with the one provided in this repository.

Note: If your screen driver or pins are different, you may need to edit this file manually.

3. Uploading
Open SmartHome_Control.ino in Arduino IDE.

Ensure Partition Scheme is set to "Default 4MB with SPIFFS" or "LittleFS".

Select your ESP32 board and click Upload.

📱 How to Use
Connect your phone to the WiFi network: SmartHome-Control.

A login page should pop up automatically. If not, go to 192.168.4.1 in your browser.

Enter the password: 21026.

Control your lights, fan, and RGB strip from the dashboard!

💡 Project Tips for the User
Calibration: On the first boot, the screen will ask you to touch the corners to calibrate. This data is saved to LittleFS.

Inactivity: If you don't touch the screen for 5 minutes, it switches to a large-font Temperature/Humidity display—perfect for a bedside or wall-mounted clock/stat.

Pin mapping: * DHT11: GPIO 25

NeoPixels: GPIO 3

Relays: GPIO 22, 16, 17

TFT Backlight: GPIO 27

#ScreenShots
![20251229_102524](https://github.com/user-attachments/assets/90412846-5dcd-410f-9cc7-27473cd58ffb)
![20251229_102518](https://github.com/user-attachments/assets/aca7c74a-38de-47b5-a70a-199db8315071)
![20251229_102541](https://github.com/user-attachments/assets/20789857-5ec3-4d55-a6ae-b24773c7d6d4)
![20251229_102532](https://github.com/user-attachments/assets/b5820845-9cb1-466c-b166-81176a9cdba0)
