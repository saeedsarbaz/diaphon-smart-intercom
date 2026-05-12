/*
  Smart Intercom / Diaphone Controller - ESP32-S3

  First safe firmware target:
  - Runs from USB power only.
  - Starts a local WiFi AP.
  - Serves a small web UI.
  - Exposes /status, /open, /buzzer, and /simulate-ring.
  - Pulses a relay output for the door-open contacts.
  - Reads an optocoupler ring input, expected active LOW.

  Do not connect this to the building intercom until the ring voltage and
  unlock terminals have been measured and isolated.
*/

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <math.h>
#include <Update.h>
#include <Preferences.h>

constexpr char FW_VERSION[] = "diaphon-v1.0.8";

// First-boot defaults. After boot these values are loaded from NVS and can be
// edited from /settings without recompiling.
const char *DEFAULT_STA_SSID = "YOUR_WIFI_SSID";
const char *DEFAULT_STA_PASS = "CHANGE_ME_PASSWORD";
const char *DEFAULT_AP_SSID = "Diaphon-Setup";
const char *DEFAULT_AP_PASS = "CHANGE_ME_PASSWORD";
const char *DEFAULT_MDNS_NAME = "intercom";

// Keep OTA/UI reachable through LAN/VPN. Do not expose this ESP32 directly
// through router port-forwarding.
const char *DEFAULT_ADMIN_USER = "admin";
const char *DEFAULT_ADMIN_PASS = "CHANGE_ME_PASSWORD";

// Optional n8n / Home Assistant / local server webhook.
// n8n test URL:       "http://N8N_SERVER_IP:5678/webhook-test/diaphon_event"
// n8n production URL: "http://N8N_SERVER_IP:5678/webhook/diaphon_event"
const char *DEFAULT_EVENT_WEBHOOK_URL = "https://YOUR_N8N_DOMAIN/webhook/diaphon_event";
const char *DEFAULT_EVENT_WEBHOOK_TOKEN = "CHANGE_ME_DIAPHON_TOKEN";

// Independent fallback notification path. This bypasses the VPS/n8n/private
// ntfy server, so you still get a warning if the VPS is down but home internet
// is alive.
const char *DEFAULT_BACKUP_NTFY_URL = "https://ntfy.sh/diaphon-alerts";
const char *DEFAULT_BACKUP_NTFY_TOKEN = "";

// Emergency remote unlock path when the VPS/n8n/private ntfy stack is down.
// The backup notification publishes a short command to this hard-to-guess
// public ntfy topic, and the ESP32 polls it outbound.
const char *BACKUP_OPEN_COMMAND_URL = "https://ntfy.sh/YOUR_BACKUP_OPEN_COMMAND_TOPIC";
const char *BACKUP_OPEN_COMMAND_TOKEN = "CHANGE_ME_BACKUP_OPEN_TOKEN";

// Safe remote unlock path for VPS-hosted n8n:
// iPhone ntfy action -> n8n queues command -> ESP32 polls this URL outbound.
// This avoids opening any inbound port to the home network.
const char *DEFAULT_COMMAND_POLL_URL = "https://YOUR_N8N_DOMAIN/webhook/diaphon_command_poll";
const char *DEFAULT_COMMAND_DEVICE_ID = "diaphon-esp32-main";

String staSsid;
String staPass;
String apSsid;
String apPass;
String mdnsName;
String adminUser;
String adminPass;
String eventWebhookUrl;
String eventWebhookToken;
String backupNtfyUrl;
String backupNtfyToken;
String commandPollUrl;
String commandPollToken;
String commandDeviceId;

Preferences prefs;

// Pin plan. Adjust after checking the exact ESP32-S3 DevKit pinout.
constexpr uint8_t PIN_RING_IN = 4;  // Optocoupler output, active LOW
constexpr uint8_t PIN_RELAY = 5;    // Relay module input
constexpr uint8_t PIN_BUZZER = 6;   // KY-006/passive buzzer pin
constexpr uint8_t PIN_REED = 7;     // Door reed switch, active LOW with pullup
constexpr uint8_t PIN_DS18B20 = 14; // DS18B20 one-wire bus
constexpr uint8_t PIN_I2C_SDA = 9;  // MPU6050 SDA, future use
constexpr uint8_t PIN_I2C_SCL = 10; // MPU6050 SCL, future use
constexpr uint8_t PIN_WIFI_LED = 11;
constexpr uint8_t PIN_RING_LED = 12;
constexpr uint8_t PIN_MIC_DO = 13; // Optional sound sensor digital output

constexpr bool RELAY_ACTIVE_HIGH = false;
constexpr bool RING_ACTIVE_LOW = true;
constexpr bool REED_ACTIVE_LOW = true;
constexpr bool MIC_ACTIVE_LOW = true;

constexpr uint32_t RELAY_PULSE_MS = 700;
constexpr uint32_t RING_DEBOUNCE_MS = 350;
constexpr uint32_t RING_LED_HOLD_MS = 5000;
constexpr uint32_t STATUS_POLL_MS = 25;
constexpr uint32_t MIC_DEBOUNCE_MS = 300;
constexpr uint32_t MPU_POLL_MS = 250;
constexpr int32_t MPU_TAMPER_THRESHOLD = 2500;
constexpr uint32_t DS18B20_INTERVAL_MS = 3000;
constexpr uint32_t DS18B20_CONVERT_MS = 750;
constexpr uint16_t BUZZER_FREQ_HZ = 2200;
constexpr uint32_t BUZZER_TEST_MS = 1200;
constexpr uint32_t WEBHOOK_MIN_INTERVAL_MS = 2000;
constexpr uint32_t BACKUP_NTFY_MIN_INTERVAL_MS = 10000;
constexpr uint32_t NOISY_EVENT_NOTIFY_COOLDOWN_MS = 30000;
constexpr uint32_t COMMAND_POLL_MS = 1500;
constexpr uint32_t COMMAND_HTTP_TIMEOUT_MS = 800;
constexpr uint32_t COMMAND_POLL_BOOT_DELAY_MS = 15000;
constexpr uint32_t BACKUP_COMMAND_POLL_MS = 5000;
constexpr uint32_t BACKUP_COMMAND_HTTP_TIMEOUT_MS = 1500;
constexpr uint32_t BACKUP_COMMAND_POLL_BOOT_DELAY_MS = 20000;
constexpr uint32_t REMOTE_OPEN_COOLDOWN_MS = 3000;
constexpr uint32_t FAULT_NOTIFY_MIN_INTERVAL_MS = 60000;
constexpr uint8_t COMMAND_POLL_FAULT_THRESHOLD = 5;
constexpr uint8_t CHIME_STEP_COUNT = 6;
const uint16_t CHIME_FREQS[CHIME_STEP_COUNT] = {1760, 0, 2349, 0, 2093, 0};
const uint16_t CHIME_DURATIONS_MS[CHIME_STEP_COUNT] = {80, 40, 90, 45, 130, 520};

WebServer server(80);

uint32_t relayOffAtMs = 0;
uint32_t ringLedOffAtMs = 0;
uint32_t wifiLedLastToggleMs = 0;
uint32_t lastRingMs = 0;
uint32_t lastUnlockMs = 0;
uint32_t lastMicMs = 0;
uint32_t buzzerTestOffAtMs = 0;
uint32_t lastWebhookMs = 0;
uint32_t lastBackupNtfyMs = 0;
uint32_t lastRingNotifyMs = 0;
uint32_t lastTamperNotifyMs = 0;
uint32_t lastCommandPollMs = 0;
uint32_t lastBackupCommandPollMs = 0;
uint32_t lastRemoteOpenMs = 0;
uint32_t lastFaultNotifyMs = 0;
uint32_t chimeStepStartedMs = 0;
int lastWebhookCode = 0;
int lastBackupNtfyCode = 0;
int lastCommandPollCode = 0;
int lastBackupCommandCode = 0;
uint32_t micCount = 0;
uint32_t ringCount = 0;
uint32_t unlockCount = 0;
uint32_t faultCount = 0;
uint8_t commandPollFailCount = 0;
bool previousRingActive = false;
bool previousMicActive = false;
bool relayActive = false;
bool wifiLedState = false;
bool chimeRunning = false;
bool buzzerTestActive = false;
uint8_t chimeStep = 0;

String lastEvent = "boot";
String lastWebhookStatus = "not_sent";
String lastBackupNtfyStatus = "not_sent";
String lastCommandPollStatus = "not_started";
String lastBackupCommandStatus = "not_started";
String lastBackupOpenCommandId = "all";

