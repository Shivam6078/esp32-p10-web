/*
 * Modified version of the rainbow2.ino sketch that adds WiFi and
 * HTTP web server functionality. This version retains all of the
 * original scrolling and display features, but exposes a simple
 * REST‑like API so that a remote web page can update the text,
 * colors, fonts and other settings over WiFi.
 *
 * To use this sketch you must define your WiFi credentials in the
 * WIFI_SSID and WIFI_PASSWORD constants below. Once the ESP32
 * connects to your network it will report its IP address on the
 * serial monitor. Point your browser at http://<ip>/status to
 * verify the server is running. See the accompanying website in
 * this project for a front‑end that interacts with these API
 * endpoints.
 */

#include <Arduino.h>
#include <Preferences.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include "FreeSans6pt7b.h"
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSans12pt7b.h>
#include <Fonts/FreeSerif9pt7b.h>
#include <Fonts/FreeSerif12pt7b.h>
#include <Fonts/FreeMono9pt7b.h>
#include <Fonts/FreeMono12pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <math.h>

#include <WiFi.h>
#include <WebServer.h>

// ======== WiFi configuration ========
// Replace these with your own network credentials. Leave them as empty
// strings if you want to run the ESP32 as an access point instead of
// connecting to an existing WiFi network. If both are empty the
// device will create its own AP with SSID "LEDMatrixAP" and password
// "password123".
const char* WIFI_SSID = "YOUR_SSID";
const char* WIFI_PASSWORD = "YOUR_PASSWORD";

// HTTP server on port 80
WebServer server(80);

#define PANEL_WIDTH 96
#define PANEL_HEIGHT 16
#define NUM_PANELS 1
#define TOTAL_WIDTH (PANEL_WIDTH * NUM_PANELS)

// HUB75 pin mapping
#define R1_PIN 25
#define G1_PIN 26
#define B1_PIN 14
#define R2_PIN 27
#define G2_PIN 12
#define B2_PIN 13
#define A_PIN 23
#define B_PIN 19
#define C_PIN 5
#define LAT_PIN 4
#define OE_PIN 15
#define CLK_PIN 33

MatrixPanel_I2S_DMA* display;
HUB75_I2S_CFG mxconfig(TOTAL_WIDTH, PANEL_HEIGHT, NUM_PANELS);

Preferences prefs;

// Variables stored in Preferences
String text = "HELLO WORLD!";
bool scroll = true;
uint8_t scrollSpeed = 50;
uint8_t brightness = 100;
uint16_t textColor = 0xFFFF;
bool rainbowMode = false;
uint8_t rainbowHue = 0;
int currentFontIndex = 0;
int currentSizeIndex = 1;

int16_t textX = 0, textMinX = 0;

// Font list with multiple sizes
const struct {
  const GFXfont* sizes[3];
  const char* name;
} fontList[] = {
  {{&FreeSans6pt7b, &FreeSans9pt7b, &FreeSans12pt7b}, "FreeSans"},
  {{nullptr, &FreeSerif9pt7b, &FreeSerif12pt7b}, "FreeSerif"},
  {{nullptr, &FreeMono9pt7b, &FreeMono12pt7b}, "FreeMono"},
  {{nullptr, &FreeSansBold9pt7b, &FreeSansBold9pt7b}, "FreeSansBold"},
};
const int NUM_FONTS = sizeof(fontList) / sizeof(fontList[0]);

// ---------------------- Display helper functions ----------------------

void updateTextBounds() {
  int16_t x1, y1; uint16_t w, h;
  display->getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
  textMinX = -w;
  textX = display->width();
}

void drawStatic() {
  display->fillScreen(0);
  int16_t x1, y1; uint16_t w, h;
  display->getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
  int16_t x = 2;
  int16_t y = (PANEL_HEIGHT - h) / 2 - y1;
  if (y < 0) y = 0;
  display->setCursor(x, y);
  display->setTextColor(rainbowMode ? 0 : textColor);
  display->print(text);
}

// ---------------------- EEPROM-style Save / Load ----------------------

void saveSettings() {
  prefs.begin("matrix", false);
  prefs.putString("text", text);
  prefs.putBool("scroll", scroll);
  prefs.putUChar("speed", scrollSpeed);
  prefs.putUChar("bright", brightness);
  prefs.putUShort("color", textColor);
  prefs.putUChar("fontIdx", currentFontIndex);
  prefs.putUChar("sizeIdx", currentSizeIndex);
  prefs.putBool("rainbow", rainbowMode);
  prefs.end();
  Serial.println(F("✅ Settings saved successfully."));
}

void loadSettings() {
  prefs.begin("matrix", true);
  text = prefs.getString("text", "HELLO WORLD!");
  scroll = prefs.getBool("scroll", true);
  scrollSpeed = prefs.getUChar("speed", 50);
  brightness = prefs.getUChar("bright", 100);
  textColor = prefs.getUShort("color", 0xFFFF);
  currentFontIndex = prefs.getUChar("fontIdx", 0);
  currentSizeIndex = prefs.getUChar("sizeIdx", 1);
  rainbowMode = prefs.getBool("rainbow", false);
  prefs.end();
  Serial.println(F("🔁 Settings loaded from memory."));
}

