#pragma once
#include <ESP8266WiFi.h>
#include "config.h"

static bool wdOnline = true;
static uint8_t wdFailCount = 0;
static unsigned long wdLastCheck = 0;
static bool wdRebooting = false;
static unsigned long wdRebootStart = 0;

// Cek konektivitas target tanpa library eksternal (TCP probe port 80 / 22 / 53)
inline bool probeTarget(const char* ip) {
  if (!ip || strlen(ip) == 0) return false;
  const uint16_t ports[3] = {80, 22, 53};
  for (int i = 0; i < 3; i++) {
    WiFiClient c;
    c.setTimeout(1200);
    if (c.connect(ip, ports[i])) {
      c.stop();
      return true;
    }
  }
  return false;
}

inline void triggerWdReboot() {
  int idx = pinIndexByName(cfg.wdPin);
  if (idx < 0) return;
  setPinState(idx, true);  // Aktifkan relay (mis. NC untuk memutus arus)
  wdRebooting = true;
  wdRebootStart = millis();
  wdFailCount = 0;
}

inline void loopWatchdog() {
  if (wdRebooting) {
    unsigned long resetMs = (unsigned long)max((uint16_t)1, cfg.wdResetSec) * 1000UL;
    if (millis() - wdRebootStart >= resetMs) {
      int idx = pinIndexByName(cfg.wdPin);
      if (idx >= 0) setPinState(idx, false);
      wdRebooting = false;
    }
    return;
  }

  if (!cfg.wdEnabled || WiFi.status() != WL_CONNECTED) return;
  unsigned long intervalMs = (unsigned long)max((uint16_t)10, cfg.wdIntervalSec) * 1000UL;
  if (millis() - wdLastCheck < intervalMs) return;
  wdLastCheck = millis();

  if (probeTarget(cfg.wdIp)) {
    wdOnline = true;
    wdFailCount = 0;
  } else {
    wdOnline = false;
    wdFailCount++;
    if (wdFailCount >= max((uint8_t)1, cfg.wdMaxFail)) {
      triggerWdReboot();
    }
  }
}