bool dsPresent = false;
bool dsConversionPending = false;
uint32_t dsConversionStartedAtMs = 0;
uint32_t dsLastCycleMs = 0;
float temperatureC = NAN;
String dsState = "not_started";
uint8_t dsLastScratch[9] = {0};

bool mpuPresent = false;
uint32_t mpuLastPollMs = 0;
uint32_t tamperCount = 0;
int32_t motionScore = 0;
int16_t prevAx = 0;
int16_t prevAy = 0;
int16_t prevAz = 0;
bool mpuHasPrevious = false;

void loadConfig() {
  prefs.begin("diaphon", true);
  staSsid = prefs.getString("sta_ssid", DEFAULT_STA_SSID);
  staPass = prefs.getString("sta_pass", DEFAULT_STA_PASS);
  apSsid = prefs.getString("ap_ssid", DEFAULT_AP_SSID);
  apPass = prefs.getString("ap_pass", DEFAULT_AP_PASS);
  mdnsName = prefs.getString("mdns", DEFAULT_MDNS_NAME);
  adminUser = prefs.getString("admin_user", DEFAULT_ADMIN_USER);
  adminPass = prefs.getString("admin_pass", DEFAULT_ADMIN_PASS);
  eventWebhookUrl = prefs.getString("event_url", DEFAULT_EVENT_WEBHOOK_URL);
  eventWebhookToken = prefs.getString("event_token", DEFAULT_EVENT_WEBHOOK_TOKEN);
  backupNtfyUrl = prefs.getString("backup_url", DEFAULT_BACKUP_NTFY_URL);
  backupNtfyToken = prefs.getString("backup_token", DEFAULT_BACKUP_NTFY_TOKEN);
  commandPollUrl = prefs.getString("cmd_url", DEFAULT_COMMAND_POLL_URL);
  commandPollToken = prefs.getString("cmd_token", "");
  commandDeviceId = prefs.getString("cmd_device", DEFAULT_COMMAND_DEVICE_ID);
  lastBackupOpenCommandId = prefs.getString("backup_cmd_id", "all");
  prefs.end();

  if (apSsid.length() == 0) {
    apSsid = DEFAULT_AP_SSID;
  }
  if (adminUser.length() == 0) {
    adminUser = DEFAULT_ADMIN_USER;
  }
  if (adminPass.length() == 0) {
    adminPass = DEFAULT_ADMIN_PASS;
  }
  if (commandPollToken.length() == 0) {
    commandPollToken = eventWebhookToken;
  }
  if (commandDeviceId.length() == 0) {
    commandDeviceId = DEFAULT_COMMAND_DEVICE_ID;
  }
  if (backupNtfyUrl.indexOf("ntfy.sh/") >= 0 && backupNtfyToken.startsWith("Basic ")) {
    backupNtfyToken = "";
  }
}

void putIfArg(Preferences &p, const char *argName, const char *key, String &target,
              bool keepBlank = false) {
  if (!server.hasArg(argName)) {
    return;
  }
  String value = server.arg(argName);
  value.trim();
  if (value.length() == 0 && keepBlank) {
    return;
  }
  target = value;
  p.putString(key, target);
}

String boolText(bool value) {
  return value ? "true" : "false";
}

void setRelay(bool active) {
  relayActive = active;
  digitalWrite(PIN_RELAY, active == RELAY_ACTIVE_HIGH ? HIGH : LOW);
}

bool readActive(uint8_t pin, bool activeLow) {
  const int value = digitalRead(pin);
  return activeLow ? value == LOW : value == HIGH;
}

void sendNoCacheHeaders() {
  server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate, max-age=0");
  server.sendHeader("Pragma", "no-cache");
  server.sendHeader("Expires", "0");
}

bool requireAdmin() {
  sendNoCacheHeaders();
  if (server.authenticate(adminUser.c_str(), adminPass.c_str())) {
    return true;
  }
  server.requestAuthentication();
  return false;
}

String jsonEscape(const String &value) {
  String out;
  out.reserve(value.length() + 8);
  for (size_t i = 0; i < value.length(); i++) {
    const char c = value[i];
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\r') {
      out += "\\r";
    } else {
      out += c;
    }
  }
  return out;
}

String htmlEscape(const String &value) {
  String out;
  out.reserve(value.length() + 8);
  for (size_t i = 0; i < value.length(); i++) {
    const char c = value[i];
    if (c == '&') {
      out += "&amp;";
    } else if (c == '<') {
      out += "&lt;";
    } else if (c == '>') {
      out += "&gt;";
    } else if (c == '"') {
      out += "&quot;";
    } else {
      out += c;
    }
  }
  return out;
}

void beep(uint8_t count, uint16_t onMs = 60, uint16_t offMs = 60) {
  for (uint8_t i = 0; i < count; i++) {
    tone(PIN_BUZZER, BUZZER_FREQ_HZ);
    delay(onMs);
    noTone(PIN_BUZZER);
    if (i + 1 < count) {
      delay(offMs);
    }
  }
}

void startChime() {
  chimeRunning = true;
  chimeStep = 0;
  chimeStepStartedMs = 0;
}

String backupOpenActionHeader() {
  String action = "http, Open Door Backup, ";
  action += BACKUP_OPEN_COMMAND_URL;
  action += ", method=POST, body=open:";
  action += BACKUP_OPEN_COMMAND_TOKEN;
  action += ", clear=true";
  return action;
}

void sendBackupNtfy(const char *eventName, const String &reason, bool force = false) {
  const uint32_t now = millis();
  if (backupNtfyUrl.length() == 0) {
    lastBackupNtfyCode = 0;
    lastBackupNtfyStatus = "disabled_empty_url";
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    lastBackupNtfyCode = 0;
    lastBackupNtfyStatus = "wifi_not_connected";
    return;
  }
  if (!force && lastBackupNtfyMs > 0 && now - lastBackupNtfyMs < BACKUP_NTFY_MIN_INTERVAL_MS) {
    lastBackupNtfyCode = 0;
    lastBackupNtfyStatus = "rate_limited";
    return;
  }
  lastBackupNtfyMs = now;

  HTTPClient http;
  http.setTimeout(1500);
  if (!http.begin(backupNtfyUrl)) {
    lastBackupNtfyCode = 0;
    lastBackupNtfyStatus = "begin_failed";
    Serial.println("[backup] ntfy begin failed");
    return;
  }

  String title = "Diaphon backup";
  String priority = "4";
  String tags = "warning";
  String message = "Backup alert from ESP32.\nEvent: ";
  message += eventName;
  message += "\nReason: ";
  message += reason;
  message += "\nLast: ";
  message += lastEvent;

  if (String(eventName) == "ring") {
    title = "Diaphon backup: Ring";
    priority = "5";
    tags = "bell,warning";
    message += "\nRings: ";
    message += ringCount;
  } else if (String(eventName) == "fault") {
    title = "Diaphon backup: Fault";
    priority = "5";
    tags = "warning";
  } else if (String(eventName) == "test") {
    title = "Diaphon backup: Test";
    priority = "3";
    tags = "white_check_mark";
  }

  http.addHeader("Content-Type", "text/plain; charset=utf-8");
  http.addHeader("X-Title", title);
  http.addHeader("X-Priority", priority);
  http.addHeader("X-Tags", tags);
  if (String(eventName) == "ring" || String(eventName) == "test") {
    http.addHeader("Actions", backupOpenActionHeader());
  }
  if (backupNtfyToken.length() > 0) {
    String auth = backupNtfyToken;
    if (!auth.startsWith("Bearer ") && !auth.startsWith("Basic ")) {
      auth = "Bearer " + auth;
    }
    http.addHeader("Authorization", auth);
  }

  const int code = http.POST(message);
  lastBackupNtfyCode = code;
  lastBackupNtfyStatus = code > 0 ? "sent" : "http_error";
  Serial.printf("[backup] ntfy event=%s code=%d\n", eventName, code);
  http.end();
}