// ---------------------- HTTP API helpers ----------------------

/**
 * Convert a hexadecimal RGB string (e.g. "ff00aa") into a 565 color value.
 * Returns white (0xFFFF) on error. The string should contain exactly six
 * hexadecimal characters. Case is ignored.
 */
uint16_t parseHexColor(const String& hex) {
  if (hex.length() != 6) return 0xFFFF;
  uint32_t number = strtoul(hex.c_str(), nullptr, 16);
  uint8_t r = (number >> 16) & 0xFF;
  uint8_t g = (number >> 8) & 0xFF;
  uint8_t b = number & 0xFF;
  return display->color565(r, g, b);
}

/**
 * Parse a color string. Accepts either a hex RGB value (with or without
 * leading '#') or one of a few predefined names. Returns the 565 color.
 */
uint16_t parseColor(const String& value) {
  String c = value;
  c.toLowerCase();
  if (c.startsWith("#")) c = c.substring(1);
  if (c.length() == 6) {
    return parseHexColor(c);
  }
  if (c == "red") return display->color565(255, 0, 0);
  if (c == "green") return display->color565(0, 255, 0);
  if (c == "blue") return display->color565(0, 0, 255);
  if (c == "white") return display->color565(255, 255, 255);
  if (c == "black") return display->color565(0, 0, 0);
  if (c == "yellow") return display->color565(255, 255, 0);
  if (c == "cyan") return display->color565(0, 255, 255);
  if (c == "magenta") return display->color565(255, 0, 255);
  if (c == "orange") return display->color565(255, 165, 0);
  if (c == "purple") return display->color565(128, 0, 128);
  if (c == "pink") return display->color565(255, 192, 203);
  // Fallback: try parsing as 3‑digit shorthand (e.g. "f0a")
  if (c.length() == 3) {
    char buf[7];
    buf[0] = c[0]; buf[1] = c[0];
    buf[2] = c[1]; buf[3] = c[1];
    buf[4] = c[2]; buf[5] = c[2];
    buf[6] = '\0';
    return parseHexColor(String(buf));
  }
  return 0xFFFF;
}

// API handlers
void handleStatus() {
  String json = "{";
  json += "\"text\":\"" + text + "\",";
  json += "\"scroll\":" + String(scroll ? "true" : "false") + ",";
  json += "\"scrollSpeed\":" + String(scrollSpeed) + ",";
  json += "\"brightness\":" + String(brightness) + ",";
  json += "\"color\":" + String(textColor) + ",";
  json += "\"fontIndex\":" + String(currentFontIndex) + ",";
  json += "\"sizeIndex\":" + String(currentSizeIndex) + ",";
  json += "\"rainbow\":" + String(rainbowMode ? "true" : "false");
  json += "}";
  server.send(200, "application/json", json);
}

void handleSetText() {
  if (!server.hasArg("text")) {
    server.send(400, "text/plain", "Missing text parameter");
    return;
  }
  text = server.arg("text");
  updateTextBounds();
  server.send(200, "text/plain", "Updated text");
}

void handleScroll() {
  if (!server.hasArg("value")) {
    server.send(400, "text/plain", "Missing value parameter");
    return;
  }
  int v = server.arg("value").toInt();
  scroll = (v != 0);
  server.send(200, "text/plain", scroll ? "Scroll enabled" : "Scroll disabled");
}

void handleSpeed() {
  if (!server.hasArg("value")) {
    server.send(400, "text/plain", "Missing value parameter");
    return;
  }
  int v = server.arg("value").toInt();
  scrollSpeed = constrain(v, 1, 100);
  server.send(200, "text/plain", "Scroll speed set");
}

void handleBrightness() {
  if (!server.hasArg("value")) {
    server.send(400, "text/plain", "Missing value parameter");
    return;
  }
  int v = server.arg("value").toInt();
  brightness = constrain(v, 0, 100);
  display->setBrightness8(brightness * 2.55);
  server.send(200, "text/plain", "Brightness set");
}

void handleColor() {
  if (!server.hasArg("value")) {
    server.send(400, "text/plain", "Missing value parameter");
    return;
  }
  String val = server.arg("value");
  textColor = parseColor(val);
  server.send(200, "text/plain", "Color set");
}

void handleFont() {
  if (!server.hasArg("value")) {
    server.send(400, "text/plain", "Missing value parameter");
    return;
  }
  int idx = server.arg("value").toInt();
  if (idx >= 0 && idx < NUM_FONTS && fontList[idx].sizes[currentSizeIndex]) {
    currentFontIndex = idx;
    display->setFont(fontList[idx].sizes[currentSizeIndex]);
    updateTextBounds();
    server.send(200, "text/plain", "Font set");
  } else {
    server.send(400, "text/plain", "Invalid font index");
  }
}

