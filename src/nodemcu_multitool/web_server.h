#pragma once
#include <ESP8266WebServer.h>
#include <Updater.h>
#include <time.h>
#include "config.h"
#include "wifi_ntp.h"
#include "prayer_nu.h"
#include "watchdog.h"
#include "uart_bridge.h"
#include "web_ui.h"

static ESP8266WebServer server(80);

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

  String j = "{";
  j += "\"ip\":\"" + getActiveIp() + "\",";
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
         ",\"offT\":\"" + jsonEscape(cfg.pins[i].offTime) + "\"}";
  }
  j += "},\"wd\":{\"en\":" + String(cfg.wdEnabled ? "true" : "false") +
       ",\"ip\":\"" + jsonEscape(cfg.wdIp) + "\",\"pin\":\"" + cfg.wdPin +
       "\",\"int\":" + cfg.wdIntervalSec + ",\"max\":" + cfg.wdMaxFail +
       ",\"rst\":" + cfg.wdResetSec +
       ",\"online\":" + (wdOnline ? "true" : "false") + ",\"fail\":" + wdFailCount + "},";
  j += "\"sys\":{\"staS\":\"" + jsonEscape(cfg.staSsid) + "\",\"apS\":\"" + jsonEscape(cfg.apSsid) +
       "\",\"ntp\":\"" + jsonEscape(cfg.ntpServer) + "\",\"tz\":" + cfg.tzOffset +
       ",\"lat\":" + String(cfg.latitude, 4) + ",\"lon\":" + String(cfg.longitude, 4) + "}";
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
      saveConfig();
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
    extractJsonStr(body, "staS", cfg.staSsid, sizeof(cfg.staSsid));
    if (extractJsonStr(body, "staP", pass, sizeof(pass)) && strlen(pass) > 0) {
      strlcpy(cfg.staPass, pass, sizeof(cfg.staPass));
    }
    extractJsonStr(body, "apS", cfg.apSsid, sizeof(cfg.apSsid));
    memset(pass, 0, sizeof(pass));
    if (extractJsonStr(body, "apP", pass, sizeof(pass))) {
      strlcpy(cfg.apPass, pass, sizeof(cfg.apPass));
    }
    saveConfig();
    server.send(200, "application/json", "{\"ok\":true}");
    delay(400);
    ESP.restart();
  });

  server.on("/api/sys", HTTP_POST, []() {
    String body = server.arg("plain");
    double n;
    extractJsonStr(body, "ntp", cfg.ntpServer, sizeof(cfg.ntpServer));
    if (extractJsonNum(body, "tz", n)) cfg.tzOffset = (int8_t)n;
    if (extractJsonNum(body, "lat", n)) cfg.latitude = (float)n;
    if (extractJsonNum(body, "lon", n)) cfg.longitude = (float)n;
    ptCache.yday = -1;
    saveConfig();
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/ntp/sync", HTTP_POST, []() {
    bool ok = syncNtpNow();
    server.send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
  });

  server.on("/api/backup", HTTP_GET, []() {
    server.sendHeader("Content-Disposition", "attachment; filename=\"config.json\"");
    server.send(200, "application/json", configToJson(true));
  });

  server.on("/api/backup", HTTP_POST, []() {
    applyConfigJson(server.arg("plain"));
    saveConfig();
    server.send(200, "application/json", "{\"ok\":true}");
  });

  // OTA Update (.bin maupun .bin.gz)
  server.on("/update", HTTP_POST,
    []() {
      bool ok = !Update.hasError();
      server.send(ok ? 200 : 500, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
      if (ok) { delay(500); ESP.restart(); }
    },
    []() {
      HTTPUpload& upload = server.upload();
      if (upload.status == UPLOAD_FILE_START) {
        uint32_t maxSketchSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
        Update.begin(maxSketchSpace, U_FLASH);
      } else if (upload.status == UPLOAD_FILE_WRITE) {
        Update.write(upload.buf, upload.currentSize);
      } else if (upload.status == UPLOAD_FILE_END) {
        Update.end(true);
      }
    }
  );

  server.begin();
}

inline void loopWebServer() {
  server.handleClient();
}
