#include <Arduino.h>
#include <Matter.h>
#include <Preferences.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>

// --------------------------
// Display wiring (GC9A01 - 240x240)
// --------------------------
static const int PIN_MOSI = 11;
static const int PIN_SCLK = 12;
static const int PIN_CS_TFT = 10;
static const int PIN_DC_TFT = 9;
static const int PIN_RST_TFT = 14;

// --------------------------
// Network / portal
// --------------------------
static const char *AP_SSID = "ESP32_Matter";
static const IPAddress AP_IP(192, 168, 4, 1);
static const IPAddress AP_GW(192, 168, 4, 1);
static const IPAddress AP_MASK(255, 255, 255, 0);

// --------------------------
// Storage
// --------------------------
static const char *PREF_NAMESPACE = "matter2out";
static const char *KEY_WIFI_SSID = "wifiSsid";
static const char *KEY_WIFI_PASS = "wifiPass";
static const char *KEY_OUT1_PIN = "out1Pin";
static const char *KEY_OUT2_PIN = "out2Pin";
static const char *KEY_OUT1_POL = "out1Pol";
static const char *KEY_OUT2_POL = "out2Pol";
static const char *KEY_OUT1_BOOT = "out1Boot";
static const char *KEY_OUT2_BOOT = "out2Boot";
static const char *KEY_OUT1_STATE = "out1State";
static const char *KEY_OUT2_STATE = "out2State";

enum BootMode : uint8_t {
  BOOT_RESTORE = 0,
  BOOT_FORCE_OFF = 1,
  BOOT_FORCE_ON = 2,
};

struct AppConfig {
  String wifiSsid;
  String wifiPass;
  uint8_t out1Pin;
  uint8_t out2Pin;
  bool out1ActiveHigh;
  bool out2ActiveHigh;
  BootMode out1BootMode;
  BootMode out2BootMode;
};

// --------------------------
// Global objects
// --------------------------
Adafruit_GC9A01A tft(PIN_CS_TFT, PIN_DC_TFT, PIN_RST_TFT);
DNSServer dnsServer;
WebServer server(80);
Preferences matterPref;
MatterOnOffLight Light1;
MatterOnOffLight Light2;

AppConfig config;
bool out1State = false;
bool out2State = false;
bool portalMode = false;
bool commissioningInfoPrinted = false;

// --------------------------
// Helpers
// --------------------------
String htmlEscape(const String &value) {
  String escaped;
  escaped.reserve(value.length() + 16);
  for (size_t i = 0; i < value.length(); ++i) {
    char c = value[i];
    switch (c) {
      case '&': escaped += "&amp;"; break;
      case '<': escaped += "&lt;"; break;
      case '>': escaped += "&gt;"; break;
      case '"': escaped += "&quot;"; break;
      default: escaped += c; break;
    }
  }
  return escaped;
}

bool readBoolPref(const char *key, bool defaultValue) {
  return matterPref.getBool(key, defaultValue);
}

BootMode readBootModePref(const char *key, BootMode defaultValue) {
  return static_cast<BootMode>(matterPref.getUChar(key, static_cast<uint8_t>(defaultValue)));
}

void writeConfigToPreferences() {
  matterPref.putString(KEY_WIFI_SSID, config.wifiSsid);
  matterPref.putString(KEY_WIFI_PASS, config.wifiPass);
  matterPref.putUChar(KEY_OUT1_PIN, config.out1Pin);
  matterPref.putUChar(KEY_OUT2_PIN, config.out2Pin);
  matterPref.putBool(KEY_OUT1_POL, config.out1ActiveHigh);
  matterPref.putBool(KEY_OUT2_POL, config.out2ActiveHigh);
  matterPref.putUChar(KEY_OUT1_BOOT, static_cast<uint8_t>(config.out1BootMode));
  matterPref.putUChar(KEY_OUT2_BOOT, static_cast<uint8_t>(config.out2BootMode));
}

void loadConfigFromPreferences() {
  config.wifiSsid = matterPref.getString(KEY_WIFI_SSID, "");
  config.wifiPass = matterPref.getString(KEY_WIFI_PASS, "");
  config.out1Pin = matterPref.getUChar(KEY_OUT1_PIN, 5);
  config.out2Pin = matterPref.getUChar(KEY_OUT2_PIN, 6);
  config.out1ActiveHigh = readBoolPref(KEY_OUT1_POL, true);
  config.out2ActiveHigh = readBoolPref(KEY_OUT2_POL, true);
  config.out1BootMode = readBootModePref(KEY_OUT1_BOOT, BOOT_RESTORE);
  config.out2BootMode = readBootModePref(KEY_OUT2_BOOT, BOOT_RESTORE);
}

