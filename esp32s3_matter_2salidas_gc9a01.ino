#include <Arduino.h>
#include <Matter.h>
#include <Preferences.h>
#if !CONFIG_ENABLE_CHIPOBLE
#include <WiFi.h>
#endif

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>

// --------------------------
// User configuration
// --------------------------
#if !CONFIG_ENABLE_CHIPOBLE
const char *ssid = "TU_SSID";
const char *password = "TU_PASSWORD";
#endif

// Display wiring (GC9A01 - 240x240)
static const int PIN_MOSI = 11;
static const int PIN_SCLK = 12;
static const int PIN_CS_TFT = 10;
static const int PIN_DC_TFT = 9;
static const int PIN_RST_TFT = 14;

// Matter-controlled outputs (change if needed)
static const uint8_t OUT1_PIN = 5;
static const uint8_t OUT2_PIN = 6;

// --------------------------
// Global objects
// --------------------------
Adafruit_GC9A01A tft(PIN_CS_TFT, PIN_DC_TFT, PIN_RST_TFT);

MatterOnOffLight Light1;
MatterOnOffLight Light2;

Preferences matterPref;
const char *PREF_NAMESPACE = "matter2out";
const char *PREF_OUT1 = "out1";
const char *PREF_OUT2 = "out2";

bool out1State = false;
bool out2State = false;
bool commissioningInfoPrinted = false;

// --------------------------
// Display helpers
// --------------------------
void drawUI() {
  tft.fillScreen(GC9A01A_BLACK);

  tft.setTextColor(GC9A01A_CYAN);
  tft.setTextSize(2);
  tft.setCursor(36, 18);
  tft.print("ESP32-S3 Matter");

  tft.drawCircle(120, 120, 110, GC9A01A_DARKGREY);

  tft.setTextSize(2);
  tft.setTextColor(GC9A01A_WHITE);
  tft.setCursor(22, 78);
  tft.print("Salida 1:");

  tft.setCursor(22, 138);
  tft.print("Salida 2:");
}

void drawStateLine(uint8_t line, bool state) {
  int y = (line == 1) ? 100 : 160;
  uint16_t color = state ? GC9A01A_GREEN : GC9A01A_RED;

  tft.fillRect(150, y - 4, 70, 26, GC9A01A_BLACK);
  tft.setTextSize(2);
  tft.setTextColor(color);
  tft.setCursor(150, y);
  tft.print(state ? "ON " : "OFF");
}

void refreshStatesOnDisplay() {
  drawStateLine(1, out1State);
  drawStateLine(2, out2State);
}

// --------------------------
// Matter callbacks
// --------------------------
bool setOutput1(bool state) {
  out1State = state;
  digitalWrite(OUT1_PIN, state ? HIGH : LOW);
  matterPref.putBool(PREF_OUT1, out1State);
  refreshStatesOnDisplay();

  Serial.printf("Output 1 changed to: %s\r\n", state ? "ON" : "OFF");
  return true;
}

bool setOutput2(bool state) {
  out2State = state;
  digitalWrite(OUT2_PIN, state ? HIGH : LOW);
  matterPref.putBool(PREF_OUT2, out2State);
  refreshStatesOnDisplay();

  Serial.printf("Output 2 changed to: %s\r\n", state ? "ON" : "OFF");
  return true;
}

void printCommissioningInfo() {
  Serial.println();
  Serial.println("Matter node not commissioned.");
  Serial.println("Use Alexa app to add a Matter device.");
  Serial.printf("Manual pairing code: %s\r\n", Matter.getManualPairingCode().c_str());
  Serial.printf("QR code URL: %s\r\n", Matter.getOnboardingQRCodeUrl().c_str());
  Serial.println();

  tft.fillRect(8, 196, 224, 36, GC9A01A_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(GC9A01A_YELLOW);
  tft.setCursor(10, 198);
  tft.print("Comisionar en Alexa app");
  tft.setCursor(10, 212);
  tft.print("Code: ");
  tft.print(Matter.getManualPairingCode().c_str());
}

void setup() {
  Serial.begin(115200);
  delay(800);

  pinMode(OUT1_PIN, OUTPUT);
  pinMode(OUT2_PIN, OUTPUT);

  matterPref.begin(PREF_NAMESPACE, false);
  out1State = matterPref.getBool(PREF_OUT1, false);
  out2State = matterPref.getBool(PREF_OUT2, false);

  digitalWrite(OUT1_PIN, out1State ? HIGH : LOW);
  digitalWrite(OUT2_PIN, out2State ? HIGH : LOW);

  SPI.begin(PIN_SCLK, -1, PIN_MOSI, PIN_CS_TFT);
  tft.begin();
  tft.setRotation(0);
  drawUI();
  refreshStatesOnDisplay();

#if !CONFIG_ENABLE_CHIPOBLE
  WiFi.begin(ssid, password);
  Serial.print("Connecting WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print('.');
  }
  Serial.println();
  Serial.print("WiFi connected, IP: ");
  Serial.println(WiFi.localIP());
#endif

  // Create two Matter endpoints (two accessories in Alexa as lights/switches)
  Light1.begin(out1State);
  Light2.begin(out2State);

  Light1.onChangeOnOff(setOutput1);
  Light2.onChangeOnOff(setOutput2);

  // Start Matter stack after endpoints are initialized
  Matter.begin();

  if (Matter.isDeviceCommissioned()) {
    Serial.println("Matter commissioned. Restoring accessory states.");
    Light1.updateAccessory();
    Light2.updateAccessory();
    commissioningInfoPrinted = true;

    tft.fillRect(8, 196, 224, 36, GC9A01A_BLACK);
    tft.setTextSize(1);
    tft.setTextColor(GC9A01A_GREEN);
    tft.setCursor(10, 205);
    tft.print("Matter listo y comisionado");
  }
}

void loop() {
  if (!Matter.isDeviceCommissioned() && !commissioningInfoPrinted) {
    printCommissioningInfo();
    commissioningInfoPrinted = true;
  }

  if (Matter.isDeviceCommissioned() && commissioningInfoPrinted) {
    // Keep display footer in commissioned state if it was previously showing pairing data
    tft.fillRect(8, 196, 224, 36, GC9A01A_BLACK);
    tft.setTextSize(1);
    tft.setTextColor(GC9A01A_GREEN);
    tft.setCursor(10, 205);
    tft.print("Matter listo y comisionado");
    commissioningInfoPrinted = false;
  }

  delay(100);
}
