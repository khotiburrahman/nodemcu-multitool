#pragma once
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <time.h>
#include <lwip/napt.h>
#include <lwip/dns.h>
#include "config.h"

#define NAPT      1000
#define NAPT_PORT 10

static bool ntpSynced = false;
static bool ntpConfigured = false;
static bool naptStarted = false;
static bool mdnsStarted = false;
static unsigned long lastNtpAttempt = 0;

inline void startMdns() {
  const char* host = strlen(cfg.mdnsName) > 0 ? cfg.mdnsName : "nodemcu";
  if (mdnsStarted) {
    MDNS.end();
    mdnsStarted = false;
  }
  if (MDNS.begin(host)) {
    MDNS.addService("http", "tcp", 80);
    mdnsStarted = true;
  }
}

inline void configureNtpAsync() {
  if (strlen(cfg.ntpServer) == 0) return;
  configTime(cfg.tzOffset * 3600, 0, cfg.ntpServer, "pool.ntp.org");
  ntpConfigured = true;
}

inline bool syncNtpNow() {
  if (strlen(cfg.ntpServer) == 0) return false;
  configureNtpAsync();
  unsigned long start = millis();
  while (millis() - start < 2500) {
    time_t now = time(nullptr);
    if (now > 1700000000) {
      ntpSynced = true;
      return true;
    }
    yield();
    delay(50);
  }
  return false;
}

inline void enableNatRouter() {
  if (naptStarted || WiFi.status() != WL_CONNECTED) return;

  // Teruskan DNS dari STA (OpenWrt) ke klien SoftAP agar internet jalan
  auto& server = WiFi.softAPDhcpServer();
  server.setDns(WiFi.dnsIP(0));
  server.end();
  server.begin();

  err_t ret = ip_napt_init(NAPT, NAPT_PORT);
  if (ret == ERR_OK) {
    ip_napt_enable_no(SOFTAP_IF, 1);
    naptStarted = true;
  }
}

inline void setupWifi() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.persistent(false);
  WiFi.setSleepMode(WIFI_NONE_SLEEP); // Wajib untuk performa repeater stabil
  WiFi.setAutoReconnect(true);

  const char* apPass = strlen(cfg.apPass) >= 8 ? cfg.apPass : nullptr;
  WiFi.softAP(strlen(cfg.apSsid) ? cfg.apSsid : "NodeMCU-Tool", apPass);

  startMdns();

  if (strlen(cfg.staSsid) > 0) {
    WiFi.begin(cfg.staSsid, cfg.staPass);
  }
}

inline String getActiveIp() {
  if (WiFi.status() == WL_CONNECTED) return WiFi.localIP().toString();
  return WiFi.softAPIP().toString();
}

inline void loopWifiNtp() {
  if (mdnsStarted) {
    MDNS.update();
  }
  if (WiFi.status() == WL_CONNECTED) {
    if (!naptStarted) {
      enableNatRouter();
      startMdns();
    }
    if (!ntpSynced) {
      time_t now = time(nullptr);
      if (now > 1700000000) {
        ntpSynced = true;
      } else if (!ntpConfigured || (millis() - lastNtpAttempt > 30000)) {
        lastNtpAttempt = millis();
        configureNtpAsync(); // Non-blocking
      }
    }
  } else {
    naptStarted = false;
  }
}