void sendEventWebhook(const char *eventName, bool force = false) {
  const uint32_t now = millis();
  if (eventWebhookUrl.length() == 0) {
    lastWebhookCode = 0;
    lastWebhookStatus = "disabled_empty_url";
    sendBackupNtfy(eventName, "n8n webhook disabled", force);
    return;
  }
  if (eventWebhookUrl.indexOf("YOUR_N8N_IP") >= 0) {
    lastWebhookCode = 0;
    lastWebhookStatus = "replace_YOUR_N8N_IP";
    sendBackupNtfy(eventName, "n8n webhook placeholder", force);
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    lastWebhookCode = 0;
    lastWebhookStatus = "wifi_not_connected";
    return;
  }
  if (!force && lastWebhookMs > 0 && now - lastWebhookMs < WEBHOOK_MIN_INTERVAL_MS) {
    lastWebhookCode = 0;
    lastWebhookStatus = "rate_limited";
    return;
  }
  lastWebhookMs = now;

  HTTPClient http;
  http.setTimeout(1500);
  if (!http.begin(eventWebhookUrl)) {
    Serial.println("[webhook] begin failed");
    lastWebhookCode = 0;
    lastWebhookStatus = "begin_failed";
    sendBackupNtfy(eventName, "n8n begin failed", force);
    return;
  }

  http.addHeader("Content-Type", "application/json");
  if (eventWebhookToken.length() > 0) {
    http.addHeader("X-Diaphon-Token", eventWebhookToken);
  }
  String body = "{";
  body += "\"event\":\"";
  body += eventName;
  body += "\",\"ring_count\":";
  body += ringCount;
  body += ",\"unlock_count\":";
  body += unlockCount;
  body += ",\"tamper_count\":";
  body += tamperCount;
  body += ",\"fault_count\":";
  body += faultCount;
  body += ",\"motion_score\":";
  body += motionScore;
  body += ",\"temperature_c\":";
  body += isnan(temperatureC) ? "null" : String(temperatureC, 2);
  body += ",\"last_event\":\"";
  body += jsonEscape(lastEvent);
  body += "\"}";

  const int code = http.POST(body);
  lastWebhookCode = code;
  lastWebhookStatus = code > 0 ? "sent" : "http_error";
  Serial.printf("[webhook] event=%s code=%d\n", eventName, code);
  http.end();

  if (code < 200 || code >= 300) {
    sendBackupNtfy(eventName, String("n8n webhook failed code=") + String(code), force);
  }
}

bool noisyNotifyAllowed(uint32_t &lastNotifyMs, const char *eventName) {
  const uint32_t now = millis();
  if (lastNotifyMs > 0 && now - lastNotifyMs < NOISY_EVENT_NOTIFY_COOLDOWN_MS) {
    lastWebhookCode = 0;
    lastWebhookStatus = String(eventName) + "_cooldown";
    return false;
  }
  lastNotifyMs = now;
  return true;
}

void notifyFault(const String &message) {
  const uint32_t now = millis();
  if (now - lastFaultNotifyMs < FAULT_NOTIFY_MIN_INTERVAL_MS) {
    return;
  }
  faultCount++;
  lastFaultNotifyMs = now;
  lastEvent = String("fault: ") + message;
  sendEventWebhook("fault", true);
}

void recordRing(const char *source) {
  const uint32_t now = millis();
  ringCount++;
  lastRingMs = now;
  ringLedOffAtMs = now + RING_LED_HOLD_MS;
  digitalWrite(PIN_RING_LED, HIGH);
  lastEvent = String("ring: ") + source;
  Serial.printf("[ring] source=%s count=%lu ms=%lu\n", source,
                static_cast<unsigned long>(ringCount),
                static_cast<unsigned long>(now));
  startChime();
  if (noisyNotifyAllowed(lastRingNotifyMs, "ring")) {
    sendEventWebhook("ring");
  }
}

bool dsReset() {
  noInterrupts();
  digitalWrite(PIN_DS18B20, LOW);
  delayMicroseconds(480);
  digitalWrite(PIN_DS18B20, HIGH);
  delayMicroseconds(80);
  const bool present = digitalRead(PIN_DS18B20) == LOW;
  delayMicroseconds(400);
  interrupts();
  return present;
}

void dsWriteBit(uint8_t bitValue) {
  noInterrupts();
  digitalWrite(PIN_DS18B20, LOW);
  if (bitValue) {
    delayMicroseconds(1);
    digitalWrite(PIN_DS18B20, HIGH);
    delayMicroseconds(64);
  } else {
    delayMicroseconds(60);
    digitalWrite(PIN_DS18B20, HIGH);
    delayMicroseconds(10);
  }
  interrupts();
}

uint8_t dsReadBit() {
  noInterrupts();
  digitalWrite(PIN_DS18B20, LOW);
  delayMicroseconds(1);
  digitalWrite(PIN_DS18B20, HIGH);
  delayMicroseconds(13);
  const uint8_t bitValue = digitalRead(PIN_DS18B20) ? 1 : 0;
  delayMicroseconds(55);
  interrupts();
  return bitValue;
}

void dsWriteByte(uint8_t value) {
  for (uint8_t i = 0; i < 8; i++) {
    dsWriteBit((value >> i) & 0x01);
  }
}

uint8_t dsReadByte() {
  uint8_t value = 0;
  for (uint8_t i = 0; i < 8; i++) {
    value |= dsReadBit() << i;
  }
  return value;
}

uint8_t dsCrc8(const uint8_t *data, uint8_t len) {
  uint8_t crc = 0;
  while (len--) {
    uint8_t inbyte = *data++;
    for (uint8_t i = 0; i < 8; i++) {
      const uint8_t mix = (crc ^ inbyte) & 0x01;
      crc >>= 1;
      if (mix) {
        crc ^= 0x8C;
      }
      inbyte >>= 1;
    }
  }
  return crc;
}

void dsStartConversion() {
  dsPresent = dsReset();
  if (!dsPresent) {
    dsConversionPending = false;
    temperatureC = NAN;
    dsState = "no_presence_convert";
    return;
  }
  dsWriteByte(0xCC); // Skip ROM: one shared bus, all sensors convert.
  dsWriteByte(0x44); // Convert temperature.
  dsConversionPending = true;
  dsConversionStartedAtMs = millis();
  dsState = "converting";
}

void dsReadTemperature() {
  dsPresent = dsReset();
  if (!dsPresent) {
    dsConversionPending = false;
    temperatureC = NAN;
    dsState = "no_presence_read";
    return;
  }

  dsWriteByte(0xCC); // Skip ROM.
  dsWriteByte(0xBE); // Read scratchpad.

  uint8_t scratch[9];
  bool allFF = true;
  bool all00 = true;
  for (uint8_t i = 0; i < sizeof(scratch); i++) {
    scratch[i] = dsReadByte();
    dsLastScratch[i] = scratch[i];
    allFF = allFF && scratch[i] == 0xFF;
    all00 = all00 && scratch[i] == 0x00;
  }

  if (allFF) {
    temperatureC = NAN;
    dsConversionPending = false;
    dsState = "all_ff_check_pullup_or_timing";
    return;
  }

  if (all00) {
    temperatureC = NAN;
    dsConversionPending = false;
    dsState = "all_00_check_data_short";
    return;
  }

  if (dsCrc8(scratch, 8) != scratch[8]) {
    temperatureC = NAN;
    dsConversionPending = false;
    dsState = "crc_error";
    return;
  }

  const int16_t raw = static_cast<int16_t>((scratch[1] << 8) | scratch[0]);
  temperatureC = raw / 16.0f;
  dsConversionPending = false;
  dsState = "ok";
}

void serviceTemperature() {
  const uint32_t now = millis();
  if (dsConversionPending) {
    if (now - dsConversionStartedAtMs >= DS18B20_CONVERT_MS) {
      dsReadTemperature();
    }
    return;
  }

  if (now - dsLastCycleMs >= DS18B20_INTERVAL_MS) {
    dsLastCycleMs = now;
    dsStartConversion();
  }
}

bool mpuWrite(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(0x68);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool mpuRead(uint8_t reg, uint8_t *buf, uint8_t len) {
  Wire.beginTransmission(0x68);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }
  const uint8_t got = Wire.requestFrom(static_cast<uint8_t>(0x68), len);
  if (got != len) {
    return false;
  }
  for (uint8_t i = 0; i < len; i++) {
    buf[i] = Wire.read();
  }
  return true;
}

void initMpu() {
  uint8_t who = 0;
  mpuPresent = mpuRead(0x75, &who, 1) && (who == 0x68 || who == 0x69);
  if (!mpuPresent) {
    Serial.println("[mpu] not detected");
    return;
  }
  mpuWrite(0x6B, 0x00); // Wake MPU6050.
  mpuWrite(0x1C, 0x00); // Accel +/-2g.
  Serial.println("[mpu] detected");
}

