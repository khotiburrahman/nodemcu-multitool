#pragma once
#include <Arduino.h>
#include <time.h>
#include "config.h"

#define FLASH_BTN_PIN 0

static unsigned long lastSchedTick = 0;
static unsigned long lastAutoOffTick = 0;
static int lastSchedTrigKey[NUM_CTRL_PINS] = {-1, -1, -1, -1};

// --- Buzzer Engine (non-blocking, aktif & pasif) ---
static uint8_t bzRemain = 0;
static bool bzIsOn = false;
static unsigned long bzTimer = 0;

inline void stopBuzzer() {
  bzRemain = 0;
  bzIsOn = false;
  int idx = pinIndexByName(cfg.bzPin);
  if (idx >= 0) {
    if (cfg.bzPassive) {
      noTone(CTRL_GPIO[idx]);
    }
    setPinState(idx, false);
  }
}

inline void startBuzzer(uint8_t count) {
  int idx = pinIndexByName(cfg.bzPin);
  if (idx < 0 || count == 0) return;
  bzRemain = count;
  bzIsOn = true;
  bzTimer = millis();
  if (cfg.bzPassive) {
    cfg.pins[idx].state = true;
    pinOnMs[idx] = millis();
    tone(CTRL_GPIO[idx], cfg.bzFreq ? cfg.bzFreq : 2000);
  } else {
    setPinState(idx, true);
  }
}

inline bool isBuzzerPlaying() {
  return bzRemain > 0 || bzIsOn;
}

inline void loopBuzzer() {
  if (!isBuzzerPlaying()) return;
  int idx = pinIndexByName(cfg.bzPin);
  if (idx < 0) { stopBuzzer(); return; }

  unsigned long now = millis();
  if (bzIsOn) {
    unsigned long onMs = max((uint16_t)20, cfg.bzOnMs);
    if (now - bzTimer >= onMs) {
      bzIsOn = false;
      bzTimer = now;
      if (cfg.bzPassive) {
        noTone(CTRL_GPIO[idx]);
        cfg.pins[idx].state = false;
        pinOnMs[idx] = 0;
      } else {
        setPinState(idx, false);
      }
      if (bzRemain > 0) bzRemain--;
    }
  } else {
    if (bzRemain == 0) return;
    unsigned long offMs = max((uint16_t)20, cfg.bzOffMs);
    if (now - bzTimer >= offMs) {
      bzIsOn = true;
      bzTimer = now;
      if (cfg.bzPassive) {
        cfg.pins[idx].state = true;
        pinOnMs[idx] = now;
        tone(CTRL_GPIO[idx], cfg.bzFreq ? cfg.bzFreq : 2000);
      } else {
        setPinState(idx, true);
      }
    }
  }
}

// --- Tombol Fisik FLASH (GPIO0) ---
static bool btnLastRaw = HIGH;
static bool btnStable = HIGH;
static unsigned long btnDebounceMs = 0;

inline void initFlashButton() {
  pinMode(FLASH_BTN_PIN, INPUT_PULLUP);
}

inline void executeFlashBtnAction() {
  if (strcmp(cfg.btnAction, "none") == 0) return;
  if (strcmp(cfg.btnAction, "mute") == 0) {
    stopBuzzer();
    return;
  }
  if (strncmp(cfg.btnAction, "toggle_", 7) == 0) {
    int idx = pinIndexByName(cfg.btnAction + 7);
    if (idx >= 0) {
      setPinState(idx, !cfg.pins[idx].state);
    }
  }
}

inline void loopFlashButton() {
  bool raw = digitalRead(FLASH_BTN_PIN);
  if (raw != btnLastRaw) {
    btnLastRaw = raw;
    btnDebounceMs = millis();
  }
  if (millis() - btnDebounceMs > 50) {
    if (raw != btnStable) {
      btnStable = raw;
      if (btnStable == LOW) {
        executeFlashBtnAction();
      }
    }
  }
}

// --- Jadwal & Auto-Off ---
inline int parseMinutesHHMM(const char* hhmm) {
  if (!hhmm || strlen(hhmm) < 5) return -1;
  int h = (hhmm[0] - '0') * 10 + (hhmm[1] - '0');
  int m = (hhmm[3] - '0') * 10 + (hhmm[4] - '0');
  return (h >= 0 && h < 24 && m >= 0 && m < 60) ? (h * 60 + m) : -1;
}

inline void loopAutoOff() {
  unsigned long nowMs = millis();
  if (nowMs - lastAutoOffTick < 250) return;
  lastAutoOffTick = nowMs;

  int bzIdx = pinIndexByName(cfg.bzPin);
  for (int i = 0; i < NUM_CTRL_PINS; i++) {
    if (i == bzIdx && isBuzzerPlaying()) continue;
    if (cfg.pins[i].state && cfg.pins[i].autoOffSec > 0 && pinOnMs[i] > 0) {
      if (nowMs - pinOnMs[i] >= (unsigned long)cfg.pins[i].autoOffSec * 1000UL) {
        setPinState(i, false);
      }
    }
  }
}

inline void loopGpioScheduler() {
  loopAutoOff();

  if (millis() - lastSchedTick < 5000) return;
  lastSchedTick = millis();

  time_t now = time(nullptr);
  if (now < 1700000000) return; // Tunggu NTP sinkron
  struct tm* t = localtime(&now);
  if (!t) return;

  int curMin = t->tm_hour * 60 + t->tm_min;
  int wday = t->tm_wday; // 0=Min .. 6=Sab
  int todayKey = t->tm_yday * 1440;
  int bzIdx = pinIndexByName(cfg.bzPin);

  for (int i = 0; i < NUM_CTRL_PINS; i++) {
    if (i == bzIdx) continue; // Hindari bentrok dengan pin buzzer
    if (strcmp(cfg.pins[i].mode, "jadwal") != 0) continue;

    int onMin = parseMinutesHHMM(cfg.pins[i].onTime);
    int offMin = parseMinutesHHMM(cfg.pins[i].offTime);
    if (onMin < 0 || offMin < 0 || onMin == offMin) continue;

    bool dayOk = (cfg.pins[i].daysMask & (1 << wday)) != 0;
    bool inWindow = (onMin < offMin)
      ? (curMin >= onMin && curMin < offMin)
      : (curMin >= onMin || curMin < offMin); // mendukung lewat tengah malam

    bool shouldOn = dayOk && inWindow;
    int slotKey = todayKey + onMin;

    if (shouldOn) {
      if (!cfg.pins[i].state) {
        // Jangan hidupkan ulang jika sudah dimatikan oleh autoOff pada slot yang sama
        if (cfg.pins[i].autoOffSec > 0 && lastSchedTrigKey[i] == slotKey) continue;
        lastSchedTrigKey[i] = slotKey;
        setPinState(i, true);
        if (cfg.bzCntJadwal > 0) startBuzzer(cfg.bzCntJadwal);
      }
    } else {
      lastSchedTrigKey[i] = -1;
      if (cfg.pins[i].state) {
        setPinState(i, false);
      }
    }
  }
}