void handleSize() {
  if (!server.hasArg("value")) {
    server.send(400, "text/plain", "Missing value parameter");
    return;
  }
  int s = server.arg("value").toInt();
  int si = (s == 6) ? 0 : (s == 9) ? 1 : (s == 12) ? 2 : -1;
  if (si >= 0 && fontList[currentFontIndex].sizes[si]) {
    currentSizeIndex = si;
    display->setFont(fontList[currentFontIndex].sizes[si]);
    updateTextBounds();
    server.send(200, "text/plain", "Size set");
  } else {
    server.send(400, "text/plain", "Invalid size");
  }
}

void handleRainbow() {
  if (!server.hasArg("value")) {
    server.send(400, "text/plain", "Missing value parameter");
    return;
  }
  int v = server.arg("value").toInt();
  rainbowMode = (v != 0);
  server.send(200, "text/plain", rainbowMode ? "Rainbow mode enabled" : "Rainbow mode disabled");
}

void handleSave() {
  saveSettings();
  server.send(200, "text/plain", "Settings saved");
}

void handleReset() {
  prefs.begin("matrix", false);
  prefs.clear();
  prefs.end();
  server.send(200, "text/plain", "Resetting");
  delay(1000);
  ESP.restart();
}

// ---------------------- Setup ----------------------

void setup() {
  Serial.begin(115200);
  loadSettings();

  // configure matrix pins
  mxconfig.gpio.r1 = R1_PIN; mxconfig.gpio.g1 = G1_PIN; mxconfig.gpio.b1 = B1_PIN;
  mxconfig.gpio.r2 = R2_PIN; mxconfig.gpio.g2 = G2_PIN; mxconfig.gpio.b2 = B2_PIN;
  mxconfig.gpio.a = A_PIN; mxconfig.gpio.b = B_PIN; mxconfig.gpio.c = C_PIN;
  mxconfig.gpio.lat = LAT_PIN; mxconfig.gpio.oe = OE_PIN; mxconfig.gpio.clk = CLK_PIN;

  display = new MatrixPanel_I2S_DMA(mxconfig);
  display->begin();
  display->setTextWrap(false);
  display->setBrightness8(brightness * 2.55);
  display->setFont(fontList[currentFontIndex].sizes[currentSizeIndex]);
  updateTextBounds();

  // connect to WiFi or create access point
  if (strlen(WIFI_SSID) > 0) {
    Serial.print("Connecting to WiFi...");
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    unsigned long startTime = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startTime < 15000) {
      delay(500);
      Serial.print('.');
    }
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println();
      Serial.print("Connected. IP address: ");
      Serial.println(WiFi.localIP());
    } else {
      Serial.println();
      Serial.println("Failed to connect to WiFi. Starting AP mode...");
      WiFi.mode(WIFI_AP);
      WiFi.softAP("LEDMatrixAP", "password123");
      Serial.print("Access point IP: ");
      Serial.println(WiFi.softAPIP());
    }
  } else {
    // no credentials provided – start in AP mode
    WiFi.mode(WIFI_AP);
    WiFi.softAP("LEDMatrixAP", "password123");
    Serial.print("Access point IP: ");
    Serial.println(WiFi.softAPIP());
  }

  // configure HTTP routes
  server.on("/status", HTTP_GET, handleStatus);
  server.on("/setText", HTTP_GET, handleSetText);
  server.on("/scroll", HTTP_GET, handleScroll);
  server.on("/speed", HTTP_GET, handleSpeed);
  server.on("/brightness", HTTP_GET, handleBrightness);
  server.on("/color", HTTP_GET, handleColor);
  server.on("/font", HTTP_GET, handleFont);
  server.on("/size", HTTP_GET, handleSize);
  server.on("/rainbow", HTTP_GET, handleRainbow);
  server.on("/save", HTTP_GET, handleSave);
  server.on("/reset", HTTP_GET, handleReset);
  server.begin();
  Serial.println("HTTP server started");

  if (!scroll) drawStatic();
}

// ---------------------- Main Loop ----------------------

void loop() {
  // handle any pending HTTP requests
  server.handleClient();

  display->clearScreen();
  int16_t x1, y1; uint16_t w, h;
  display->getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
  int16_t y = (PANEL_HEIGHT - h) / 2 - y1;
  if (y < 0) y = 0;

  if (scroll) {
    if (rainbowMode) {
      display->setCursor(textX, y);
      for (int i = 0; i < text.length(); i++) {
        uint8_t r = (sin((i + rainbowHue) * 0.3) + 1) * 127;
        uint8_t g = (sin((i + rainbowHue + 2) * 0.3) + 1) * 127;
        uint8_t b = (sin((i + rainbowHue + 4) * 0.3) + 1) * 127;
        display->setTextColor(display->color565(r, g, b));
        display->print(text[i]);
      }
      textX--;
      rainbowHue++;
      if (textX < textMinX) textX = display->width();
    } else {
      display->setCursor(textX--, y);
      display->setTextColor(textColor);
      display->print(text);
      if (textX < textMinX) textX = display->width();
    }
    delay(110 - scrollSpeed);
  } else {
    drawStatic();
    delay(50);
  }
}