void serviceMpu() {
  const uint32_t now = millis();
  if (!mpuPresent || now - mpuLastPollMs < MPU_POLL_MS) {
    return;
  }
  mpuLastPollMs = now;

  uint8_t buf[6];
  if (!mpuRead(0x3B, buf, sizeof(buf))) {
    mpuPresent = false;
    return;
  }

  const int16_t ax = static_cast<int16_t>((buf[0] << 8) | buf[1]);
  const int16_t ay = static_cast<int16_t>((buf[2] << 8) | buf[3]);
  const int16_t az = static_cast<int16_t>((buf[4] << 8) | buf[5]);

  if (mpuHasPrevious) {
    motionScore = abs(ax - prevAx) + abs(ay - prevAy) + abs(az - prevAz);
    if (motionScore > MPU_TAMPER_THRESHOLD) {
      tamperCount++;
      lastEvent = "tamper: mpu6050";
      Serial.printf("[tamper] mpu motion_score=%ld count=%lu\n",
                    static_cast<long>(motionScore),
                    static_cast<unsigned long>(tamperCount));
      if (noisyNotifyAllowed(lastTamperNotifyMs, "tamper")) {
        sendEventWebhook("tamper");
      }
    }
  }

  prevAx = ax;
  prevAy = ay;
  prevAz = az;
  mpuHasPrevious = true;
}

void pulseRelay(const char *source) {
  const uint32_t now = millis();
  unlockCount++;
  lastUnlockMs = now;
  relayOffAtMs = now + RELAY_PULSE_MS;
  lastEvent = String("unlock: ") + source;
  setRelay(true);
  Serial.printf("[unlock] source=%s count=%lu pulse_ms=%lu\n", source,
                static_cast<unsigned long>(unlockCount),
                static_cast<unsigned long>(RELAY_PULSE_MS));
  sendEventWebhook("unlock", true);
}

bool payloadHasOpenCommand(const String &payload) {
  return payload.indexOf("\"command\":\"open\"") >= 0 ||
         payload.indexOf("\"command\": \"open\"") >= 0;
}

bool payloadHasBackupOpenCommand(const String &payload) {
  String expected = "open:";
  expected += BACKUP_OPEN_COMMAND_TOKEN;
  return payload.indexOf(expected) >= 0;
}

String extractLastNtfyId(const String &payload) {
  String found;
  int searchFrom = 0;
  while (true) {
    const int marker = payload.indexOf("\"id\":\"", searchFrom);
    if (marker < 0) {
      return found;
    }
    const int start = marker + 6;
    const int end = payload.indexOf("\"", start);
    if (end < 0) {
      return found;
    }
    found = payload.substring(start, end);
    searchFrom = end + 1;
  }
}

void saveBackupOpenCommandId(const String &id) {
  if (id.length() == 0 || id == lastBackupOpenCommandId) {
    return;
  }
  lastBackupOpenCommandId = id;
  prefs.begin("diaphon", false);
  prefs.putString("backup_cmd_id", lastBackupOpenCommandId);
  prefs.end();
}

void serviceRemoteCommandPoll() {
  const uint32_t now = millis();
  if (now < COMMAND_POLL_BOOT_DELAY_MS) {
    return;
  }
  if (now - lastCommandPollMs < COMMAND_POLL_MS) {
    return;
  }
  lastCommandPollMs = now;

  if (commandPollUrl.length() == 0) {
    lastCommandPollCode = 0;
    lastCommandPollStatus = "disabled_empty_url";
    return;
  }
  if (commandPollUrl.indexOf("YOUR_N8N") >= 0) {
    lastCommandPollCode = 0;
    lastCommandPollStatus = "replace_poll_url";
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    lastCommandPollCode = 0;
    lastCommandPollStatus = "wifi_not_connected";
    return;
  }

  HTTPClient http;
  http.setTimeout(COMMAND_HTTP_TIMEOUT_MS);
  if (!http.begin(commandPollUrl)) {
    lastCommandPollCode = 0;
    lastCommandPollStatus = "begin_failed";
    return;
  }

  if (commandPollToken.length() > 0) {
    http.addHeader("X-Diaphon-Token", commandPollToken);
  }
  http.addHeader("X-Diaphon-Device", commandDeviceId);

  const int code = http.GET();
  lastCommandPollCode = code;
  if (code == 200) {
    const String payload = http.getString();
    if (payloadHasOpenCommand(payload)) {
      if (now - lastRemoteOpenMs >= REMOTE_OPEN_COOLDOWN_MS) {
        lastRemoteOpenMs = now;
        lastCommandPollStatus = "open_executed";
        pulseRelay("remote-n8n");
      } else {
        lastCommandPollStatus = "open_cooldown";
      }
      commandPollFailCount = 0;
    } else if (payload.indexOf("unauthorized") >= 0) {
      lastCommandPollStatus = "unauthorized";
      commandPollFailCount++;
    } else if (payload.indexOf("replace_COMMAND_POLL_TOKEN") >= 0) {
      lastCommandPollStatus = "replace_poll_token";
      commandPollFailCount++;
    } else {
      lastCommandPollStatus = "none";
      commandPollFailCount = 0;
    }
  } else {
    lastCommandPollStatus = code > 0 ? "http_status" : "http_error";
    commandPollFailCount++;
  }
  if (commandPollFailCount >= COMMAND_POLL_FAULT_THRESHOLD) {
    commandPollFailCount = 0;
    notifyFault(String("command_poll ") + lastCommandPollStatus + " code=" + String(code));
  }
  Serial.printf("[cmd] poll code=%d status=%s\n", code, lastCommandPollStatus.c_str());
  http.end();
}

void serviceBackupOpenCommandPoll() {
  const uint32_t now = millis();
  if (now < BACKUP_COMMAND_POLL_BOOT_DELAY_MS) {
    return;
  }
  if (now - lastBackupCommandPollMs < BACKUP_COMMAND_POLL_MS) {
    return;
  }
  lastBackupCommandPollMs = now;

  if (WiFi.status() != WL_CONNECTED) {
    lastBackupCommandCode = 0;
    lastBackupCommandStatus = "wifi_not_connected";
    return;
  }

  String url = BACKUP_OPEN_COMMAND_URL;
  url += "/json?poll=1&since=";
  url += (lastBackupOpenCommandId.length() > 0 ? lastBackupOpenCommandId : "all");

  HTTPClient http;
  http.setTimeout(BACKUP_COMMAND_HTTP_TIMEOUT_MS);
  if (!http.begin(url)) {
    lastBackupCommandCode = 0;
    lastBackupCommandStatus = "begin_failed";
    return;
  }

  bool shouldOpen = false;
  const int code = http.GET();
  lastBackupCommandCode = code;
  if (code == 200) {
    const String payload = http.getString();
    const String latestId = extractLastNtfyId(payload);
    const bool hasNewId = latestId.length() > 0 && latestId != lastBackupOpenCommandId;
    const bool hasOpen = payloadHasBackupOpenCommand(payload);

    if (payload.length() == 0) {
      lastBackupCommandStatus = "none";
    } else if (hasOpen && hasNewId) {
      if (now - lastRemoteOpenMs >= REMOTE_OPEN_COOLDOWN_MS) {
        lastRemoteOpenMs = now;
        lastBackupCommandStatus = "open_executed";
        shouldOpen = true;
      } else {
        lastBackupCommandStatus = "open_cooldown";
      }
    } else if (hasOpen) {
      lastBackupCommandStatus = "duplicate_ignored";
    } else {
      lastBackupCommandStatus = "none";
    }

    saveBackupOpenCommandId(latestId);
  } else {
    lastBackupCommandStatus = code > 0 ? "http_status" : "http_error";
  }

  Serial.printf("[backup-cmd] poll code=%d status=%s\n", code, lastBackupCommandStatus.c_str());
  http.end();

  if (shouldOpen) {
    pulseRelay("backup-ntfy");
  }
}

String ipSummary() {
  String out;
  out += "AP ";
  out += WiFi.softAPIP().toString();
  if (WiFi.status() == WL_CONNECTED) {
    out += " | STA ";
    out += WiFi.localIP().toString();
  }
  return out;
}

String hex2(uint8_t value) {
  const char *digits = "0123456789ABCDEF";
  String out;
  out += digits[(value >> 4) & 0x0F];
  out += digits[value & 0x0F];
  return out;
}

String dsScratchHex() {
  String out;
  for (uint8_t i = 0; i < sizeof(dsLastScratch); i++) {
    if (i > 0) {
      out += " ";
    }
    out += hex2(dsLastScratch[i]);
  }
  return out;
}

