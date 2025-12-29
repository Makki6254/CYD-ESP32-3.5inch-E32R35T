#include <LittleFS.h>
#include <TFT_eSPI.h>
#include "Free_Fonts.h"
#include <Adafruit_NeoPixel.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <DHT.h>  // Add DHT library

// DNS and Web Server
const byte DNS_PORT = 53;
DNSServer dnsServer;
WebServer webServer(80);

// WiFi Access Point Configuration
const char* AP_SSID = "SmartHome-Control";
const char* AP_PASS = ""; // Open network
IPAddress apIP(192, 168, 4, 1);

// Web authentication
const String PASSWORD = "21026";
bool isAuthenticated = false;

#define CALIBRATION_FILE "/TouchCalData1"
#define REPEAT_CAL false  // set true once to force recalibration

// DHT11 Sensor Configuration
#define DHTPIN 25        // GPIO pin for DHT11
#define DHTTYPE DHT11    // DHT 11
DHT dht(DHTPIN, DHTTYPE);

// DHT variables
float temperature = 0;
float humidity = 0;
float lastDisplayedTemp = -100;  // Store last displayed values
float lastDisplayedHum = -100;
bool dhtError = false;
unsigned long lastDHTRead = 0;
const unsigned long DHT_READ_INTERVAL = 2000; // Read every 2 seconds

// UI state management
int screen = 0; // 0 = Home, 1 = RGB Screen, 2 = Temperature/Humidity Screen
bool updateTftHome = false; // Flag to update TFT display after web control
bool tempScreenDrawn = false; // Track if temp screen is already drawn

// Inactivity timeout variables
unsigned long lastTouchTime = 0;
const unsigned long inactiveTimeout = 4 * 60 * 1000; // 5 minutes in milliseconds

// Time variables (only used for web interface)
static uint8_t conv2d(const char* p);
uint8_t hh = conv2d(__TIME__);
uint8_t mm = conv2d(__TIME__ + 3);
uint8_t ss = conv2d(__TIME__ + 6);
unsigned long lastTimeUpdate = 0; // Track last time update

// RGB Strip Configuration
#define NEOPIXEL_PIN 3     // GPIO pin for the NeoPixel strip
#define NUMPIXELS    300     // Number of LEDs in the strip
Adafruit_NeoPixel strip(NUMPIXELS, NEOPIXEL_PIN, NEO_GRB + NEO_KHZ800);
uint8_t currentBrightness = 255;
// Add new global variables for effects
String currentEffect = "solid"; // Current active effect
unsigned long lastEffectUpdate = 0; // Last effect update time
uint32_t effectColor = strip.Color(255, 255, 255); // Color for effects
uint8_t effectBrightness = 255; // Brightness for effects
uint16_t effectPosition = 0; // Position for moving effects
uint32_t currentColor = 0; // Or any initial color, like strip.Color(255, 255, 255);
// Control pins
const int LIGHT1_PIN = 22;
const int LIGHT2_PIN = 16;
const int FAN_PIN    = 17;
const int BACKLIGHT_PIN = 27;

TFT_eSPI tft = TFT_eSPI();

// Button geometry struct
struct Button {
  uint16_t x, y, w, h;
  const char* label;
  bool state;
  uint16_t colorOn;
  uint16_t colorOff;
};

// Home Screen Buttons
Button btn1, btn2, btn3, btnRGB;

// RGB Screen Buttons
Button btnBack;
Button btnOff; // New button for turning the strip off
// Color Picker coordinates
int colorPickerX = 40;
int colorPickerY = 60;
int colorPickerW = 240;
int colorPickerH = 150;

// Brightness Slider
int sliderX = 100;
int sliderY = 280;
int sliderW = 240;
int sliderH = 20;

// Debounce
const unsigned long touchDebounceMs = 250;

// --- Function Prototypes ---
void setupPins();
void applyOutputs();
void drawHeader(const char* title);
void drawButton(const Button &b);
void drawTemperatureHumidityScreen();  // Draw the full screen once
void updateTemperatureHumidityValues(); // Update only the values
void readDHTData();             // Read DHT sensor
void handleClockTouch(uint16_t tx, uint16_t ty);
void drawSimpleButton(const Button &b);
bool pointInButton(const Button &b, uint16_t px, uint16_t py);
void redrawHome();
void handleHomeTouch(uint16_t tx, uint16_t ty);
void redrawRGB();
void handleRGBTouch(uint16_t tx, uint16_t ty);
void touch_calibrate();
void drawColorPicker();
void drawBrightnessSlider();
void setPixelColor(uint32_t color);
void setPixelBrightness(uint8_t brightness);
void handleDashboard();
void handleControl();
void handleRoot();
void handleNotFound();
void handleLogin();
void handleVerify();
void handleLogout();
void updateTime();
void handleSetTime();

void setup() {
  Serial.begin(115200);
  Serial.println("Home Automation UI starting...");
  
  // Initialize DHT sensor
  dht.begin();
  Serial.println("DHT11 sensor initialized on GPIO 25");
  
  // Start WiFi Access Point
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  Serial.print("AP IP address: ");
  Serial.println(WiFi.softAPIP());

  // Start DNS Server (captive portal)
  dnsServer.start(DNS_PORT, "*", apIP);
  Serial.println("DNS Server started");

  // Setup Web Server
  webServer.on("/", handleRoot);
  webServer.on("/login", handleLogin);
  webServer.on("/verify", HTTP_POST, handleVerify);
  webServer.on("/dashboard", handleDashboard);
  webServer.on("/control", handleControl);
  webServer.on("/settime", handleSetTime);
  webServer.on("/logout", handleLogout);
  webServer.onNotFound(handleNotFound);
  webServer.begin();
  Serial.println("Web Server started");

  setupPins();
  tft.begin();
  tft.setRotation(1);
  digitalWrite(BACKLIGHT_PIN, HIGH);
  strip.begin();
  strip.setBrightness(currentBrightness);
  strip.show();
  touch_calibrate();
  redrawHome();

  // Initialize last touch time
  lastTouchTime = millis();
  lastTimeUpdate = millis(); // Initialize time tracking for web interface
  lastDHTRead = millis();    // Initialize DHT read time

  Serial.println("UI ready");
}