bool hasWiFiCredentials() {
  return config.wifiSsid.length() > 0;
}

bool bootStateFor(BootMode mode, bool storedState) {
  switch (mode) {
    case BOOT_FORCE_OFF:
      return false;
    case BOOT_FORCE_ON:
      return true;
    case BOOT_RESTORE:
    default:
      return storedState;
  }
}

void applyHardwareOutput(uint8_t pin, bool activeHigh, bool logicalState) {
  pinMode(pin, OUTPUT);
  bool hardwareState = activeHigh ? logicalState : !logicalState;
  digitalWrite(pin, hardwareState ? HIGH : LOW);
}

void applyCurrentOutputs() {
  applyHardwareOutput(config.out1Pin, config.out1ActiveHigh, out1State);
  applyHardwareOutput(config.out2Pin, config.out2ActiveHigh, out2State);
}

void drawUI() {
  tft.fillScreen(GC9A01A_BLACK);

  tft.setTextColor(GC9A01A_CYAN);
  tft.setTextSize(2);
  tft.setCursor(28, 18);
  tft.print("ESP32 Matter");

  tft.drawCircle(120, 120, 110, GC9A01A_DARKGREY);

  tft.setTextSize(2);
  tft.setTextColor(GC9A01A_WHITE);
  tft.setCursor(20, 72);
  tft.print("Salida 1");
  tft.setCursor(20, 132);
  tft.print("Salida 2");
}

void drawStateLine(uint8_t line, bool state) {
  int y = (line == 1) ? 96 : 156;
  uint16_t color = state ? GC9A01A_GREEN : GC9A01A_RED;

  tft.fillRect(150, y - 4, 70, 26, GC9A01A_BLACK);
  tft.setTextSize(2);
  tft.setTextColor(color);
  tft.setCursor(150, y);
  tft.print(state ? "ON" : "OFF");
}

void refreshStatesOnDisplay() {
  drawStateLine(1, out1State);
  drawStateLine(2, out2State);
}

