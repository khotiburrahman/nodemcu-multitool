#pragma once
#include <ESP8266WiFi.h>
#include <time.h>
#include "config.h"

static bool ntpSynced = false;
static unsigned long lastNtpAttempt = 0;

inline bool syncNtpNow() {
  if (strlen(cfg.ntpServer) == 0) return false;
  configTime(cfg.tzOffset * 3600, 0, cfg.ntpServer, "pool.ntp.org");
  unsigned long start = millis();
  while (millis() - start < 4000) {
    time_t now = time(nullptr);
    if (now > 1700000000) {
      ntpSynced = true;
      return true;
    }
    delay(100);
  }
  return false;
}

inline void setupWifi() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);

  const char* apPass = strlen(cfg.apPass) >= 8 ? cfg.apPass : nullptr;
  WiFi.softAP(strlen(cfg.apSsid) ? cfg.apSsid : "NodeMCU-Tool", apPass);

  if (strlen(cfg.staSsid) > 0) {
    WiFi.begin(cfg.staSsid, cfg.staPass);
  }
}

inline String getActiveIp() {
  if (WiFi.status() == WL_CONNECTED) return WiFi.localIP().toString();
  return WiFi.softAPIP().toString();
}

inline void loopWifiNtp() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!ntpSynced && (millis() - lastNtpAttempt > 15000 || lastNtpAttempt == 0)) {
      lastNtpAttempt = millis();
      syncNtpNow();
    }
  }
}