// Read DHT11 data
void readDHTData() {
  unsigned long currentMillis = millis();
  
  // Read DHT data every 2 seconds
  if (currentMillis - lastDHTRead >= DHT_READ_INTERVAL) {
    lastDHTRead = currentMillis;
    
    // Read temperature as Celsius
    float newTemp = dht.readTemperature();
    // Read humidity
    float newHum = dht.readHumidity();
    
    // Check if any reads failed
    if (isnan(newTemp) || isnan(newHum)) {
      Serial.println("Failed to read from DHT sensor!");
      dhtError = true;
      temperature = -99; // Error value
      humidity = -99;    // Error value
    } else {
      dhtError = false;
      temperature = newTemp;
      humidity = newHum;
      Serial.printf("Temperature: %.1f°C, Humidity: %.1f%%\n", temperature, humidity);
    }
    
    // Update display if we're on the temperature/humidity screen
    if (screen == 2) {
      updateTemperatureHumidityValues();
    }
  }
}

// Update time for web interface only
void updateTime() {
  unsigned long currentMillis = millis();
  if (currentMillis - lastTimeUpdate >= 1000) {
    lastTimeUpdate = currentMillis;
    
    ss++;
    if (ss == 60) {
      ss = 0;
      mm++;
      if (mm == 60) {
        mm = 0;
        hh++;
        if (hh == 24) {
          hh = 0;
        }
      }
    }
  }
}

// Captive portal handler - redirect all requests to login
void handleNotFound() {
  webServer.sendHeader("Location", "http://" + apIP.toString() + "/login", true);
  webServer.send(302, "text/plain", "");
}

void loop() {
  updateTime(); // Update time for web interface
  readDHTData(); // Read DHT data periodically
  dnsServer.processNextRequest(); // Handle DNS requests
  webServer.handleClient();       // Handle web requests
  
  // Update effects if active
  if (currentEffect != "solid" && currentEffect != "off") {
    updateEffects();
  } 
  
  static uint16_t tx = 0, ty = 0;

  // Check for a touch input
  if (tft.getTouch(&tx, &ty)) {
    unsigned long now = millis();
    // Debounce the touch
    if (now - lastTouchTime < touchDebounceMs) {
      while (tft.getTouch(&tx, &ty));
      return;
    }
    lastTouchTime = now;

    // Handle touch based on the current screen
    if (screen == 0) {
      handleHomeTouch(tx, ty);
    } else if (screen == 1) {
      handleRGBTouch(tx, ty);
    } else if (screen == 2) {
      // Any touch on the temperature/humidity screen returns to the home screen
      screen = 0;
      tempScreenDrawn = false; // Reset flag for next time
      redrawHome();
    }
    // Wait for touch release
    while (tft.getTouch(&tx, &ty)) delay(20);
  }

  // Inactivity timeout check - after 5 minutes, switch to temperature/humidity screen
  if (screen != 2 && millis() - lastTouchTime >= inactiveTimeout) {
    screen = 2; // Switch to temperature/humidity screen
    tempScreenDrawn = false; // Force redraw of the screen
  }
  
  // If we're on screen 2 and haven't drawn it yet, draw it now
  if (screen == 2 && !tempScreenDrawn) {
    drawTemperatureHumidityScreen();
    tempScreenDrawn = true;
  }
}

// Function to draw the temperature/humidity screen (only once)
void drawTemperatureHumidityScreen() {
  tft.fillScreen(TFT_BLACK);

  
  
  //Draw temperature label
  tft.setFreeFont(FF18);
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("TEMPERATURE", tft.width()/2, 20);
  
  // Draw unit
  tft.setFreeFont(FMBO24);
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawString("°C", tft.width()/2 + 135, 70);
  
  
  // Draw humidity label
  tft.setFreeFont(FF18);
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("HUMIDITY", tft.width()/2, 180);
  
  // Draw unit
  tft.setFreeFont(FMBO24);
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawString("%", tft.width()/2 + 135, 235);
  
  // Draw initial values
  updateTemperatureHumidityValues();
}

// Function to update only the temperature and humidity values
void updateTemperatureHumidityValues() {
  // Only update if values have changed
  if (temperature != lastDisplayedTemp || humidity != lastDisplayedHum || dhtError) {
    
    // Update temperature value
    tft.setTextFont(7); // Large font for numbers
    tft.setTextSize(2);
    tft.setTextDatum(TC_DATUM);
    
    if (dhtError) {
      // Error state - show dashes
      tft.setTextColor(TFT_RED, TFT_BLACK); // Red text on black background
      tft.drawString("--", tft.width()/2, 100);
      
      // Clear the previous value area if it was normal
      if (!isnan(lastDisplayedTemp) && lastDisplayedTemp > -90) {
        tft.fillRect(tft.width()/2 - 80, 100 - 25, 160, 50, TFT_BLACK);
      }
    } else {
      // Normal reading
      if (temperature != lastDisplayedTemp) {
        // Clear previous value area
        
        // Draw new value
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        char tempStr[10];
        sprintf(tempStr, "%.1f", temperature);
        tft.drawString(tempStr, tft.width()/2, 50);
      }
    }
    
    // Update humidity value
    if (dhtError) {
      // Error state - show dashes
      tft.setTextColor(TFT_RED, TFT_BLACK); // Red text on black background
      tft.drawString("--", tft.width()/2, 220);
      
      // Clear the previous value area if it was normal
      if (!isnan(lastDisplayedHum) && lastDisplayedHum > -90) {
        tft.fillRect(tft.width()/2 - 80, 220 - 25, 160, 50, TFT_BLACK);
      }
    } else {
      // Normal reading
      if (humidity != lastDisplayedHum) {
        // Clear previous value area
        
        // Draw new value
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        char humStr[10];
        sprintf(humStr, "%.1f", humidity);
        tft.drawString(humStr, tft.width()/2, 210);
      }
    }
    
    // Store current values for next comparison
    lastDisplayedTemp = temperature;
    lastDisplayedHum = humidity;
  }
}