void showFooter(const char *line1, const char *line2, uint16_t color) {
  tft.fillRect(8, 196, 224, 36, GC9A01A_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(color);
  tft.setCursor(10, 198);
  tft.print(line1);
  tft.setCursor(10, 212);
  tft.print(line2);
}

void showPortalScreen() {
  drawUI();
  refreshStatesOnDisplay();
  showFooter("Portal cautivo activo", "Red: ESP32_Matter  IP: 192.168.4.1", GC9A01A_YELLOW);
}

void showConnectedScreen() {
  drawUI();
  refreshStatesOnDisplay();
  String ip = WiFi.localIP().toString();
  showFooter("WiFi conectada", ip.c_str(), GC9A01A_GREEN);
}

void showCommissioningInfoOnScreen() {
  String code = Matter.getManualPairingCode();
  String qrUrl = Matter.getOnboardingQRCodeUrl();
  showFooter("Matter listo para comisionar", code.c_str(), GC9A01A_YELLOW);
  Serial.printf("Manual pairing code: %s\r\n", code.c_str());
  Serial.printf("QR code URL: %s\r\n", qrUrl.c_str());
}

bool setOutput1(bool state) {
  out1State = state;
  applyHardwareOutput(config.out1Pin, config.out1ActiveHigh, out1State);
  matterPref.putBool(KEY_OUT1_STATE, out1State);
  refreshStatesOnDisplay();
  Serial.printf("Output 1 changed to: %s\r\n", state ? "ON" : "OFF");
  return true;
}

bool setOutput2(bool state) {
  out2State = state;
  applyHardwareOutput(config.out2Pin, config.out2ActiveHigh, out2State);
  matterPref.putBool(KEY_OUT2_STATE, out2State);
  refreshStatesOnDisplay();
  Serial.printf("Output 2 changed to: %s\r\n", state ? "ON" : "OFF");
  return true;
}

void setupMatterOutputs() {
  out1State = bootStateFor(config.out1BootMode, readBoolPref(KEY_OUT1_STATE, false));
  out2State = bootStateFor(config.out2BootMode, readBoolPref(KEY_OUT2_STATE, false));
  applyCurrentOutputs();

  Light1.begin(out1State);
  Light2.begin(out2State);
  Light1.onChangeOnOff(setOutput1);
  Light2.onChangeOnOff(setOutput2);
}

String buildPortalHtml() {
  String html;
  html.reserve(5000);
  html += "<!doctype html><html><head><meta charset='utf-8'>";
  html += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
  html += "<title>ESP32 Matter Config</title>";
  html += "<style>body{font-family:system-ui,sans-serif;background:#0f172a;color:#e2e8f0;margin:0;padding:20px}h1{margin-top:0}form{max-width:820px;background:#111827;padding:18px;border-radius:16px}label{display:block;margin:14px 0 6px;font-weight:600}input,select{width:100%;padding:10px;border-radius:10px;border:1px solid #334155;background:#0b1220;color:#e2e8f0}fieldset{border:1px solid #334155;border-radius:12px;margin:14px 0;padding:14px}legend{padding:0 8px;font-weight:700}button{background:#22c55e;color:#052e16;border:0;padding:12px 16px;border-radius:12px;font-weight:700;cursor:pointer}small{color:#94a3b8}.row{display:grid;grid-template-columns:1fr 1fr;gap:12px}.radio{display:flex;gap:14px;flex-wrap:wrap;margin-top:8px}.card{max-width:820px;margin:16px 0;padding:16px;border-radius:16px;background:#111827}code{word-break:break-all}</style></head><body>";
  html += "<h1>ESP32 Matter - Portal cautivo</h1>";
  html += "<div class='card'><strong>Red provisional:</strong> ESP32_Matter<br><strong>IP:</strong> 192.168.4.1</div>";
  html += "<form method='post' action='/save'>";
  html += "<label>SSID WiFi</label><input name='ssid' value='" + htmlEscape(config.wifiSsid) + "' required>";
  html += "<label>Password WiFi</label><input name='password' type='password' value='" + htmlEscape(config.wifiPass) + "'>";
  html += "<div class='row'><div><label>GPIO salida 1</label><input name='out1Pin' type='number' min='0' max='48' value='" + String(config.out1Pin) + "'></div>";
  html += "<div><label>GPIO salida 2</label><input name='out2Pin' type='number' min='0' max='48' value='" + String(config.out2Pin) + "'></div></div>";

  html += "<fieldset><legend>Salida 1 tipo</legend><div class='radio'>";
  html += "<label><input type='radio' name='out1Pol' value='no'";
  if (config.out1ActiveHigh) html += " checked";
  html += "> NO</label>";
  html += "<label><input type='radio' name='out1Pol' value='nc'";
  if (!config.out1ActiveHigh) html += " checked";
  html += "> NC</label></div></fieldset>";

  html += "<fieldset><legend>Salida 2 tipo</legend><div class='radio'>";
  html += "<label><input type='radio' name='out2Pol' value='no'";
  if (config.out2ActiveHigh) html += " checked";
  html += "> NO</label>";
  html += "<label><input type='radio' name='out2Pol' value='nc'";
  if (!config.out2ActiveHigh) html += " checked";
  html += "> NC</label></div></fieldset>";

  html += "<fieldset><legend>Estado al arrancar</legend>";
  html += "<div><strong>Salida 1</strong><div class='radio'>";
  html += "<label><input type='radio' name='out1Boot' value='restore'";
  if (config.out1BootMode == BOOT_RESTORE) html += " checked";
  html += "> Mantener anterior</label>";
  html += "<label><input type='radio' name='out1Boot' value='1'";
  if (config.out1BootMode == BOOT_FORCE_ON) html += " checked";
  html += "> 1</label>";
  html += "<label><input type='radio' name='out1Boot' value='0'";
  if (config.out1BootMode == BOOT_FORCE_OFF) html += " checked";
  html += "> 0</label></div></div>";
  html += "<div style='margin-top:12px'><strong>Salida 2</strong><div class='radio'>";
  html += "<label><input type='radio' name='out2Boot' value='restore'";
  if (config.out2BootMode == BOOT_RESTORE) html += " checked";
  html += "> Mantener anterior</label>";
  html += "<label><input type='radio' name='out2Boot' value='1'";
  if (config.out2BootMode == BOOT_FORCE_ON) html += " checked";
  html += "> 1</label>";
  html += "<label><input type='radio' name='out2Boot' value='0'";
  if (config.out2BootMode == BOOT_FORCE_OFF) html += " checked";
  html += "> 0</label></div></div></fieldset>";

  html += "<button type='submit'>Guardar y reiniciar</button></form>";
  html += "<div class='card'><strong>Matter</strong><br>Cuando el dispositivo arranque en modo normal, mostrara el codigo manual en pantalla y por serial si aun no esta comisionado.</div>";
  html += "</body></html>";
  return html;
}

void handleRoot() {
  server.send(200, "text/html; charset=utf-8", buildPortalHtml());
}

BootMode parseBootMode(const String &value) {
  if (value == "1") {
    return BOOT_FORCE_ON;
  }
  if (value == "0") {
    return BOOT_FORCE_OFF;
  }
  return BOOT_RESTORE;
}

void handleSave() {
  config.wifiSsid = server.arg("ssid");
  config.wifiPass = server.arg("password");
  config.out1Pin = static_cast<uint8_t>(server.arg("out1Pin").toInt());
  config.out2Pin = static_cast<uint8_t>(server.arg("out2Pin").toInt());
  config.out1ActiveHigh = server.arg("out1Pol") != "nc";
  config.out2ActiveHigh = server.arg("out2Pol") != "nc";
  config.out1BootMode = parseBootMode(server.arg("out1Boot"));
  config.out2BootMode = parseBootMode(server.arg("out2Boot"));

  writeConfigToPreferences();
  server.send(200, "text/html; charset=utf-8", "<html><body><h2>Guardado. Reiniciando...</h2></body></html>");
  delay(1200);
  ESP.restart();
}

void handleCaptiveRedirect() {
  server.sendHeader("Location", String("http://") + AP_IP.toString(), true);
  server.send(302, "text/plain", "");
}

void startConfigPortal() {
  portalMode = true;
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(AP_IP, AP_GW, AP_MASK);
  WiFi.softAP(AP_SSID);
  dnsServer.start(53, "*", AP_IP);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/generate_204", HTTP_GET, handleRoot);
  server.on("/fwlink", HTTP_GET, handleRoot);
  server.on("/hotspot-detect.html", HTTP_GET, handleRoot);
  server.on("/connecttest.txt", HTTP_GET, handleRoot);
  server.onNotFound(handleCaptiveRedirect);
  server.begin();

  Serial.println("Portal cautivo iniciado en AP ESP32_Matter, IP 192.168.4.1");
  showPortalScreen();
}

bool connectToConfiguredWiFi() {
  if (!hasWiFiCredentials()) {
    Serial.println("Sin credenciales WiFi guardadas. Entrando en portal cautivo.");
    return false;
  }

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(config.wifiSsid.c_str(), config.wifiPass.c_str());

  Serial.printf("Conectando a WiFi %s", config.wifiSsid.c_str());
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    delay(400);
    Serial.print('.');
  }
  Serial.println();

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("No se pudo conectar a la WiFi configurada.");
    return false;
  }

  Serial.print("WiFi conectada, IP: ");
  Serial.println(WiFi.localIP());
  return true;
}

