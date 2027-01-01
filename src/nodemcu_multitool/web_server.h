#pragma once
#include <ESP8266WebServer.h>
#include <Updater.h>
#include <time.h>
#include "config.h"
#include "wifi_ntp.h"
#include "prayer_nu.h"
#include "gpio_scheduler.h"
#include "watchdog.h"
#include "uart_bridge.h"
#include "web_ui.h"

#define OTA_LOG_PATH "/ota_log.txt"

static ESP8266WebServer server(80);
static String lastOtaErr = "";

// Format baris log: epoch|YYYY-MM-DD HH:MM:SS|STATUS|PESAN
inline void pruneOtaLog() {
  if (!LittleFS.exists(OTA_LOG_PATH)) return;
  File f = LittleFS.open(OTA_LOG_PATH, "r");
  if (!f) return;

  String lines[64];
  int cnt = 0;
  time_t now = time(nullptr);
  long maxAge = (cfg.otaMaxDays > 0 && now > 1700000000) ? ((long)cfg.otaMaxDays * 86400L) : 0;

  while (f.available()) {
    String ln = f.readStringUntil('\n');
    ln.trim();
    if (!ln.length()) continue;
    if (maxAge > 0) {
      int sep = ln.indexOf('|');
      if (sep > 0) {
        long ep = ln.substring(0, sep).toInt();
        if (ep > 1700000000 && (now - ep) > maxAge) continue;
      }
    }
    if (cnt < 64) {
      lines[cnt++] = ln;
    } else {
      for (int i = 1; i < 64; i++) lines[i - 1] = lines[i];
      lines[63] = ln;
    }
  }
  f.close();

  int start = 0;
  if (cfg.otaMaxEntries > 0 && cnt > cfg.otaMaxEntries) {
    start = cnt - cfg.otaMaxEntries;
  }

  File w = LittleFS.open(OTA_LOG_PATH, "w");
  if (!w) return;
  for (int i = start; i < cnt; i++) {
    w.println(lines[i]);
  }
  w.close();
}

inline void appendOtaLog(bool ok, const String& msg) {
  time_t now = time(nullptr);
  char ts[24] = "NTP Belum Sync";
  if (now > 1700000000) {
    struct tm* t = localtime(&now);
    if (t) {
      snprintf(ts, sizeof(ts), "%04d-%02d-%02d %02d:%02d:%02d",
               t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
               t->tm_hour, t->tm_min, t->tm_sec);
    }
  }
  String clean = msg;
  clean.replace("\r", " ");
  clean.replace("\n", " ");
  clean.replace("|", "/");

  File f = LittleFS.open(OTA_LOG_PATH, "a");
  if (f) {
    f.print((long)(now > 1700000000 ? now : 0));
    f.print('|');
    f.print(ts);
    f.print('|');
    f.print(ok ? "OK" : "GAGAL");
    f.print('|');
    f.println(clean.length() ? clean : (ok ? "Update selesai, reboot" : "Error tidak diketahui"));
    f.close();
  }
  pruneOtaLog();
}

inline String readOtaLogText() {
  if (!LittleFS.exists(OTA_LOG_PATH)) return "";
  File f = LittleFS.open(OTA_LOG_PATH, "r");
  if (!f) return "";
  String out = f.readString();
  f.close();
  return out;
}