// Login page handler
void handleLogin() {
  String html = "<!DOCTYPE html><html><head><title>Login</title>";
  html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">";
  html += "<style>body{font-family:Arial,sans-serif;text-align:center;background:#f0f0f0;margin:0;padding:20px;}";
  html += ".container{max-width:400px;margin:0 auto;background:white;padding:20px;border-radius:10px;box-shadow:0 0 10px rgba(0,0,0,0.1);}";
  html += "h1{color:#2c3e50;}";
  html += "input[type=password]{width:100%;padding:10px;margin:10px 0;border:1px solid #ddd;border-radius:5px;}";
  html += "button{background:#4CAF50;color:white;border:none;padding:10px 20px;border-radius:5px;font-size:16px;cursor:pointer;}";
  html += ".error{color:red;margin-top:10px;}</style></head><body>";
  html += "<div class=\"container\"><h1>Login Required</h1>";
  html += "<form action=\"/verify\" method=\"POST\">";
  html += "<input type=\"password\" name=\"password\" placeholder=\"Enter Password\" required><br>";
  html += "<button type=\"submit\">Login</button></form>";
  
  if (webServer.hasArg("error")) {
    html += "<div class=\"error\">Incorrect password!</div>";
  }
  
  html += "</div></body></html>";
  
  webServer.send(200, "text/html", html);
}

// Password verification handler
void handleVerify() {
  String password = webServer.arg("password");
  
  if (password == PASSWORD) {
    isAuthenticated = true;
    webServer.sendHeader("Location", "/dashboard", true);
    webServer.send(302, "text/plain", "");
  } else {
    webServer.sendHeader("Location", "/login?error=1", true);
    webServer.send(302, "text/plain", "");
  }
}

// Logout handler
void handleLogout() {
  isAuthenticated = false;
  webServer.sendHeader("Location", "/login", true);
  webServer.send(302, "text/plain", "");
}

// Root handler - redirect to login
void handleRoot() {
  webServer.sendHeader("Location", "/login", true);
  webServer.send(302, "text/plain", "");
}

