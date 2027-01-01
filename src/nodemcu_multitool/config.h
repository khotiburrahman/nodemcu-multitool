#pragma once
#include <Arduino.h>
#include <LittleFS.h>

// Mapping pin NodeMCU ESP8266 yang aman saat boot
#define PIN_D1 D1  // GPIO5
#define PIN_D2 D2  // GPIO4
#define PIN_D5 D5  // GPIO14
#define PIN_D6 D6  // GPIO12
// UART B860H menggunakan Serial.swap(): D7 (GPIO13/RX), D8 (GPIO15/TX)

#define NUM_CTRL_PINS 4
static const uint8_t CTRL_GPIO[NUM_CTRL_PINS] = {PIN_D1, PIN_D2, PIN_D5, PIN_D6};
static const char* CTRL_NAME[NUM_CTRL_PINS] = {"D1", "D2", "D5", "D6"};

#define CONFIG_PATH "/config.json"

struct PinConfig {
  bool state;
  bool activeLow;
  char mode[12];      // "manual", "sholat", "jadwal", "watchdog"
  int16_t offsetMin;
  uint16_t durationMin;
  char onTime[6];     // "HH:MM"
  char offTime[6];    // "HH:MM"
  uint16_t autoOffSec; // 0 = nonaktif
  uint8_t daysMask;   // bit0=Min .. bit6=Sab (tm_wday), default 0x7F
};

struct AppConfig {
  char staSsid[33];
  char staPass[65];
  char apSsid[33];
  char apPass[65];
  char ntpServer[64];
  int8_t tzOffset;
  float latitude;
  float longitude;
  uint32_t uartBaud;
  bool wdEnabled;
  char wdIp[32];
  char wdPin[4];
  uint16_t wdIntervalSec;
  uint8_t wdMaxFail;
  uint16_t wdResetSec;
  // Buzzer
  char bzPin[4];        // "", "D1", "D2", "D5", "D6"
  bool bzPassive;       // false=aktif (HIGH/LOW), true=pasif (tone)
  uint16_t bzFreq;      // Hz (untuk pasif)
  uint16_t bzOnMs;      // durasi bunyi (ms)
  uint16_t bzOffMs;     // jeda antar bunyi (ms)
  uint8_t bzCntSholat;  // jumlah bip saat waktu sholat
  uint8_t bzCntJadwal;  // jumlah bip saat jadwal aktif
  uint8_t bzCntOther;   // jumlah bip pemicu lain / tes
  // Tombol FLASH (GPIO0)
  char btnAction[12];   // "mute", "toggle_D1".."toggle_D6", "none"
  // mDNS
  char mdnsName[32];    // default "nodemcu"
  // Auto-hapus log OTA
  uint16_t otaMaxDays;    // 0 = nonaktif
  uint16_t otaMaxEntries; // 0 = nonaktif
  PinConfig pins[NUM_CTRL_PINS];
};

AppConfig cfg;
static unsigned long pinOnMs[NUM_CTRL_PINS] = {0, 0, 0, 0};

inline int pinIndexByName(const char* name) {
  if (!name || !name[0]) return -1;
  for (int i = 0; i < NUM_CTRL_PINS; i++) {
    if (strcmp(CTRL_NAME[i], name) == 0) return i;
  }
  return -1;
}

inline void setPinState(int idx, bool on) {
  if (idx < 0 || idx >= NUM_CTRL_PINS) return;
  bool prev = cfg.pins[idx].state;
  cfg.pins[idx].state = on;
  if (on && !prev) {
    pinOnMs[idx] = millis();
  } else if (!on) {
    pinOnMs[idx] = 0;
  }
  bool level = cfg.pins[idx].activeLow ? !on : on;
  digitalWrite(CTRL_GPIO[idx], level ? HIGH : LOW);
}