inline String buildStateJson() {
  time_t now = time(nullptr);
  struct tm* t = localtime(&now);
  int curMin = t ? (t->tm_hour * 60 + t->tm_min) : 0;
  int nextIdx = getNextPrayerIndex(curMin);
  int nextDiffMin = ptCache.mins[nextIdx] - curMin;
  if (nextDiffMin <= 0) nextDiffMin += 1440;
  long nextEpoch = (long)now + (long)nextDiffMin * 60L - (t ? t->tm_sec : 0);

  char dateBuf[24] = "Menunggu NTP";
  if (now > 1700000000 && t) {
    snprintf(dateBuf, sizeof(dateBuf), "%02d-%02d-%04d", t->tm_mday, t->tm_mon + 1, t->tm_year + 1900);
  }

  String j;
  j.reserve(1280);
  j += "{\"ip\":\"" + getActiveIp() + "\",";
  j += "\"mdns\":\"" + jsonEscape(cfg.mdnsName) + "\",";
  j += "\"staOk\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") + ",";
  j += "\"wifi\":\"" + String(WiFi.status() == WL_CONNECTED ? ("STA: " + WiFi.SSID()) : "AP Only") + "\",";
  j += "\"ntpSync\":" + String(ntpSynced ? "true" : "false") + ",";
  j += "\"date\":\"" + String(dateBuf) + "\",";
  j += "\"baud\":" + String(cfg.uartBaud) + ",";
  j += "\"nextName\":\"" + String(PRAYER_NAMES[nextIdx]) + "\",";
  j += "\"nextSec\":" + String(nextEpoch) + ",";
  j += "\"prayers\":{";
  for (int i = 0; i < 5; i++) {
    if (i) j += ",";
    j += String("\"") + PRAYER_NAMES[i] + "\":\"" + fmtMin(ptCache.mins[i]) + "\"";
  }
  j += "},\"pins\":{";
  for (int i = 0; i < NUM_CTRL_PINS; i++) {
    if (i) j += ",";
    j += String("\"") + CTRL_NAME[i] + "\":{\"on\":" + (cfg.pins[i].state ? "true" : "false") +
         ",\"alow\":" + (cfg.pins[i].activeLow ? "true" : "false") +
         ",\"mode\":\"" + cfg.pins[i].mode + "\",\"off\":" + cfg.pins[i].offsetMin +
         ",\"dur\":" + cfg.pins[i].durationMin +
         ",\"onT\":\"" + jsonEscape(cfg.pins[i].onTime) + "\"" +
         ",\"offT\":\"" + jsonEscape(cfg.pins[i].offTime) + "\"" +
         ",\"aOff\":" + String(cfg.pins[i].autoOffSec) +
         ",\"days\":" + String(cfg.pins[i].daysMask) + "}";
  }
  j += "},\"bz\":{\"pin\":\"" + jsonEscape(cfg.bzPin) +
       "\",\"pas\":" + String(cfg.bzPassive ? "true" : "false") +
       ",\"freq\":" + String(cfg.bzFreq) +
       ",\"on\":" + String(cfg.bzOnMs) +
       ",\"off\":" + String(cfg.bzOffMs) +
       ",\"sh\":" + String(cfg.bzCntSholat) +
       ",\"jd\":" + String(cfg.bzCntJadwal) +
       ",\"ot\":" + String(cfg.bzCntOther) +
       "},\"wd\":{\"en\":" + String(cfg.wdEnabled ? "true" : "false") +
       ",\"ip\":\"" + jsonEscape(cfg.wdIp) + "\",\"pin\":\"" + cfg.wdPin +
       "\",\"int\":" + cfg.wdIntervalSec + ",\"max\":" + cfg.wdMaxFail +
       ",\"rst\":" + cfg.wdResetSec +
       ",\"online\":" + (wdOnline ? "true" : "false") + ",\"fail\":" + wdFailCount + "},";
  j += "\"sys\":{\"staS\":\"" + jsonEscape(cfg.staSsid) + "\",\"apS\":\"" + jsonEscape(cfg.apSsid) +
       "\",\"apOpen\":" + String(strlen(cfg.apPass) < 8 ? "true" : "false") +
       ",\"ntp\":\"" + jsonEscape(cfg.ntpServer) + "\",\"tz\":" + cfg.tzOffset +
       ",\"lat\":" + String(cfg.latitude, 4) + ",\"lon\":" + String(cfg.longitude, 4) +
       ",\"mdns\":\"" + jsonEscape(cfg.mdnsName) +
       "\",\"btnAct\":\"" + jsonEscape(cfg.btnAction) +
       "\",\"otaDays\":" + String(cfg.otaMaxDays) +
       ",\"otaMax\":" + String(cfg.otaMaxEntries) + "}";
  j += "}";
  return j;
}