void handleDashboard() {
  if (!isAuthenticated) {
    webServer.sendHeader("Location", "/login", true);
    webServer.send(302, "text/plain", "");
    return;
  }
  
  // Convert current RGB to hex
  char hexColor[7];
  sprintf(hexColor, "#%02X%02X%02X", 
          (currentColor >> 16) & 0xFF, 
          (currentColor >> 8) & 0xFF, 
          currentColor & 0xFF);

  // Get current time in 24-hour format
  char currentTime[9];
  sprintf(currentTime, "%02d:%02d:%02d", hh, mm, ss);

  // Build HTML string
  String html = R"=====(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Smart Home Control</title>
  <link rel="stylesheet" href="https://cdnjs.cloudflare.com/ajax/libs/font-awesome/6.4.0/css/all.min.css">
  <style>
    * {
      box-sizing: border-box;
      margin: 0;
      padding: 0;
      font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
    }
    
    body {
      background: linear-gradient(135deg, #1a2a6c, #b21f1f, #1a2a6c);
      color: #fff;
      min-height: 100vh;
      padding: 20px;
      display: flex;
      justify-content: center;
      align-items: center;
    }
    
    .container {
      width: 100%;
      max-width: 500px;
      background: rgba(25, 25, 35, 0.85);
      backdrop-filter: blur(10px);
      border-radius: 20px;
      box-shadow: 0 15px 35px rgba(0, 0, 0, 0.5);
      overflow: hidden;
      padding: 25px;
    }
    
    header {
      text-align: center;
      margin-bottom: 20px;
      padding-bottom: 15px;
      border-bottom: 1px solid rgba(255, 255, 255, 0.1);
    }
    
    h1 {
      font-size: 28px;
      font-weight: 600;
      margin-bottom: 5px;
      color: #e0e0ff;
      text-shadow: 0 0 10px rgba(100, 150, 255, 0.5);
    }
    
    .time-display {
      font-size: 16px;
      color: #a0a0ff;
      margin-top: 5px;
    }
    
    .card {
      background: rgba(30, 30, 45, 0.7);
      border-radius: 15px;
      padding: 20px;
      margin-bottom: 20px;
      box-shadow: 0 5px 15px rgba(0, 0, 0, 0.3);
    }
    
    .card-title {
      display: flex;
      align-items: center;
      font-size: 18px;
      margin-bottom: 15px;
      color: #a0a0ff;
    }
    
    .card-title i {
      margin-right: 10px;
      font-size: 20px;
    }
    
    .btn-grid {
      display: grid;
      grid-template-columns: repeat(3, 1fr);
      gap: 12px;
      margin-bottom: 15px;
    }
    
    .btn {
      padding: 12px;
      border: none;
      border-radius: 10px;
      background: linear-gradient(135deg, #4a00e0, #8e2de2);
      color: white;
      font-weight: 600;
      cursor: pointer;
      transition: all 0.3s ease;
      box-shadow: 0 4px 6px rgba(0, 0, 0, 0.2);
      display: flex;
      flex-direction: column;
      align-items: center;
      justify-content: center;
      text-align: center;
      min-height: 80px;
    }
    
    .btn i {
      font-size: 24px;
      margin-bottom: 8px;
    }
    
    .btn:hover {
      transform: translateY(-3px);
      box-shadow: 0 7px 14px rgba(0, 0, 0, 0.3);
      background: linear-gradient(135deg, #5a10f0, #9e3df2);
    }
    
    .btn:active {
      transform: translateY(1px);
    }
    
    .btn.off {
      background: linear-gradient(135deg, #ff416c, #ff4b2b);
    }
    
    .btn.effect {
      background: linear-gradient(135deg, #00b09b, #96c93d);
    }
    
    .btn.color {
      background: transparent;
      border: 2px solid rgba(100, 100, 255, 0.3);
    }
    
    .status {
      display: flex;
      align-items: center;
      padding: 10px;
      background: rgba(0, 0, 0, 0.2);
      border-radius: 10px;
      margin: 8px 0;
      font-size: 15px;
    }
    
    .status-indicator {
      width: 12px;
      height: 12px;
      border-radius: 50%;
      margin-right: 10px;
    }
    
    .status.on .status-indicator {
      background: #00ff00;
      box-shadow: 0 0 10px #00ff00;
    }
    
    .status.off .status-indicator {
      background: #ff0000;
      box-shadow: 0 0 10px #ff0000;
    }
    
    .color-preview {
      width: 100%;
      height: 60px;
      border-radius: 10px;
      margin: 15px 0;
      background: linear-gradient(90deg, red, orange, yellow, green, blue, indigo, violet);
      position: relative;
    }
    
    .color-picker {
      width: 100%;
      height: 100%;
      opacity: 0;
      cursor: pointer;
    }
    
    .slider-container {
      margin: 15px 0;
    }
    
    .slider-label {
      display: flex;
      justify-content: space-between;
      margin-bottom: 8px;
    }
    
    .slider {
      width: 100%;
      height: 10px;
      -webkit-appearance: none;
      appearance: none;
      background: linear-gradient(90deg, #000, #fff);
      border-radius: 5px;
      outline: none;
    }
    
    .slider::-webkit-slider-thumb {
      -webkit-appearance: none;
      width: 25px;
      height: 25px;
      border-radius: 50%;
      background: #fff;
      cursor: pointer;
      box-shadow: 0 0 10px rgba(0, 0, 0, 0.5);
      border: 2px solid #8e2de2;
    }
    
    .logout-btn {
      width: 100%;
      padding: 15px;
      border: none;
      border-radius: 10px;
      background: linear-gradient(135deg, #ff416c, #ff4b2b);
      color: white;
      font-weight: 600;
      cursor: pointer;
      transition: all 0.3s ease;
      margin-top: 10px;
      font-size: 16px;
    }
    
    .logout-btn:hover {
      transform: translateY(-3px);
      box-shadow: 0 7px 14px rgba(0, 0, 0, 0.3);
    }
    
    .effect-active {
      box-shadow: 0 0 0 3px #fff, 0 0 0 6px #8e2de2;
      animation: pulse 1.5s infinite;
    }
    
    @keyframes pulse {
      0% { transform: scale(1); }
      50% { transform: scale(1.05); }
      100% { transform: scale(1); }
    }
    
    .color-btn.active {
      box-shadow: 0 0 0 3px #fff, 0 0 0 6px #4a00e0;
    }
    
    .notification {
      position: fixed;
      top: 20px;
      right: 20px;
      padding: 15px 25px;
      background: rgba(30, 30, 45, 0.95);
      border-radius: 10px;
      box-shadow: 0 5px 15px rgba(0, 0, 0, 0.3);
      transform: translateX(200%);
      transition: transform 0.3s ease;
      border-left: 4px solid #8e2de2;
    }
    
    .notification.show {
      transform: translateX(0);
    }
  </style>
</head>
<body>
  <div class="container">
    <header>
      <h1><i class="fas fa-home"></i> Smart Home Control</h1>
      <div class="time-display">Current Time: )=====";
  html += currentTime;
  html += R"=====(</div>
    </header>
    
    <div class="card">
      <div class="card-title"><i class="fas fa-lightbulb"></i> Lighting Controls</div>
      
      <div class="btn-grid">
        <button class="btn" onclick="control('light1')">
          <i class="fas fa-paint-brush"></i>
          Gallery Light
        </button>
        <button class="btn" onclick="control('light2')">
          <i class="fas fa-lightbulb"></i>
          Room Light
        </button>
        <button class="btn" onclick="control('fan')">
          <i class="fas fa-fan"></i>
          Fan
        </button>
      </div>
      
      <div class="status">
        <div class="status-indicator"></div>
        Gallery Light: )=====";
  html += btn1.state ? "<span class='on'>ON</span>" : "<span class='off'>OFF</span>";
  html += R"=====(
      </div>
      <div class="status">
        <div class="status-indicator"></div>
        Room Light: )=====";
  html += btn2.state ? "<span class='on'>ON</span>" : "<span class='off'>OFF</span>";
  html += R"=====(
      </div>
      <div class="status">
        <div class="status-indicator"></div>
        Fan: )=====";
  html += btn3.state ? "<span class='on'>ON</span>" : "<span class='off'>OFF</span>";
  html += R"=====(
      </div>
    </div>
    
    <div class="card">
      <div class="card-title"><i class="fas fa-palette"></i> RGB Lighting</div>
      
      <div class="color-preview" id="colorPreview" style="background-color: )=====";
  html += hexColor;
  html += R"=====(;">
        <input type="color" id="colorPicker" class="color-picker" value=")=====";
  html += hexColor;
  html += R"=====(">
      </div>
      
      <div class="slider-container">
        <div class="slider-label">
          <span>Brightness</span>
          <span id="brightnessValue">)=====";
  html += currentBrightness;
  html += R"=====(%</span>
        </div>
        <input type="range" min="0" max="255" value=")=====";
  html += currentBrightness;
  html += R"=====(" class="slider" id="brightness">
      </div>
      
      <div class="btn-grid">
        <button class="btn off" id="btnOff" onclick="rgbOff()">
          <i class="fas fa-power-off"></i>
          Turn Off
        </button>
        <button class="btn effect" id="effectSolid" onclick="setEffect('solid')">
          <i class="fas fa-circle"></i>
          Solid Color
        </button>
        <button class="btn effect" id="effectRainbow" onclick="setEffect('rainbow')">
          <i class="fas fa-rainbow"></i>
          Rainbow
        </button>
        <button class="btn effect" id="effectPulse" onclick="setEffect('pulse')">
          <i class="fas fa-heartbeat"></i>
          Pulse
        </button>
        <button class="btn effect" id="effectChase" onclick="setEffect('chase')">
          <i class="fas fa-running"></i>
          Color Chase
        </button>
        <button class="btn effect" id="effectStrobe" onclick="setEffect('strobe')">
          <i class="fas fa-bolt"></i>
          Strobe
        </button>
      </div>
      
      <div class="btn-grid">
        <button class="btn color" id="colorRed" onclick="setColor('#ff0000')">
          <div style="width:30px;height:30px;background:#ff0000;border-radius:50%;"></div>
          Red
        </button>
        <button class="btn color" id="colorGreen" onclick="setColor('#00ff00')">
          <div style="width:30px;height:30px;background:#00ff00;border-radius:50%;"></div>
          Green
        </button>
        <button class="btn color" id="colorBlue" onclick="setColor('#0000ff')">
          <div style="width:30px;height:30px;background:#0000ff;border-radius:50%;"></div>
          Blue
        </button>
        <button class="btn color" id="colorPurple" onclick="setColor('#800080')">
          <div style="width:30px;height:30px;background:#800080;border-radius:50%;"></div>
          Purple
        </button>
        <button class="btn color" id="colorYellow" onclick="setColor('#ffff00')">
          <div style="width:30px;height:30px;background:#ffff00;border-radius:50%;"></div>
          Yellow
        </button>
        <button class="btn color" id="colorWhite" onclick="setColor('#ffffff')">
          <div style="width:30px;height:30px;background:#ffffff;border-radius:50%;"></div>
          White
        </button>
      </div>
    </div>
    
    <button class="logout-btn" onclick="location.href='/logout'">
      <i class="fas fa-sign-out-alt"></i> Logout
    </button>
  </div>
  
  <div class="notification" id="notification">
    <i class="fas fa-check-circle"></i> <span id="notificationText">Settings updated</span>
  </div>
  
  <script>
    // Update UI based on current effect
    function highlightActiveEffect(effect) {
      // Remove active class from all effect buttons
      document.querySelectorAll('.btn.effect').forEach(btn => {
        btn.classList.remove('effect-active');
      });
      
      // Add active class to current effect button
      if (effect) {
        const effectBtn = document.getElementById('effect' + effect.charAt(0).toUpperCase() + effect.slice(1));
        if (effectBtn) effectBtn.classList.add('effect-active');
      }
    }
    
    // Initialize with current effect
    highlightActiveEffect(')=====";
  html += currentEffect;
  html += R"=====(');
    
    // Real-time color updates
    const colorPicker = document.getElementById('colorPicker');
    const colorPreview = document.getElementById('colorPreview');
    const brightnessSlider = document.getElementById('brightness');
    const brightnessValue = document.getElementById('brightnessValue');
    
    colorPicker.addEventListener('input', function() {
      colorPreview.style.backgroundColor = this.value;
      updateRGB(this.value.substring(1), brightnessSlider.value);
    });
    
    brightnessSlider.addEventListener('input', function() {
      brightnessValue.textContent = this.value + '%';
      updateRGB(colorPicker.value.substring(1), this.value);
    });
    
    // Set color from palette
    function setColor(color) {
      colorPicker.value = color;
      colorPreview.style.backgroundColor = color;
      updateRGB(color.substring(1), brightnessSlider.value);
      
      // Highlight active color
      document.querySelectorAll('.btn.color').forEach(btn => {
        btn.classList.remove('active');
      });
      event.target.classList.add('active');
    }
    
    // Update RGB strip
    function updateRGB(color, brightness) {
      fetch('/control?rgb=' + color + '&brightness=' + brightness)
        .then(() => showNotification('Color updated'));
    }
    
    // Set effect
    function setEffect(effect) {
      fetch('/control?effect=' + effect)
        .then(() => {
          showNotification('Effect activated: ' + effect);
          highlightActiveEffect(effect);
        });
    }
    
    // Turn off RGB
    function rgbOff() {
      fetch('/control?rgb=off')
        .then(() => {
          showNotification('RGB lights turned off');
          highlightActiveEffect('');
        });
    }
    
    // Control other devices
    function control(device) {
      fetch('/control?device=' + device)
        .then(() => showNotification(device + ' toggled'))
        .then(() => setTimeout(() => location.reload(), 500));
    }
    
    // Show notification
    function showNotification(text) {
      const notification = document.getElementById('notification');
      const notificationText = document.getElementById('notificationText');
      
      notificationText.textContent = text;
      notification.classList.add('show');
      
      setTimeout(() => {
        notification.classList.remove('show');
      }, 3000);
    }
    
    // Highlight current color
    document.getElementById('color)=====";
  
  // Highlight the current color in the palette
  String colorName = "White";
  if (currentColor == strip.Color(255, 0, 0)) colorName = "Red";
  else if (currentColor == strip.Color(0, 255, 0)) colorName = "Green";
  else if (currentColor == strip.Color(0, 0, 255)) colorName = "Blue";
  else if (currentColor == strip.Color(128, 0, 128)) colorName = "Purple";
  else if (currentColor == strip.Color(255, 255, 0)) colorName = "Yellow";
  
  html += colorName;
  html += R"=====(').classList.add('active');
  </script>
</body>
</html>
)=====";
  
  webServer.send(200, "text/html", html);
}

// Add this above handleControl()
void updateEffects() {
  if (millis() - lastEffectUpdate < 50) return; // Update every 50ms (20fps)
  lastEffectUpdate = millis();
  
  if (currentEffect == "rainbow") {
    // Rainbow effect
    for(int i=0; i<NUMPIXELS; i++) {
      int hue = (effectPosition + i * 256 / NUMPIXELS) % 256;
      uint32_t color = colorHSV_to_RGB(hue / 256.0, 1.0, effectBrightness / 255.0);
      strip.setPixelColor(i, color);
    }
    effectPosition = (effectPosition + 1) % 256;
    strip.show();
  }
  else if (currentEffect == "pulse") {
    // Pulse effect
    float pulse = (exp(sin(millis()/2000.0*PI)) - 0.36787944) * 108.0;
    uint8_t brightness = (uint8_t)(effectBrightness * pulse / 255.0);
    strip.setBrightness(brightness);
    for(int i=0; i<NUMPIXELS; i++) {
      strip.setPixelColor(i, effectColor);
    }
    strip.show();
  }
  else if (currentEffect == "chase") {
    // Color chase effect
    for(int i=0; i<NUMPIXELS; i++) {
      if ((i + effectPosition) % 10 < 5) {
        strip.setPixelColor(i, effectColor);
      } else {
        strip.setPixelColor(i, 0);
      }
    }
    effectPosition = (effectPosition + 1) % 10;
    strip.show();
  }
  else if (currentEffect == "strobe") {
    // Strobe effect
    if (effectPosition == 0) {
      for(int i=0; i<NUMPIXELS; i++) {
        strip.setPixelColor(i, effectColor);
      }
      strip.setBrightness(effectBrightness);
    } else {
      for(int i=0; i<NUMPIXELS; i++) {
        strip.setPixelColor(i, 0);
      }
    }
    effectPosition = (effectPosition + 1) % 4;
    strip.show();
  }
  // For solid color, we don't need to update continuously
}

// Add this new handler above the handleControl function
void handleSetTime() {
  if (!isAuthenticated) {
    webServer.sendHeader("Location", "/login", true);
    webServer.send(302, "text/plain", "");
    return;
  }
  
  if (webServer.hasArg("hours") && webServer.hasArg("minutes") && webServer.hasArg("seconds")) {
    int newHours = webServer.arg("hours").toInt();
    int newMinutes = webServer.arg("minutes").toInt();
    int newSeconds = webServer.arg("seconds").toInt();
    
    // Validate time
    if (newHours >= 0 && newHours <= 23 && 
        newMinutes >= 0 && newMinutes <= 59 && 
        newSeconds >= 0 && newSeconds <= 59) {
        
      hh = newHours;
      mm = newMinutes;
      ss = newSeconds;
      lastTimeUpdate = millis(); // Reset time tracking
      Serial.printf("Time set to: %02d:%02d:%02d\n", hh, mm, ss);
    }
  }
  
  webServer.sendHeader("Location", "/dashboard", true);
  webServer.send(302, "text/plain", "");
}

// --- Screen 1 (Home) Functions ---
void redrawHome() {
  // Clear the screen for a fresh start
  tft.fillScreen(TFT_BLACK);
  tft.setTextSize(1);
  // Draw the header
  drawHeader("Smart Home");

  // Define button dimensions and spacing for a 2x2 grid
  const uint16_t totalWidth = tft.width() - 40; // 20px margin on each side
  const uint16_t gapX = 20; // Horizontal space between buttons
  const uint16_t gapY = 20; // Vertical space between button rows
  
  const uint16_t buttonWidth = (totalWidth - gapX) / 2;
  const uint16_t buttonHeight = 110;
  
  const uint16_t startX = 20;
  const uint16_t startY = 70; // Position below the header

  // --- TOP ROW: Light 1 and Light 2 ---
  btn1.x = startX; 
  btn1.y = startY; 
  btn1.w = buttonWidth; 
  btn1.h = buttonHeight;
  btn1.label = "Gallery"; 
  btn1.colorOn = TFT_ORANGE; 
  btn1.colorOff = TFT_DARKGREY;
  
  btn2.x = startX + buttonWidth + gapX; 
  btn2.y = startY; 
  btn2.w = buttonWidth; 
  btn2.h = buttonHeight;
  btn2.label = "ROOM Light"; 
  btn2.colorOn = TFT_ORANGE; 
  btn2.colorOff = TFT_DARKGREY;

  // --- BOTTOM ROW: Fan and RGB Control ---
  btn3.x = startX; 
  btn3.y = startY + buttonHeight + gapY; 
  btn3.w = buttonWidth; 
  btn3.h = buttonHeight;
  btn3.label = "Fan"; 
  btn3.colorOn = TFT_GREEN; 
  btn3.colorOff = TFT_DARKGREY;
  
  btnRGB.x = startX + buttonWidth + gapX; 
  btnRGB.y = startY + buttonHeight + gapY; 
  btnRGB.w = buttonWidth; 
  btnRGB.h = buttonHeight;
  btnRGB.label = "RGB"; 
  btnRGB.colorOn = TFT_PURPLE; 
  btnRGB.colorOff = TFT_NAVY;

  // Draw the buttons to the screen
  drawButton(btn1);
  drawButton(btn2);
  drawButton(btn3);
  drawButton(btnRGB);
  
  // Ensure the physical outputs match the button states
  applyOutputs();
}

void handleHomeTouch(uint16_t tx, uint16_t ty) {
  if (pointInButton(btn1, tx, ty)) {
    btn1.state = !btn1.state;
    applyOutputs();
    drawButton(btn1);
  } else if (pointInButton(btn2, tx, ty)) {
    btn2.state = !btn2.state;
    applyOutputs();
    drawButton(btn2);
  } else if (pointInButton(btn3, tx, ty)) {
    btn3.state = !btn3.state;
    applyOutputs();
    drawButton(btn3);
  } else if (pointInButton(btnRGB, tx, ty)) {
    screen = 1;
    redrawRGB();
  }
}

// Helper to convert HSV to RGB
uint32_t colorHSV_to_RGB(float h, float s, float v) {
    float r = 0.0f, g = 0.0f, b = 0.0f;

    if (s == 0.0f) {
        r = v;
        g = v;
        b = v;
    } else {
        int i = (int)(h * 6.0f);
        float f = (h * 6.0f) - i;
        float p = v * (1.0f - s);
        float q = v * (1.0f - f * s);
        float t = v * (1.0f - (1.0f - f) * s);
        
        switch(i % 6) {
            case 0: r = v; g = t; b = p; break;
            case 1: r = q; g = v; b = p; break;
            case 2: r = p; g = v; b = t; break;
            case 3: r = p; g = q; b = v; break;
            case 4: r = t; g = p; b = v; break;
            case 5: r = v; g = p; b = q; break;
        }
    }
    
    uint32_t red   = (uint32_t)(r * 255.0f);
    uint32_t green = (uint32_t)(g * 255.0f);
    uint32_t blue  = (uint32_t)(b * 255.0f);
    
    return (red << 16) | (green << 8) | blue;
}

// A macro to extract RGB components from a 24-bit color
#define getR(color) (uint8_t)((color >> 16) & 0xFF)
#define getG(color) (uint8_t)((color >> 8) & 0xFF)
#define getB(color) (uint8_t)(color & 0xFF)

// --- Screen 2 (RGB) Functions ---
void redrawRGB() {
  tft.fillScreen(TFT_BLACK);
  drawHeader("RGB Control");
  
  // Draw the color picker and brightness slider first.
  drawColorPicker();
  drawBrightnessSlider();
  
  // Define and draw buttons
  btnBack.w = 70; 
  btnBack.h = 40;
  btnBack.x = 20;
  btnBack.y = tft.height() - btnBack.h - 10;
  btnBack.label = "Back";
  btnBack.colorOn = TFT_RED; 
  drawSimpleButton(btnBack);

  btnOff.w = 70;
  btnOff.h = 40;
  btnOff.x = tft.width() - btnOff.w - 20;
  btnOff.y = tft.height() - btnOff.h - 10;
  btnOff.label = "Off";
  btnOff.colorOn = TFT_DARKGREY;
  drawSimpleButton(btnOff);
}

void handleRGBTouch(uint16_t tx, uint16_t ty) {
  if (pointInButton(btnBack, tx, ty)) {
    screen = 0;
    redrawHome();
  } 
  else if (pointInButton(btnOff, tx, ty)) {
    setPixelColor(0);
    setPixelBrightness(0);
  }
  // Color wheel parameters
  int centerX = tft.width() / 2;
  int centerY = 150;
  int radius = 100;
  
  // Check for touch on the color wheel
  int dx = tx - centerX;
  int dy = ty - centerY;
  float dist = sqrt(dx * dx + dy * dy);
  
  if (dist <= radius) {
    float angle = atan2(dy, dx) * 180.0 / PI;
    if (angle < 0) angle += 360;
    
    float s = 1.0;
    float v = (float)currentBrightness / 255.0;
    
    currentColor = colorHSV_to_RGB(angle / 360.0, s, v);
    setPixelColor(currentColor);
    drawColorPicker();
  }
  // Check for touch on brightness slider
  else if (tx > sliderX && tx < sliderX + sliderW && ty > sliderY && ty < sliderY + sliderH) {
    uint8_t brightness = map(tx, sliderX, sliderX + sliderW, 0, 255);
    setPixelBrightness(brightness);
    setPixelColor(currentColor);
    drawColorPicker();
  }
}

void drawSimpleButton(const Button &b) {
  uint16_t fill = b.colorOn;
  tft.fillRoundRect(b.x, b.y, b.w, b.h, 12, fill);
  tft.drawRoundRect(b.x, b.y, b.w, b.h, 12, TFT_WHITE);

  tft.setFreeFont(FF18);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, fill);
  int16_t labelX = b.x + b.w/2;
  int16_t labelY = b.y + b.h/2;
  tft.drawString(b.label, labelX, labelY);
}

void drawColorPicker() {
    tft.fillScreen(TFT_BLACK);
    drawHeader("RGB Control");
    
  btnBack.w = 70; 
  btnBack.h = 40;
  btnBack.x = 20;
  btnBack.y = tft.height() - btnBack.h - 10;
  btnBack.label = "Back";
  btnBack.colorOn = TFT_RED; 
  drawSimpleButton(btnBack);

  btnOff.w = 70;
  btnOff.h = 40;
  btnOff.x = tft.width() - btnOff.w - 20;
  btnOff.y = tft.height() - btnOff.h - 10;
  btnOff.label = "Off";
  btnOff.colorOn = TFT_DARKGREY;
  drawSimpleButton(btnOff);
  
  int centerX = tft.width() / 2;
  int centerY = 150;
  int radius = 100;
  int wheelInnerRadius = 60;

  for (int i = 0; i < 360; i++) {
    float hue = (float)i;
    uint32_t rgb = colorHSV_to_RGB(hue / 360.0, 1.0, 1.0);
    uint16_t color565 = tft.color565(getR(rgb), getG(rgb), getB(rgb));
    
    for (int r = wheelInnerRadius; r <= radius; r++) {
      float rad = radians(i);
      int x = centerX + r * cos(rad);
      int y = centerY + r * sin(rad);
      tft.drawPixel(x, y, color565);
    }
  }
  
  tft.fillCircle(centerX, centerY, wheelInnerRadius - 5, 
                tft.color565(getR(currentColor), getG(currentColor), getB(currentColor)));
  tft.drawCircle(centerX, centerY, wheelInnerRadius - 5, TFT_WHITE);
  
  tft.setFreeFont(FF18);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Brightness", centerX, 260);
  
  drawBrightnessSlider();
}

void drawBrightnessSlider() {
  tft.fillRect(sliderX, sliderY, sliderW, sliderH, TFT_DARKGREY);
  int handleX = map(currentBrightness, 0, 255, sliderX, sliderX + sliderW - 20);
  tft.fillRect(handleX, sliderY, 20, sliderH, TFT_WHITE);
}


void handleControl() {
  if (!isAuthenticated) {
    webServer.sendHeader("Location", "/login", true);
    webServer.send(302, "text/plain", "");
    return;
  }
  
  String device = webServer.arg("device");
  String rgb = webServer.arg("rgb");
  String brightness = webServer.arg("brightness");
  String effect = webServer.arg("effect");

  if (device == "light1") {
    btn1.state = !btn1.state;
    applyOutputs();
    updateTftHome = true;
    Serial.println("Toggled Gallery Light");
  } 
  else if (device == "light2") {
    btn2.state = !btn2.state;
    applyOutputs();
    updateTftHome = true;
    Serial.println("Toggled Room Light");
  } 
  else if (device == "fan") {
    btn3.state = !btn3.state;
    applyOutputs();
    updateTftHome = true;
    Serial.println("Toggled Fan");
  } 
  else if (rgb == "off") {
    setPixelColor(0);
    setPixelBrightness(0);
    currentEffect = "off";
    Serial.println("RGB Strip turned off");
  } 
  else if (rgb.length() > 0 && brightness.length() > 0) {
    long color = strtol(rgb.c_str(), NULL, 16);
    uint8_t r = (color >> 16) & 0xFF;
    uint8_t g = (color >> 8) & 0xFF;
    uint8_t b = color & 0xFF;
    currentColor = strip.Color(r, g, b);
    currentBrightness = brightness.toInt();
    
    // For solid color effect
    if (currentEffect == "solid" || currentEffect == "off") {
      setPixelColor(currentColor);
      setPixelBrightness(currentBrightness);
    }
    
    // Save for effects
    effectColor = currentColor;
    effectBrightness = currentBrightness;
    
    Serial.printf("Set RGB: #%s, Brightness: %d\n", rgb.c_str(), currentBrightness);
  }
  else if (effect.length() > 0) {
    currentEffect = effect;
    
    if (effect == "solid") {
      // Apply the current color immediately
      setPixelColor(effectColor);
      setPixelBrightness(effectBrightness);
    }
    Serial.printf("Effect changed: %s\n", effect.c_str());
  }

  webServer.sendHeader("Location", "/dashboard");
  webServer.send(302, "text/plain", "Redirecting...");
}

// Update setPixelColor to handle effect state
void setPixelColor(uint32_t color) {
  currentColor = color;
  effectColor = color; // Also update effect color
  for(int i=0; i<NUMPIXELS; i++) {
    strip.setPixelColor(i, getR(currentColor), getG(currentColor), getB(currentColor));
  }
  strip.show();
}

void setPixelBrightness(uint8_t brightness) {
  currentBrightness = brightness;
  effectBrightness = brightness; // Also update effect brightness
  strip.setBrightness(currentBrightness);
  strip.show();
}

void setupPins() {
  pinMode(LIGHT1_PIN, OUTPUT); digitalWrite(LIGHT1_PIN, HIGH);
  pinMode(LIGHT2_PIN, OUTPUT); digitalWrite(LIGHT2_PIN, HIGH);
  pinMode(FAN_PIN,    OUTPUT); digitalWrite(FAN_PIN, HIGH);
  pinMode(BACKLIGHT_PIN, OUTPUT); digitalWrite(BACKLIGHT_PIN, HIGH);
}

void applyOutputs() {
  digitalWrite(LIGHT1_PIN, btn1.state ? LOW : HIGH);
  digitalWrite(LIGHT2_PIN, btn2.state ? LOW : HIGH);
  digitalWrite(FAN_PIN,    btn3.state ? LOW : HIGH);
}

void drawHeader(const char* title) {
  tft.fillRect(0, 0, tft.width(), 48, TFT_NAVY);
  tft.setFreeFont(FF20);
  tft.setTextColor(TFT_WHITE, TFT_NAVY);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(title, tft.width()/2, 20);
}

void drawButton(const Button &b) {
  uint16_t fill = b.state ? b.colorOn : b.colorOff;
  tft.fillRoundRect(b.x, b.y, b.w, b.h, 12, fill);
  tft.drawRoundRect(b.x, b.y, b.w, b.h, 12, TFT_WHITE);

  tft.setFreeFont(FF18);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, fill);
  int16_t labelX = b.x + b.w/2;
  int16_t labelY = b.y + b.h/2 - 12;
  tft.drawString(b.label, labelX, labelY);

  tft.setFreeFont(FF12);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_BLACK, fill);
  int16_t stateY = b.y + b.h - 26;
  tft.drawString(b.state ? "ON" : "OFF", b.x + b.w/2, stateY);
}