inline void initDefaultConfig() {
  memset(&cfg, 0, sizeof(cfg));
  strlcpy(cfg.apSsid, "NodeMCU-Tool", sizeof(cfg.apSsid));
  strlcpy(cfg.ntpServer, "192.168.1.1", sizeof(cfg.ntpServer));
  cfg.tzOffset = 7;
  cfg.latitude = 0.5071f;
  cfg.longitude = 101.4478f;
  cfg.uartBaud = 115200;
  cfg.wdEnabled = false;
  strlcpy(cfg.wdIp, "192.168.1.1", sizeof(cfg.wdIp));
  strlcpy(cfg.wdPin, "D5", sizeof(cfg.wdPin));
  cfg.wdIntervalSec = 60;
  cfg.wdMaxFail = 3;
  cfg.wdResetSec = 5;

  strlcpy(cfg.bzPin, "", sizeof(cfg.bzPin));
  cfg.bzPassive = false;
  cfg.bzFreq = 2000;
  cfg.bzOnMs = 150;
  cfg.bzOffMs = 150;
  cfg.bzCntSholat = 3;
  cfg.bzCntJadwal = 2;
  cfg.bzCntOther = 1;

  strlcpy(cfg.btnAction, "mute", sizeof(cfg.btnAction));
  strlcpy(cfg.mdnsName, "nodemcu", sizeof(cfg.mdnsName));
  cfg.otaMaxDays = 30;
  cfg.otaMaxEntries = 20;

  for (int i = 0; i < NUM_CTRL_PINS; i++) {
    cfg.pins[i].state = false;
    cfg.pins[i].activeLow = false;
    strlcpy(cfg.pins[i].mode, "manual", sizeof(cfg.pins[i].mode));
    cfg.pins[i].offsetMin = -10;
    cfg.pins[i].durationMin = 15;
    strlcpy(cfg.pins[i].onTime, "06:00", sizeof(cfg.pins[i].onTime));
    strlcpy(cfg.pins[i].offTime, "18:00", sizeof(cfg.pins[i].offTime));
    cfg.pins[i].autoOffSec = 0;
    cfg.pins[i].daysMask = 0x7F; // Semua hari aktif
  }
}

// Helper JSON sederhana tanpa library eksternal
inline String jsonEscape(const char* s) {
  String out;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') out += '\\';
    out += *s;
  }
  return out;
}

inline bool extractJsonStr(const String& json, const char* key, char* dst, size_t dstLen) {
  String pat = String("\"") + key + "\"";
  int p = json.indexOf(pat);
  if (p < 0) return false;
  p = json.indexOf(':', p + pat.length());
  if (p < 0) return false;
  p++;
  while (p < (int)json.length() && (json[p] == ' ' || json[p] == '\t')) p++;
  if (p >= (int)json.length() || json[p] != '"') return false;
  p++;
  size_t i = 0;
  while (p < (int)json.length() && json[p] != '"' && i + 1 < dstLen) {
    if (json[p] == '\\' && p + 1 < (int)json.length()) p++;
    dst[i++] = json[p++];
  }
  dst[i] = '\0';
  return true;
}

inline bool extractJsonNum(const String& json, const char* key, double& out) {
  String pat = String("\"") + key + "\"";
  int p = json.indexOf(pat);
  if (p < 0) return false;
  p = json.indexOf(':', p + pat.length());
  if (p < 0) return false;
  p++;
  while (p < (int)json.length() && (json[p] == ' ' || json[p] == '\t')) p++;
  int e = p;
  while (e < (int)json.length() && (isdigit(json[e]) || json[e] == '-' || json[e] == '.')) e++;
  if (e == p) return false;
  out = json.substring(p, e).toDouble();
  return true;
}

inline bool extractJsonBool(const String& json, const char* key, bool& out) {
  String pat = String("\"") + key + "\"";
  int p = json.indexOf(pat);
  if (p < 0) return false;
  p = json.indexOf(':', p + pat.length());
  if (p < 0) return false;
  p++;
  while (p < (int)json.length() && (json[p] == ' ' || json[p] == '\t')) p++;
  if (json.startsWith("true", p)) { out = true; return true; }
  if (json.startsWith("false", p)) { out = false; return true; }
  return false;
}