String jsonStatus() {
  const bool ringActive = readActive(PIN_RING_IN, RING_ACTIVE_LOW);
  const bool reedActive = readActive(PIN_REED, REED_ACTIVE_LOW);
  const bool micActive = readActive(PIN_MIC_DO, MIC_ACTIVE_LOW);

  String json = "{";
  json += "\"firmware\":\"";
  json += FW_VERSION;
  json += "\",\"free_heap\":";
  json += ESP.getFreeHeap();
  json += ",\"rssi\":";
  json += (WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0);
  json += ",\"uptime_ms\":";
  json += millis();
  json += ",\"ip\":\"";
  json += ipSummary();
  json += "\",\"ring_active\":";
  json += (ringActive ? "true" : "false");
  json += ",\"relay_active\":";
  json += (relayActive ? "true" : "false");
  json += ",\"wifi_connected\":";
  json += (WiFi.status() == WL_CONNECTED ? "true" : "false");
  json += ",\"webhook_configured\":";
  json += (eventWebhookUrl.length() > 0 && eventWebhookUrl.indexOf("YOUR_N8N_IP") < 0) ? "true" : "false";
  json += ",\"last_webhook_code\":";
  json += lastWebhookCode;
  json += ",\"last_webhook_status\":\"";
  json += jsonEscape(lastWebhookStatus);
  json += "\"";
  json += ",\"backup_ntfy_configured\":";
  json += (backupNtfyUrl.length() > 0 ? "true" : "false");
  json += ",\"last_backup_ntfy_code\":";
  json += lastBackupNtfyCode;
  json += ",\"last_backup_ntfy_status\":\"";
  json += jsonEscape(lastBackupNtfyStatus);
  json += "\"";
  json += ",\"last_backup_command_code\":";
  json += lastBackupCommandCode;
  json += ",\"last_backup_command_status\":\"";
  json += jsonEscape(lastBackupCommandStatus);
  json += "\"";
  json += ",\"noisy_event_notify_cooldown_ms\":";
  json += NOISY_EVENT_NOTIFY_COOLDOWN_MS;
  json += ",\"command_poll_configured\":";
  json += (commandPollUrl.length() > 0 && commandPollUrl.indexOf("YOUR_N8N") < 0) ? "true" : "false";
  json += ",\"last_command_poll_code\":";
  json += lastCommandPollCode;
  json += ",\"last_command_poll_status\":\"";
  json += jsonEscape(lastCommandPollStatus);
  json += "\"";
  json += ",\"door_reed_active\":";
  json += (reedActive ? "true" : "false");
  json += ",\"mic_active\":";
  json += (micActive ? "true" : "false");
  json += ",\"ring_count\":";
  json += ringCount;
  json += ",\"unlock_count\":";
  json += unlockCount;
  json += ",\"mic_count\":";
  json += micCount;
  json += ",\"tamper_count\":";
  json += tamperCount;
  json += ",\"fault_count\":";
  json += faultCount;
  json += ",\"mpu_present\":";
  json += (mpuPresent ? "true" : "false");
  json += ",\"motion_score\":";
  json += motionScore;
  json += ",\"ds18b20_present\":";
  json += (dsPresent ? "true" : "false");
  json += ",\"ds18b20_state\":\"";
  json += jsonEscape(dsState);
  json += "\"";
  json += ",\"ds18b20_scratch\":\"";
  json += dsScratchHex();
  json += "\"";
  json += ",\"temperature_c\":";
  if (isnan(temperatureC)) {
    json += "null";
  } else {
    json += String(temperatureC, 2);
  }
  json += ",\"last_ring_ms\":";
  json += lastRingMs;
  json += ",\"last_unlock_ms\":";
  json += lastUnlockMs;
  json += ",\"last_event\":\"";
  json += jsonEscape(lastEvent);
  json += "\"}";
  return json;
}

String jsonConfig() {
  String json = "{";
  json += "\"firmware\":\"";
  json += FW_VERSION;
  json += "\",\"sta_ssid\":\"";
  json += jsonEscape(staSsid);
  json += "\",\"sta_pass_set\":";
  json += (staPass.length() > 0 ? "true" : "false");
  json += ",\"ap_ssid\":\"";
  json += jsonEscape(apSsid);
  json += "\",\"ap_pass_set\":";
  json += (apPass.length() > 0 ? "true" : "false");
  json += ",\"mdns_name\":\"";
  json += jsonEscape(mdnsName);
  json += "\",\"admin_user\":\"";
  json += jsonEscape(adminUser);
  json += "\",\"admin_pass_set\":";
  json += (adminPass.length() > 0 ? "true" : "false");
  json += ",\"event_webhook_url\":\"";
  json += jsonEscape(eventWebhookUrl);
  json += "\",\"event_webhook_token_set\":";
  json += (eventWebhookToken.length() > 0 ? "true" : "false");
  json += ",\"backup_ntfy_url\":\"";
  json += jsonEscape(backupNtfyUrl);
  json += "\",\"backup_ntfy_token_set\":";
  json += (backupNtfyToken.length() > 0 ? "true" : "false");
  json += ",\"command_poll_url\":\"";
  json += jsonEscape(commandPollUrl);
  json += "\",\"command_poll_token_set\":";
  json += (commandPollToken.length() > 0 ? "true" : "false");
  json += ",\"command_device_id\":\"";
  json += jsonEscape(commandDeviceId);
  json += "\"}";
  return json;
}