bool pointInButton(const Button &b, uint16_t px, uint16_t py) {
  return (px >= b.x && px <= b.x + b.w && py >= b.y && py <= b.y + b.h);
}

void touch_calibrate()
{
  uint16_t calData[5];
  uint8_t calDataOK = 0;

  if (!LittleFS.begin()) {
    Serial.println("LittleFS not mounted - formatting");
    LittleFS.format();
    LittleFS.begin();
  }

  if (LittleFS.exists(CALIBRATION_FILE)) {
    if (REPEAT_CAL) {
      LittleFS.remove(CALIBRATION_FILE);
    } else {
      File f = LittleFS.open(CALIBRATION_FILE, "r");
      if (f) {
        if (f.readBytes((char *)calData, 14) == 14) calDataOK = 1;
        f.close();
      }
    }
  }

  if (calDataOK && !REPEAT_CAL) {
    tft.setTouch(calData);
    Serial.println("Loaded touch calibration");
  } else {
    tft.fillScreen(TFT_BLACK);
    tft.setFreeFont(FF12);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString("Touch corners as indicated", 10, 10);
    tft.calibrateTouch(calData, TFT_MAGENTA, TFT_BLACK, 15);
    tft.drawString("Calibration complete!", 10, 200);
    File f = LittleFS.open(CALIBRATION_FILE, "w");
    if (f) {
      f.write((const unsigned char *)calData, 14);
      f.close();
      Serial.println("Saved calibration");
    }
    delay(800);
  }
}



// Helper function to get initial time from compile time
static uint8_t conv2d(const char* p) {
  uint8_t v = 0;
  if ('0' <= *p && *p <= '9')
    v = *p - '0';
  return 10 * v + *++p - '0';
}

void handleClockTouch(uint16_t tx, uint16_t ty) {
  screen = 0;
  redrawHome();
  lastTouchTime = millis();
}