void printCommissioningInfo() {
  Serial.println();
  Serial.println("Matter node not commissioned.");
  Serial.println("Use Alexa app to add a Matter device.");
  Serial.printf("Manual pairing code: %s\r\n", Matter.getManualPairingCode().c_str());
  Serial.printf("QR code URL: %s\r\n", Matter.getOnboardingQRCodeUrl().c_str());
  Serial.println();
  showCommissioningInfoOnScreen();
}

void setup() {
  Serial.begin(115200);
  delay(800);

  matterPref.begin(PREF_NAMESPACE, false);
  loadConfigFromPreferences();

  SPI.begin(PIN_SCLK, -1, PIN_MOSI, PIN_CS_TFT);
  tft.begin();
  tft.setRotation(0);
  drawUI();

  if (!connectToConfiguredWiFi()) {
    startConfigPortal();
    return;
  }

  showConnectedScreen();

  setupMatterOutputs();
  Matter.begin();

  if (Matter.isDeviceCommissioned()) {
    commissioningInfoPrinted = true;
    showFooter("Matter listo y comisionado", "", GC9A01A_GREEN);
  }
}

void loop() {
  if (portalMode) {
    dnsServer.processNextRequest();
    server.handleClient();
    delay(2);
    return;
  }

  if (!Matter.isDeviceCommissioned() && !commissioningInfoPrinted) {
    printCommissioningInfo();
    commissioningInfoPrinted = true;
  }

  if (Matter.isDeviceCommissioned() && commissioningInfoPrinted) {
    String ip = WiFi.localIP().toString();
    showFooter("Matter listo y comisionado", ip.c_str(), GC9A01A_GREEN);
    commissioningInfoPrinted = false;
  }

  delay(100);
}