inline String configToJson(bool includePass = true) {
  String j = "{";
  j += "\"staS\":\"" + jsonEscape(cfg.staSsid) + "\",";
  if (includePass) j += "\"staP\":\"" + jsonEscape(cfg.staPass) + "\",";
  j += "\"apS\":\"" + jsonEscape(cfg.apSsid) + "\",";
  if (includePass) j += "\"apP\":\"" + jsonEscape(cfg.apPass) + "\",";
  j += "\"ntp\":\"" + jsonEscape(cfg.ntpServer) + "\",";
  j += "\"tz\":" + String(cfg.tzOffset) + ",";
  j += "\"lat\":" + String(cfg.latitude, 4) + ",";
  j += "\"lon\":" + String(cfg.longitude, 4) + ",";
  j += "\"baud\":" + String(cfg.uartBaud) + ",";
  j += "\"wdEn\":" + String(cfg.wdEnabled ? "true" : "false") + ",";
  j += "\"wdIp\":\"" + jsonEscape(cfg.wdIp) + "\",";
  j += "\"wdPin\":\"" + jsonEscape(cfg.wdPin) + "\",";
  j += "\"wdInt\":" + String(cfg.wdIntervalSec) + ",";
  j += "\"wdMax\":" + String(cfg.wdMaxFail) + ",";
  j += "\"wdRst\":" + String(cfg.wdResetSec) + ",";
  j += "\"bzPin\":\"" + jsonEscape(cfg.bzPin) + "\",";
  j += "\"bzPas\":" + String(cfg.bzPassive ? "true" : "false") + ",";
  j += "\"bzFreq\":" + String(cfg.bzFreq) + ",";
  j += "\"bzOn\":" + String(cfg.bzOnMs) + ",";
  j += "\"bzOff\":" + String(cfg.bzOffMs) + ",";
  j += "\"bzSh\":" + String(cfg.bzCntSholat) + ",";
  j += "\"bzJd\":" + String(cfg.bzCntJadwal) + ",";
  j += "\"bzOt\":" + String(cfg.bzCntOther) + ",";
  j += "\"btnAct\":\"" + jsonEscape(cfg.btnAction) + "\",";
  j += "\"mdns\":\"" + jsonEscape(cfg.mdnsName) + "\",";
  j += "\"otaDays\":" + String(cfg.otaMaxDays) + ",";
  j += "\"otaMax\":" + String(cfg.otaMaxEntries) + ",";
  j += "\"pins\":{";
  for (int i = 0; i < NUM_CTRL_PINS; i++) {
    if (i) j += ",";
    j += String("\"") + CTRL_NAME[i] + "\":{";
    j += "\"on\":" + String(cfg.pins[i].state ? "true" : "false") + ",";
    j += "\"alow\":" + String(cfg.pins[i].activeLow ? "true" : "false") + ",";
    j += "\"mode\":\"" + String(cfg.pins[i].mode) + "\",";
    j += "\"off\":" + String(cfg.pins[i].offsetMin) + ",";
    j += "\"dur\":" + String(cfg.pins[i].durationMin) + ",";
    j += "\"onT\":\"" + jsonEscape(cfg.pins[i].onTime) + "\",";
    j += "\"offT\":\"" + jsonEscape(cfg.pins[i].offTime) + "\",";
    j += "\"aOff\":" + String(cfg.pins[i].autoOffSec) + ",";
    j += "\"days\":" + String(cfg.pins[i].daysMask) + "}";
  }
  j += "}}";
  return j;
}

inline void saveConfig() {
  File f = LittleFS.open(CONFIG_PATH, "w");
  if (!f) return;
  f.print(configToJson(true));
  f.close();
}