void handleRoot() {
  if (!requireAdmin()) {
    return;
  }
  static const char page[] PROGMEM = R"HTML(
<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>Diaphon</title>
  <style>
    :root { color-scheme: dark; font-family: Arial, sans-serif; }
    body { margin: 0; background: #111; color: #f4f4f4; }
    main { max-width: 720px; margin: 0 auto; padding: 24px; }
    h1 { font-size: 28px; margin: 0 0 18px; }
    .grid { display: grid; grid-template-columns: repeat(auto-fit,minmax(150px,1fr)); gap: 10px; }
    .tile { border: 1px solid #333; border-radius: 8px; padding: 14px; background: #191919; }
    .label { color: #aaa; font-size: 13px; }
    .value { font-size: 22px; margin-top: 6px; word-break: break-word; }
    button { border: 0; border-radius: 8px; padding: 14px 18px; margin: 14px 8px 0 0; font-size: 16px; color: white; background: #276ef1; }
    button.danger { background: #c83232; }
    a { color: #8ab4ff; }
    #notice { min-height: 22px; margin-top: 14px; color: #9fd29f; }
    #notice.err { color: #ff9b9b; }
    pre { white-space: pre-wrap; word-break: break-word; background: #050505; border: 1px solid #333; border-radius: 8px; padding: 12px; }
  </style>
</head>
<body>
<main>
  <h1>Diaphon</h1>
  <p><a href="/settings">Settings</a> | <a href="/diagnostics">Diagnostics</a> | <a href="/update">OTA</a> | <a href="/logout">Logout</a></p>
  <div class="grid">
    <div class="tile"><div class="label">Firmware</div><div id="fw" class="value">...</div></div>
    <div class="tile"><div class="label">Ring</div><div id="ring" class="value">...</div></div>
    <div class="tile"><div class="label">Relay</div><div id="relay" class="value">...</div></div>
    <div class="tile"><div class="label">WiFi</div><div id="wifi" class="value">...</div></div>
    <div class="tile"><div class="label">Webhook</div><div id="webhook" class="value">...</div></div>
    <div class="tile"><div class="label">Backup ntfy</div><div id="backup" class="value">...</div></div>
    <div class="tile"><div class="label">Remote Cmd</div><div id="cmdpoll" class="value">...</div></div>
    <div class="tile"><div class="label">Door Reed</div><div id="reed" class="value">...</div></div>
    <div class="tile"><div class="label">Temperature</div><div id="temp" class="value">...</div></div>
    <div class="tile"><div class="label">Motion</div><div id="motion" class="value">...</div></div>
    <div class="tile"><div class="label">Sound</div><div id="mic" class="value">...</div></div>
    <div class="tile"><div class="label">Faults</div><div id="faults" class="value">...</div></div>
    <div class="tile"><div class="label">Last Event</div><div id="event" class="value">...</div></div>
  </div>
  <button class="danger" onclick="post('/open')">Open Door</button>
  <button onclick="post('/buzzer')">Buzzer</button>
  <button onclick="post('/simulate-ring')">Simulate Ring</button>
  <button onclick="post('/test-webhook')">Test Webhook</button>
  <button onclick="post('/test-backup')">Test Backup</button>
  <button onclick="location.href='/diagnostics'">Diagnostics</button>
  <button onclick="location.href='/settings'">Settings</button>
  <button onclick="location.href='/update'">OTA Update</button>
  <div id="notice"></div>
  <pre id="raw"></pre>
</main>
<script>
const ringEl = document.getElementById('ring');
const fwEl = document.getElementById('fw');
const relayEl = document.getElementById('relay');
const wifiEl = document.getElementById('wifi');
const webhookEl = document.getElementById('webhook');
const backupEl = document.getElementById('backup');
const cmdpollEl = document.getElementById('cmdpoll');
const reedEl = document.getElementById('reed');
const tempEl = document.getElementById('temp');
const motionEl = document.getElementById('motion');
const micEl = document.getElementById('mic');
const faultsEl = document.getElementById('faults');
const eventEl = document.getElementById('event');
const rawEl = document.getElementById('raw');
const noticeEl = document.getElementById('notice');
function notice(text, isError = false) {
  noticeEl.textContent = text;
  noticeEl.className = isError ? 'err' : '';
}
async function post(path) {
  notice('Sending...');
  try {
    const res = await fetch(path, {
      method: 'POST',
      credentials: 'same-origin',
      cache: 'no-store'
    });
    if (res.status === 401 || res.status === 403) {
      notice('Login expired. Reloading...', true);
      setTimeout(() => location.reload(), 500);
      return;
    }
    const text = await res.text();
    if (!res.ok) {
      notice(`Failed ${res.status}: ${text}`, true);
      return;
    }
    notice(`OK: ${path}`);
    await refresh();
  } catch (err) {
    notice(`Network error: ${err.message}`, true);
  }
}
async function refresh() {
  const res = await fetch('/status', { credentials: 'same-origin', cache: 'no-store' });
  if (!res.ok) {
    rawEl.textContent = `status failed: ${res.status}`;
    return;
  }
  const s = await res.json();
  fwEl.textContent = s.firmware;
  ringEl.textContent = s.ring_active ? 'ACTIVE' : s.ring_count;
  relayEl.textContent = s.relay_active ? 'ON' : 'OFF';
  wifiEl.textContent = s.wifi_connected ? 'STA' : 'AP';
  webhookEl.textContent = s.webhook_configured ? `${s.last_webhook_code} ${s.last_webhook_status}` : s.last_webhook_status;
  backupEl.textContent = s.backup_ntfy_configured ? `${s.last_backup_ntfy_code} ${s.last_backup_ntfy_status}` : s.last_backup_ntfy_status;
  cmdpollEl.textContent = s.command_poll_configured ? `${s.last_command_poll_code} ${s.last_command_poll_status}` : s.last_command_poll_status;
  reedEl.textContent = s.door_reed_active ? 'ACTIVE' : 'idle';
  tempEl.textContent = s.temperature_c === null ? s.ds18b20_state : `${s.temperature_c.toFixed(1)} C`;
  motionEl.textContent = s.mpu_present ? s.motion_score : 'no sensor';
  micEl.textContent = s.mic_active ? 'ACTIVE' : s.mic_count;
  faultsEl.textContent = s.fault_count;
  eventEl.textContent = s.last_event;
  rawEl.textContent = JSON.stringify(s, null, 2);
}
refresh();
setInterval(refresh, 1000);
</script>
</body>
</html>
)HTML";
  server.send(200, "text/html", page);
}

void handleStatus() {
  if (!requireAdmin()) {
    return;
  }
  server.send(200, "application/json", jsonStatus());
}

void handleConfig() {
  if (!requireAdmin()) {
    return;
  }
  server.send(200, "application/json", jsonConfig());
}

void handleSettingsPage() {
  if (!requireAdmin()) {
    return;
  }
  String page;
  page.reserve(8500);
  page += F("<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">");
  page += F("<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">");
  page += F("<title>Diaphon Settings</title><style>");
  page += F(":root{color-scheme:dark;font-family:Arial,sans-serif}body{margin:0;background:#111;color:#f4f4f4}");
  page += F("main{max-width:760px;margin:0 auto;padding:20px}.box{border:1px solid #333;border-radius:8px;padding:14px;background:#191919;margin:0 0 14px}");
  page += F("label{display:block;color:#bbb;font-size:13px;margin:12px 0 5px}input{width:100%;box-sizing:border-box;border:1px solid #444;border-radius:8px;padding:12px;background:#050505;color:#fff;font-size:16px}");
  page += F("button{border:0;border-radius:8px;padding:13px 16px;margin-top:14px;color:#fff;background:#276ef1;font-size:16px}.danger{background:#c83232}a{color:#8ab4ff}.hint{color:#999;font-size:13px}</style></head><body><main>");
  page += F("<h1>Settings</h1><p><a href=\"/\">Dashboard</a> | <a href=\"/diagnostics\">Diagnostics</a> | <a href=\"/update\">OTA</a></p>");
  page += F("<form class=\"box\" method=\"POST\" action=\"/settings\"><h2>Network</h2>");
  page += F("<label>Home WiFi SSID</label><input name=\"sta_ssid\" value=\"");
  page += htmlEscape(staSsid);
  page += F("\"><label>Home WiFi Password</label><input name=\"sta_pass\" type=\"password\" placeholder=\"blank keeps current password\">");
  page += F("<label>Fallback AP SSID</label><input name=\"ap_ssid\" value=\"");
  page += htmlEscape(apSsid);
  page += F("\"><label>Fallback AP Password</label><input name=\"ap_pass\" type=\"password\" placeholder=\"blank keeps current password, min 8 chars\">");
  page += F("<label>mDNS Name</label><input name=\"mdns\" value=\"");
  page += htmlEscape(mdnsName);
  page += F("\"><h2>Admin</h2><label>Admin User</label><input name=\"admin_user\" value=\"");
  page += htmlEscape(adminUser);
  page += F("\"><label>Admin Password</label><input name=\"admin_pass\" type=\"password\" placeholder=\"blank keeps current password\">");
  page += F("<h2>n8n / Notifications</h2><label>Event Webhook URL</label><input name=\"event_url\" value=\"");
  page += htmlEscape(eventWebhookUrl);
  page += F("\"><label>Event Webhook Token</label><input name=\"event_token\" type=\"password\" placeholder=\"blank keeps current token\">");
  page += F("<label>Backup ntfy URL</label><input name=\"backup_url\" value=\"");
  page += htmlEscape(backupNtfyUrl);
  page += F("\"><label>Backup ntfy Token</label><input name=\"backup_token\" type=\"password\" placeholder=\"blank clears token for ntfy.sh, otherwise keeps current token\">");
  page += F("<label>Command Poll URL</label><input name=\"cmd_url\" value=\"");
  page += htmlEscape(commandPollUrl);
  page += F("\"><label>Command Poll Token</label><input name=\"cmd_token\" type=\"password\" placeholder=\"blank uses current token\">");
  page += F("<label>Device ID</label><input name=\"cmd_device\" value=\"");
  page += htmlEscape(commandDeviceId);
  page += F("\"><p class=\"hint\">Save reboots the ESP32 so WiFi/admin changes take effect cleanly.</p><button type=\"submit\">Save Settings & Reboot</button></form>");
  page += F("<form class=\"box\" method=\"POST\" action=\"/factory-reset\" onsubmit=\"return confirm('Factory reset ESP32 settings?')\"><h2>Factory Reset</h2>");
  page += F("<p class=\"hint\">Clears saved WiFi, admin, webhook, and command-poll settings, then reboots to first-day defaults.</p>");
  page += F("<input name=\"confirm\" value=\"RESET\"><button class=\"danger\" type=\"submit\">Factory Reset</button></form>");
  page += F("</main></body></html>");
  server.send(200, "text/html", page);
}

void handleSaveSettings() {
  if (!requireAdmin()) {
    return;
  }

  prefs.begin("diaphon", false);
  putIfArg(prefs, "sta_ssid", "sta_ssid", staSsid);
  putIfArg(prefs, "sta_pass", "sta_pass", staPass, true);
  putIfArg(prefs, "ap_ssid", "ap_ssid", apSsid);
  if (server.hasArg("ap_pass")) {
    String value = server.arg("ap_pass");
    value.trim();
    if (value.length() >= 8) {
      apPass = value;
      prefs.putString("ap_pass", apPass);
    }
  }
  putIfArg(prefs, "mdns", "mdns", mdnsName);
  putIfArg(prefs, "admin_user", "admin_user", adminUser);
  putIfArg(prefs, "admin_pass", "admin_pass", adminPass, true);
  putIfArg(prefs, "event_url", "event_url", eventWebhookUrl);
  putIfArg(prefs, "event_token", "event_token", eventWebhookToken, true);
  putIfArg(prefs, "backup_url", "backup_url", backupNtfyUrl);
  if (server.hasArg("backup_token")) {
    String value = server.arg("backup_token");
    value.trim();
    if (value.length() > 0) {
      backupNtfyToken = value;
      prefs.putString("backup_token", backupNtfyToken);
    } else if (backupNtfyUrl.indexOf("ntfy.sh/") >= 0) {
      backupNtfyToken = "";
      prefs.putString("backup_token", backupNtfyToken);
    }
  }
  putIfArg(prefs, "cmd_url", "cmd_url", commandPollUrl);
  putIfArg(prefs, "cmd_token", "cmd_token", commandPollToken, true);
  putIfArg(prefs, "cmd_device", "cmd_device", commandDeviceId);
  prefs.end();

  server.send(200, "text/plain", "Settings saved. Rebooting...");
  delay(500);
  ESP.restart();
}

void handleFactoryReset() {
  if (!requireAdmin()) {
    return;
  }
  if (!server.hasArg("confirm") || server.arg("confirm") != "RESET") {
    server.send(400, "text/plain", "Type RESET to confirm.");
    return;
  }
  prefs.begin("diaphon", false);
  prefs.clear();
  prefs.end();
  server.send(200, "text/plain", "Factory settings restored. Rebooting...");
  delay(500);
  ESP.restart();
}

void handleOpen() {
  if (!requireAdmin()) {
    return;
  }
  pulseRelay("web");
  server.send(200, "application/json", "{\"ok\":true,\"action\":\"open\"}");
}

void handleBuzzer() {
  if (!requireAdmin()) {
    return;
  }
  buzzerTestActive = true;
  buzzerTestOffAtMs = millis() + BUZZER_TEST_MS;
  startChime();
  lastEvent = "buzzer: web";
  server.send(200, "application/json", "{\"ok\":true,\"action\":\"buzzer\"}");
}

void handleSimulateRing() {
  if (!requireAdmin()) {
    return;
  }
  recordRing("web-simulated");
  server.send(200, "application/json", "{\"ok\":true,\"action\":\"simulate-ring\"}");
}

void handleTestWebhook() {
  if (!requireAdmin()) {
    return;
  }
  lastEvent = "webhook: web-test";
  sendEventWebhook("test", true);
  String json = "{";
  json += "\"ok\":true,\"action\":\"test-webhook\",\"code\":";
  json += lastWebhookCode;
  json += ",\"status\":\"";
  json += jsonEscape(lastWebhookStatus);
  json += "\"}";
  server.send(200, "application/json", json);
}

void handleTestBackupNtfy() {
  if (!requireAdmin()) {
    return;
  }
  lastEvent = "backup: web-test";
  sendBackupNtfy("test", "manual backup ntfy test", true);
  String json = "{";
  json += "\"ok\":true,\"action\":\"test-backup\",\"code\":";
  json += lastBackupNtfyCode;
  json += ",\"status\":\"";
  json += jsonEscape(lastBackupNtfyStatus);
  json += "\"}";
  server.send(200, "application/json", json);
}

String selfTestJson() {
  const bool wifiOk = WiFi.status() == WL_CONNECTED;
  const bool webhookReady = eventWebhookUrl.length() > 0 && eventWebhookUrl.indexOf("YOUR_N8N") < 0;
  const bool backupReady = backupNtfyUrl.length() > 0;
  const bool commandReady = commandPollUrl.length() > 0 && commandPollUrl.indexOf("YOUR_N8N") < 0;
  const bool mpuOk = mpuPresent;
  const bool tempOk = dsState == "ok" || dsState == "not_started" || dsState == "converting";

  String json = "{";
  json += "\"ok\":";
  json += ((wifiOk && webhookReady && backupReady && commandReady && mpuOk) ? "true" : "false");
  json += ",\"firmware\":\"";
  json += FW_VERSION;
  json += "\",\"checks\":[";
  json += "{\"name\":\"home_wifi\",\"ok\":";
  json += (wifiOk ? "true" : "false");
  json += ",\"detail\":\"";
  json += jsonEscape(ipSummary());
  json += "\"},";
  json += "{\"name\":\"event_webhook_config\",\"ok\":";
  json += (webhookReady ? "true" : "false");
  json += ",\"detail\":\"";
  json += jsonEscape(lastWebhookStatus);
  json += "\"},";
  json += "{\"name\":\"backup_ntfy_config\",\"ok\":";
  json += (backupReady ? "true" : "false");
  json += ",\"detail\":\"";
  json += jsonEscape(lastBackupNtfyStatus);
  json += "\"},";
  json += "{\"name\":\"remote_command_poll\",\"ok\":";
  json += ((commandReady && lastCommandPollCode != 401) ? "true" : "false");
  json += ",\"detail\":\"";
  json += String(lastCommandPollCode);
  json += " ";
  json += jsonEscape(lastCommandPollStatus);
  json += "\"},";
  json += "{\"name\":\"mpu6050\",\"ok\":";
  json += (mpuOk ? "true" : "false");
  json += ",\"detail\":\"motion ";
  json += motionScore;
  json += "\"},";
  json += "{\"name\":\"ds18b20\",\"ok\":";
  json += (tempOk ? "true" : "false");
  json += ",\"detail\":\"";
  json += jsonEscape(dsState);
  json += "\"},";
  json += "{\"name\":\"free_heap\",\"ok\":";
  json += (ESP.getFreeHeap() > 60000 ? "true" : "false");
  json += ",\"detail\":\"";
  json += ESP.getFreeHeap();
  json += " bytes\"}";
  json += "]}";
  return json;
}

void handleSelfTest() {
  if (!requireAdmin()) {
    return;
  }
  server.send(200, "application/json", selfTestJson());
}

void handleDiagnosticsPage() {
  if (!requireAdmin()) {
    return;
  }
  static const char page[] PROGMEM = R"HTML(
<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>Diaphon Diagnostics</title>
  <style>
    :root { color-scheme: dark; font-family: Arial, sans-serif; }
    body { margin: 0; background: #111; color: #f4f4f4; }
    main { max-width: 760px; margin: 0 auto; padding: 20px; }
    button { border: 0; border-radius: 8px; padding: 13px 16px; margin: 8px 8px 8px 0; color: white; background: #276ef1; font-size: 16px; }
    button.danger { background: #c83232; }
    a { color: #8ab4ff; }
    pre { white-space: pre-wrap; word-break: break-word; background: #050505; border: 1px solid #333; border-radius: 8px; padding: 12px; }
  </style>
</head>
<body>
<main>
  <h1>Diagnostics</h1>
  <p><a href="/">Dashboard</a> | <a href="/settings">Settings</a> | <a href="/update">OTA</a></p>
  <button onclick="run('/self-test','GET')">Self Test</button>
  <button onclick="run('/test-webhook','POST')">Test ntfy/n8n</button>
  <button onclick="run('/test-backup','POST')">Test Backup ntfy</button>
  <button onclick="run('/simulate-ring','POST')">Simulate Ring</button>
  <button onclick="run('/buzzer','POST')">Buzzer</button>
  <button class="danger" onclick="run('/open','POST')">Relay Open Test</button>
  <pre id="out">Ready.</pre>
</main>
<script>
async function run(path, method) {
  const out = document.getElementById('out');
  out.textContent = 'Running ' + path + '...';
  try {
    const res = await fetch(path, { method, credentials: 'same-origin', cache: 'no-store' });
    const text = await res.text();
    try { out.textContent = JSON.stringify(JSON.parse(text), null, 2); }
    catch { out.textContent = text; }
  } catch (err) {
    out.textContent = 'Network error: ' + err.message;
  }
}
</script>
</body>
</html>
)HTML";
  server.send(200, "text/html", page);
}

void handleUpdatePage() {
  if (!requireAdmin()) {
    return;
  }
  static const char page[] PROGMEM = R"HTML(
<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>Diaphon OTA</title>
  <style>
    :root { color-scheme: dark; font-family: Arial, sans-serif; }
    body { margin: 0; background: #111; color: #f4f4f4; }
    main { max-width: 560px; margin: 0 auto; padding: 24px; }
    .box { border: 1px solid #333; border-radius: 8px; padding: 16px; background: #191919; }
    input, button { width: 100%; box-sizing: border-box; margin-top: 12px; font-size: 16px; }
    input { border: 1px solid #444; border-radius: 8px; padding: 12px; background: #050505; color: white; }
    button { border: 0; border-radius: 8px; padding: 14px; color: white; background: #276ef1; }
    a { color: #8ab4ff; }
  </style>
</head>
<body>
<main>
  <h1>OTA Update</h1>
  <div class="box">
    <p>Upload the compiled ESP32 firmware <code>.bin</code>. Use this only from LAN or VPN.</p>
    <form method="POST" action="/update" enctype="multipart/form-data">
      <input type="file" name="firmware" accept=".bin">
      <button type="submit">Upload Firmware</button>
    </form>
  </div>
  <p><a href="/">Back</a></p>
</main>
</body>
</html>
)HTML";
  server.send(200, "text/html", page);
}

void handleUpdateUpload() {
  if (!server.authenticate(adminUser.c_str(), adminPass.c_str())) {
    return;
  }

  HTTPUpload &upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    Serial.printf("[ota] start: %s\n", upload.filename.c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      Update.printError(Serial);
    }
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      Update.printError(Serial);
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (Update.end(true)) {
      Serial.printf("[ota] success: %u bytes\n", upload.totalSize);
    } else {
      Update.printError(Serial);
    }
  }
}

void handleUpdateDone() {
  if (!requireAdmin()) {
    return;
  }
  const bool ok = !Update.hasError();
  server.sendHeader("Connection", "close");
  server.send(ok ? 200 : 500, "text/plain", ok ? "OTA OK. Rebooting..." : "OTA FAILED");
  if (ok) {
    delay(500);
    ESP.restart();
  }
}

void handlePing() {
  sendNoCacheHeaders();
  server.send(200, "text/plain", "diaphon ok");
}

void handleLogout() {
  sendNoCacheHeaders();
  server.sendHeader("WWW-Authenticate", "Basic realm=\"Diaphon\"");
  server.send(401, "text/plain", "Logged out. Close this tab or cancel the login prompt.");
}

void handleNotFound() {
  server.send(404, "application/json", "{\"ok\":false,\"error\":\"not_found\"}");
}

void startWifi() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);

  IPAddress apIp(192, 168, 4, 1);
  IPAddress apGateway(192, 168, 4, 1);
  IPAddress apSubnet(255, 255, 255, 0);
  WiFi.softAPConfig(apIp, apGateway, apSubnet);

  bool apStarted = false;
  if (apPass.length() >= 8) {
    apStarted = WiFi.softAP(apSsid.c_str(), apPass.c_str());
  } else {
    apStarted = WiFi.softAP(apSsid.c_str());
  }
  Serial.printf("[wifi] AP %s %s\n", apStarted ? "started" : "failed",
                WiFi.softAPIP().toString().c_str());

  if (staSsid.length() > 0) {
    WiFi.begin(staSsid.c_str(), staPass.c_str());
    Serial.printf("[wifi] STA connecting to %s\n", staSsid.c_str());
  }

  Serial.print("[wifi] ");
  Serial.println(ipSummary());

  if (mdnsName.length() > 0 && MDNS.begin(mdnsName.c_str())) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("[mdns] http://%s.local\n", mdnsName.c_str());
  }
}

void startServer() {
  server.on("/ping", HTTP_GET, handlePing);
  server.on("/logout", HTTP_GET, handleLogout);
  server.on("/", HTTP_GET, handleRoot);
  server.on("/status", HTTP_GET, handleStatus);
  server.on("/config", HTTP_GET, handleConfig);
  server.on("/settings", HTTP_GET, handleSettingsPage);
  server.on("/settings", HTTP_POST, handleSaveSettings);
  server.on("/diagnostics", HTTP_GET, handleDiagnosticsPage);
  server.on("/self-test", HTTP_GET, handleSelfTest);
  server.on("/open", HTTP_POST, handleOpen);
  server.on("/buzzer", HTTP_POST, handleBuzzer);
  server.on("/simulate-ring", HTTP_POST, handleSimulateRing);
  server.on("/test-webhook", HTTP_POST, handleTestWebhook);
  server.on("/test-backup", HTTP_POST, handleTestBackupNtfy);
  server.on("/update", HTTP_GET, handleUpdatePage);
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.on("/factory-reset", HTTP_POST, handleFactoryReset);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("[web] server started");
}

void pollRingInput() {
  static uint32_t lastPollMs = 0;
  const uint32_t now = millis();
  if (now - lastPollMs < STATUS_POLL_MS) {
    return;
  }
  lastPollMs = now;

  const bool ringActive = readActive(PIN_RING_IN, RING_ACTIVE_LOW);
  if (ringActive && !previousRingActive && now - lastRingMs > RING_DEBOUNCE_MS) {
    recordRing("gpio");
  }
  previousRingActive = ringActive;
}

void serviceRelay() {
  if (relayActive && millis() >= relayOffAtMs) {
    setRelay(false);
    Serial.println("[unlock] relay off");
  }
}

void serviceMic() {
  const uint32_t now = millis();
  const bool micActive = readActive(PIN_MIC_DO, MIC_ACTIVE_LOW);
  if (micActive && !previousMicActive && now - lastMicMs > MIC_DEBOUNCE_MS) {
    lastMicMs = now;
    micCount++;
    lastEvent = "sound: mic";
    Serial.printf("[mic] count=%lu\n", static_cast<unsigned long>(micCount));
  }
  previousMicActive = micActive;
}

void serviceBuzzer() {
  const uint32_t now = millis();
  const bool ringActive = readActive(PIN_RING_IN, RING_ACTIVE_LOW);
  const bool testActive = buzzerTestActive && buzzerTestOffAtMs > 0 && now < buzzerTestOffAtMs;

  if (!ringActive && !testActive && !chimeRunning) {
    noTone(PIN_BUZZER);
    return;
  }

  if (buzzerTestActive && buzzerTestOffAtMs > 0 && now >= buzzerTestOffAtMs) {
    buzzerTestActive = false;
    buzzerTestOffAtMs = 0;
  }

  if (!chimeRunning) {
    startChime();
  }

  if (chimeStepStartedMs == 0 ||
      now - chimeStepStartedMs >= CHIME_DURATIONS_MS[chimeStep]) {
    if (chimeStepStartedMs != 0) {
      chimeStep++;
    }

    if (chimeStep >= CHIME_STEP_COUNT) {
      if (ringActive || testActive) {
        chimeStep = 0;
      } else {
        chimeRunning = false;
        noTone(PIN_BUZZER);
        return;
      }
    }

    chimeStepStartedMs = now;
    if (CHIME_FREQS[chimeStep] > 0) {
      tone(PIN_BUZZER, CHIME_FREQS[chimeStep]);
    } else {
      noTone(PIN_BUZZER);
    }
  }
}

void serviceIndicators() {
  const uint32_t now = millis();

  if (ringLedOffAtMs > 0 && now >= ringLedOffAtMs) {
    ringLedOffAtMs = 0;
    digitalWrite(PIN_RING_LED, LOW);
  }

  if (WiFi.status() == WL_CONNECTED) {
    digitalWrite(PIN_WIFI_LED, HIGH);
    wifiLedState = true;
    return;
  }

  if (now - wifiLedLastToggleMs >= 1000) {
    wifiLedLastToggleMs = now;
    wifiLedState = !wifiLedState;
    digitalWrite(PIN_WIFI_LED, wifiLedState ? HIGH : LOW);
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(PIN_RING_IN, INPUT_PULLUP);
  pinMode(PIN_REED, INPUT_PULLUP);
  pinMode(PIN_MIC_DO, INPUT_PULLUP);
  pinMode(PIN_DS18B20, OUTPUT_OPEN_DRAIN);
  digitalWrite(PIN_DS18B20, HIGH);
  digitalWrite(PIN_RELAY, RELAY_ACTIVE_HIGH ? LOW : HIGH);
  pinMode(PIN_RELAY, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_WIFI_LED, OUTPUT);
  pinMode(PIN_RING_LED, OUTPUT);

  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_WIFI_LED, LOW);
  digitalWrite(PIN_RING_LED, LOW);
  setRelay(false);

  Serial.println();
  Serial.println("[boot] Smart Intercom ESP32-S3");
  loadConfig();
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  initMpu();
  startWifi();
  startServer();
  beep(1, 80, 0);
}

void loop() {
  server.handleClient();
  pollRingInput();
  serviceMic();
  serviceTemperature();
  serviceMpu();
  serviceRemoteCommandPoll();
  serviceBackupOpenCommandPoll();
  serviceRelay();
  serviceIndicators();
  serviceBuzzer();
}
