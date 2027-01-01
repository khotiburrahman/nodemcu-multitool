#pragma once
#include <Arduino.h>
#include <time.h>
#include "config.h"

static unsigned long lastSchedTick = 0;

inline int parseMinutesHHMM(const char* hhmm) {
  if (!hhmm || strlen(hhmm) < 5) return -1;
  int h = (hhmm[0] - '0') * 10 + (hhmm[1] - '0');
  int m = (hhmm[3] - '0') * 10 + (hhmm[4] - '0');
  return (h >= 0 && h < 24 && m >= 0 && m < 60) ? (h * 60 + m) : -1;
}

inline void loopGpioScheduler() {
  if (millis() - lastSchedTick < 5000) return;
  lastSchedTick = millis();

  time_t now = time(nullptr);
  if (now < 1700000000) return; // Tunggu NTP sinkron
  struct tm* t = localtime(&now);
  if (!t) return;

  int curMin = t->tm_hour * 60 + t->tm_min;
  for (int i = 0; i < NUM_CTRL_PINS; i++) {
    if (strcmp(cfg.pins[i].mode, "jadwal") != 0) continue;

    int onMin = parseMinutesHHMM(cfg.pins[i].onTime);
    int offMin = parseMinutesHHMM(cfg.pins[i].offTime);
    if (onMin < 0 || offMin < 0 || onMin == offMin) continue;

    bool shouldOn = (onMin < offMin)
      ? (curMin >= onMin && curMin < offMin)
      : (curMin >= onMin || curMin < offMin); // mendukung lewat tengah malam

    if (cfg.pins[i].state != shouldOn) {
      setPinState(i, shouldOn);
    }
  }
}