inline void applyConfigJson(const String& j) {
  double n;
  bool b;
  extractJsonStr(j, "staS", cfg.staSsid, sizeof(cfg.staSsid));
  extractJsonStr(j, "staP", cfg.staPass, sizeof(cfg.staPass));
  extractJsonStr(j, "apS", cfg.apSsid, sizeof(cfg.apSsid));
  extractJsonStr(j, "apP", cfg.apPass, sizeof(cfg.apPass));
  extractJsonStr(j, "ntp", cfg.ntpServer, sizeof(cfg.ntpServer));
  if (extractJsonNum(j, "tz", n)) cfg.tzOffset = (int8_t)n;
  if (extractJsonNum(j, "lat", n)) cfg.latitude = (float)n;
  if (extractJsonNum(j, "lon", n)) cfg.longitude = (float)n;
  if (extractJsonNum(j, "baud", n)) cfg.uartBaud = (uint32_t)n;
  if (extractJsonBool(j, "wdEn", b)) cfg.wdEnabled = b;
  extractJsonStr(j, "wdIp", cfg.wdIp, sizeof(cfg.wdIp));
  extractJsonStr(j, "wdPin", cfg.wdPin, sizeof(cfg.wdPin));
  if (extractJsonNum(j, "wdInt", n)) cfg.wdIntervalSec = (uint16_t)n;
  if (extractJsonNum(j, "wdMax", n)) cfg.wdMaxFail = (uint8_t)n;
  if (extractJsonNum(j, "wdRst", n)) cfg.wdResetSec = (uint16_t)n;

  extractJsonStr(j, "bzPin", cfg.bzPin, sizeof(cfg.bzPin));
  if (extractJsonBool(j, "bzPas", b)) cfg.bzPassive = b;
  if (extractJsonNum(j, "bzFreq", n)) cfg.bzFreq = (uint16_t)constrain((int)n, 100, 10000);
  if (extractJsonNum(j, "bzOn", n)) cfg.bzOnMs = (uint16_t)constrain((int)n, 20, 5000);
  if (extractJsonNum(j, "bzOff", n)) cfg.bzOffMs = (uint16_t)constrain((int)n, 20, 5000);
  if (extractJsonNum(j, "bzSh", n)) cfg.bzCntSholat = (uint8_t)constrain((int)n, 0, 20);
  if (extractJsonNum(j, "bzJd", n)) cfg.bzCntJadwal = (uint8_t)constrain((int)n, 0, 20);
  if (extractJsonNum(j, "bzOt", n)) cfg.bzCntOther = (uint8_t)constrain((int)n, 0, 20);

  extractJsonStr(j, "btnAct", cfg.btnAction, sizeof(cfg.btnAction));
  extractJsonStr(j, "mdns", cfg.mdnsName, sizeof(cfg.mdnsName));
  if (extractJsonNum(j, "otaDays", n)) cfg.otaMaxDays = (uint16_t)max(0, (int)n);
  if (extractJsonNum(j, "otaMax", n)) cfg.otaMaxEntries = (uint16_t)max(0, (int)n);

  for (int i = 0; i < NUM_CTRL_PINS; i++) {
    String key = String("\"") + CTRL_NAME[i] + "\":{";
    int p = j.indexOf(key);
    if (p >= 0) {
      int e = j.indexOf('}', p);
      if (e > p) {
        String sub = j.substring(p, e + 1);
        extractJsonStr(sub, "mode", cfg.pins[i].mode, sizeof(cfg.pins[i].mode));
        if (extractJsonNum(sub, "off", n)) cfg.pins[i].offsetMin = (int16_t)n;
        if (extractJsonNum(sub, "dur", n)) cfg.pins[i].durationMin = (uint16_t)n;
        if (extractJsonBool(sub, "on", b)) cfg.pins[i].state = b;
        if (extractJsonBool(sub, "alow", b)) cfg.pins[i].activeLow = b;
        extractJsonStr(sub, "onT", cfg.pins[i].onTime, sizeof(cfg.pins[i].onTime));
        extractJsonStr(sub, "offT", cfg.pins[i].offTime, sizeof(cfg.pins[i].offTime));
        if (extractJsonNum(sub, "aOff", n)) cfg.pins[i].autoOffSec = (uint16_t)max(0, (int)n);
        if (extractJsonNum(sub, "days", n)) cfg.pins[i].daysMask = (uint8_t)((int)n & 0x7F);
      }
    }
  }
}

inline void loadConfig() {
  initDefaultConfig();
  if (!LittleFS.begin()) return;
  if (!LittleFS.exists(CONFIG_PATH)) {
    saveConfig();
    return;
  }
  File f = LittleFS.open(CONFIG_PATH, "r");
  if (!f) return;
  String j = f.readString();
  f.close();
  applyConfigJson(j);
}

inline void initPins() {
  for (int i = 0; i < NUM_CTRL_PINS; i++) {
    pinMode(CTRL_GPIO[i], OUTPUT);
    setPinState(i, cfg.pins[i].state);
  }
}