inline void setupWebServer() {
  server.on("/", HTTP_GET, []() {
    server.sendHeader("Content-Encoding", "gzip");
    server.sendHeader("Cache-Control", "max-age=86400");
    server.send_P(200, "text/html", (const char*)INDEX_HTML_GZ, INDEX_HTML_GZ_LEN);
  });

  server.on("/api/state", HTTP_GET, []() {
    server.send(200, "application/json", buildStateJson());
  });

  server.on("/api/pin", HTTP_POST, []() {
    String body = server.arg("plain");
    char name[8] = {0};
    bool on = false;
    extractJsonStr(body, "pin", name, sizeof(name));
    extractJsonBool(body, "on", on);
    int idx = pinIndexByName(name);
    if (idx >= 0) setPinState(idx, on);
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/pin/cfg", HTTP_POST, []() {
    String body = server.arg("plain");
    char name[8] = {0};
    extractJsonStr(body, "pin", name, sizeof(name));
    int idx = pinIndexByName(name);
    if (idx >= 0) {
      double n;
      bool b;
      extractJsonStr(body, "mode", cfg.pins[idx].mode, sizeof(cfg.pins[idx].mode));
      if (extractJsonNum(body, "off", n)) cfg.pins[idx].offsetMin = (int16_t)n;
      if (extractJsonNum(body, "dur", n)) cfg.pins[idx].durationMin = (uint16_t)n;
      if (extractJsonBool(body, "alow", b)) {
        cfg.pins[idx].activeLow = b;
        setPinState(idx, cfg.pins[idx].state);
      }
      extractJsonStr(body, "onT", cfg.pins[idx].onTime, sizeof(cfg.pins[idx].onTime));
      extractJsonStr(body, "offT", cfg.pins[idx].offTime, sizeof(cfg.pins[idx].offTime));
      if (extractJsonNum(body, "aOff", n)) cfg.pins[idx].autoOffSec = (uint16_t)max(0, (int)n);
      if (extractJsonNum(body, "days", n)) cfg.pins[idx].daysMask = (uint8_t)((int)n & 0x7F);
      saveConfig();
    }
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/buzzer/cfg", HTTP_POST, []() {
    String body = server.arg("plain");
    double n;
    bool b;
    extractJsonStr(body, "pin", cfg.bzPin, sizeof(cfg.bzPin));
    if (extractJsonBool(body, "pas", b)) cfg.bzPassive = b;
    if (extractJsonNum(body, "freq", n)) cfg.bzFreq = (uint16_t)constrain((int)n, 100, 10000);
    if (extractJsonNum(body, "on", n)) cfg.bzOnMs = (uint16_t)constrain((int)n, 20, 5000);
    if (extractJsonNum(body, "off", n)) cfg.bzOffMs = (uint16_t)constrain((int)n, 20, 5000);
    if (extractJsonNum(body, "sh", n)) cfg.bzCntSholat = (uint8_t)constrain((int)n, 0, 20);
    if (extractJsonNum(body, "jd", n)) cfg.bzCntJadwal = (uint8_t)constrain((int)n, 0, 20);
    if (extractJsonNum(body, "ot", n)) cfg.bzCntOther = (uint8_t)constrain((int)n, 0, 20);
    saveConfig();
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/buzzer/test", HTTP_POST, []() {
    String body = server.arg("plain");
    bool stop = false;
    double n;
    extractJsonBool(body, "stop", stop);
    if (stop) {
      stopBuzzer();
    } else {
      uint8_t cnt = cfg.bzCntOther ? cfg.bzCntOther : 1;
      if (extractJsonNum(body, "cnt", n) && n > 0) cnt = (uint8_t)constrain((int)n, 1, 20);
      startBuzzer(cnt);
    }
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/uart/baud", HTTP_GET, []() {
    uint32_t b = server.arg("v").toInt();
    if (b >= 1200 && b <= 921600) {
      applyUartBaud(b);
      saveConfig();
    }
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/uart/read", HTTP_GET, []() {
    server.send(200, "text/plain", ringDrain());
  });

  server.on("/api/uart/send", HTTP_POST, []() {
    writeUartString(server.arg("plain"));
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/wd", HTTP_POST, []() {
    String body = server.arg("plain");
    bool en; double n;
    if (extractJsonBool(body, "en", en)) cfg.wdEnabled = en;
    extractJsonStr(body, "ip", cfg.wdIp, sizeof(cfg.wdIp));
    extractJsonStr(body, "pin", cfg.wdPin, sizeof(cfg.wdPin));
    if (extractJsonNum(body, "int", n)) cfg.wdIntervalSec = (uint16_t)n;
    if (extractJsonNum(body, "max", n)) cfg.wdMaxFail = (uint8_t)n;
    if (extractJsonNum(body, "rst", n)) cfg.wdResetSec = (uint16_t)n;
    saveConfig();
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/wd/reboot", HTTP_POST, []() {
    triggerWdReboot();
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/wifi", HTTP_POST, []() {
    String body = server.arg("plain");
    char pass[65] = {0};
    bool apOpen = false;
    extractJsonStr(body, "staS", cfg.staSsid, sizeof(cfg.staSsid));
    if (extractJsonStr(body, "staP", pass, sizeof(pass)) && strlen(pass) > 0) {
      strlcpy(cfg.staPass, pass, sizeof(cfg.staPass));
    }
    extractJsonStr(body, "apS", cfg.apSsid, sizeof(cfg.apSsid));
    extractJsonBool(body, "apOpen", apOpen);
    if (apOpen) {
      cfg.apPass[0] = '\0';
    } else {
      memset(pass, 0, sizeof(pass));
      if (extractJsonStr(body, "apP", pass, sizeof(pass)) && strlen(pass) > 0) {
        strlcpy(cfg.apPass, pass, sizeof(cfg.apPass));
      }
    }
    saveConfig();
    server.send(200, "application/json", "{\"ok\":true}");
    delay(400);
    ESP.restart();
  });

  server.on("/api/sys", HTTP_POST, []() {
    String body = server.arg("plain");
    double n;
    char oldMdns[32];
    strlcpy(oldMdns, cfg.mdnsName, sizeof(oldMdns));
    extractJsonStr(body, "ntp", cfg.ntpServer, sizeof(cfg.ntpServer));
    if (extractJsonNum(body, "tz", n)) cfg.tzOffset = (int8_t)n;
    if (extractJsonNum(body, "lat", n)) cfg.latitude = (float)n;
    if (extractJsonNum(body, "lon", n)) cfg.longitude = (float)n;
    extractJsonStr(body, "mdns", cfg.mdnsName, sizeof(cfg.mdnsName));
    extractJsonStr(body, "btnAct", cfg.btnAction, sizeof(cfg.btnAction));
    ptCache.yday = -1;
    ntpConfigured = false;
    saveConfig();
    if (strcmp(oldMdns, cfg.mdnsName) != 0) startMdns();
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/ntp/sync", HTTP_POST, []() {
    bool ok = syncNtpNow();
    server.send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
  });

  server.on("/api/ota/log", HTTP_GET, []() {
    pruneOtaLog();
    server.send(200, "text/plain", readOtaLogText());
  });

  server.on("/api/ota/log/clear", HTTP_POST, []() {
    if (LittleFS.exists(OTA_LOG_PATH)) LittleFS.remove(OTA_LOG_PATH);
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/ota/log/cfg", HTTP_POST, []() {
    String body = server.arg("plain");
    double n;
    if (extractJsonNum(body, "otaDays", n)) cfg.otaMaxDays = (uint16_t)max(0, (int)n);
    if (extractJsonNum(body, "otaMax", n)) cfg.otaMaxEntries = (uint16_t)max(0, (int)n);
    saveConfig();
    pruneOtaLog();
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/backup", HTTP_GET, []() {
    server.sendHeader("Content-Disposition", "attachment; filename=\"config.json\"");
    server.send(200, "application/json", configToJson(true));
  });

  server.on("/api/backup", HTTP_POST, []() {
    applyConfigJson(server.arg("plain"));
    saveConfig();
    startMdns();
    server.send(200, "application/json", "{\"ok\":true}");
  });

  // OTA Update (.bin maupun .bin.gz)
  server.on("/update", HTTP_POST,
    []() {
      bool ok = !Update.hasError();
      String msg = ok ? "Update berhasil, reboot" : (lastOtaErr.length() ? lastOtaErr : Update.getErrorString());
      appendOtaLog(ok, msg);
      server.send(ok ? 200 : 500, "application/json",
                  ok ? "{\"ok\":true}" : ("{\"ok\":false,\"err\":\"" + jsonEscape(msg.c_str()) + "\"}"));
      if (ok) { delay(500); ESP.restart(); }
    },
    []() {
      HTTPUpload& upload = server.upload();
      if (upload.status == UPLOAD_FILE_START) {
        lastOtaErr = "";
        uint32_t maxSketchSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
        if (!Update.begin(maxSketchSpace, U_FLASH)) {
          lastOtaErr = Update.getErrorString();
        }
      } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
          lastOtaErr = Update.getErrorString();
        }
      } else if (upload.status == UPLOAD_FILE_END) {
        if (!Update.end(true)) {
          lastOtaErr = Update.getErrorString();
        }
      } else if (upload.status == UPLOAD_FILE_ABORTED) {
        lastOtaErr = "Upload dibatalkan";
        Update.end(false);
        appendOtaLog(false, lastOtaErr);
      }
    }
  );

  server.begin();
}

inline void loopWebServer() {
  server.handleClient();
}
