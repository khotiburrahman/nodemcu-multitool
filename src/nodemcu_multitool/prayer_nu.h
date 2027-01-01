#pragma once
#include <Arduino.h>
#include <math.h>
#include <time.h>
#include "config.h"
#include "gpio_scheduler.h"

struct PrayerTimes {
  int mins[5];  // Subuh, Dzuhur, Ashar, Maghrib, Isya (menit sejak 00:00)
  int yday;
};

static PrayerTimes ptCache = {{270, 725, 920, 1085, 1155}, -1};
static const char* PRAYER_NAMES[5] = {"subuh", "dzuhur", "ashar", "maghrib", "isya"};
static unsigned long lastPrayerTick = 0;
static int lastPrayerTrigKey[NUM_CTRL_PINS] = {-1, -1, -1, -1};

inline double deg2rad(double d) { return d * M_PI / 180.0; }
inline double rad2deg(double r) { return r * 180.0 / M_PI; }

inline double fixAngle(double a) {
  a = fmod(a, 360.0);
  return a < 0 ? a + 360.0 : a;
}

inline double fixHour(double h) {
  h = fmod(h, 24.0);
  return h < 0 ? h + 24.0 : h;
}

// Julian Date sederhana
inline double julianDate(int y, int m, int d) {
  if (m <= 2) { y -= 1; m += 12; }
  int A = y / 100;
  int B = 2 - A + A / 4;
  return floor(365.25 * (y + 4716)) + floor(30.6001 * (m + 1)) + d + B - 1524.5;
}

// Perhitungan waktu sholat kriteria standar NU (Kemenag/NU: Subuh -20°, Isya -18°, Ashar Syafi'i, ihtiyath +2 mnt)
inline void computePrayerTimesNU(int year, int month, int day, float lat, float lon, int tz) {
  double jd = julianDate(year, month, day) - lon / (15.0 * 24.0);
  double D = jd - 2451545.0;
  double g = fixAngle(357.529 + 0.98560028 * D);
  double q = fixAngle(280.459 + 0.98564736 * D);
  double L = fixAngle(q + 1.915 * sin(deg2rad(g)) + 0.020 * sin(deg2rad(2 * g)));
  double e = 23.439 - 0.00000036 * D;
  double RA = rad2deg(atan2(cos(deg2rad(e)) * sin(deg2rad(L)), cos(deg2rad(L)))) / 15.0;
  double EqT = q / 15.0 - fixHour(RA);
  double decl = rad2deg(asin(sin(deg2rad(e)) * sin(deg2rad(L))));

  double noon = fixHour(12.0 + tz - lon / 15.0 - EqT);

  auto hourAngle = [&](double altDeg) -> double {
    double cosH = (sin(deg2rad(altDeg)) - sin(deg2rad(lat)) * sin(deg2rad(decl))) /
                  (cos(deg2rad(lat)) * cos(deg2rad(decl)));
    if (cosH > 1.0) cosH = 1.0;
    if (cosH < -1.0) cosH = -1.0;
    return rad2deg(acos(cosH)) / 15.0;
  };

  double ashrAlt = rad2deg(atan(1.0 / (1.0 + tan(deg2rad(fabs(lat - decl))))));

  const int ihtiyath = 2; // +2 menit pengaman NU
  double subuh   = noon - hourAngle(-20.0);
  double dzuhur  = noon;
  double ashar   = noon + hourAngle(ashrAlt);
  double maghrib = noon + hourAngle(-0.833);
  double isya    = noon + hourAngle(-18.0);

  ptCache.mins[0] = (int)round(subuh * 60.0) + ihtiyath;
  ptCache.mins[1] = (int)round(dzuhur * 60.0) + ihtiyath;
  ptCache.mins[2] = (int)round(ashar * 60.0) + ihtiyath;
  ptCache.mins[3] = (int)round(maghrib * 60.0) + ihtiyath;
  ptCache.mins[4] = (int)round(isya * 60.0) + ihtiyath;
}

inline String fmtMin(int m) {
  m = (m % 1440 + 1440) % 1440;
  char buf[8];
  snprintf(buf, sizeof(buf), "%02d:%02d", m / 60, m % 60);
  return String(buf);
}

inline void loopPrayerNU() {
  if (millis() - lastPrayerTick < 5000) return;
  lastPrayerTick = millis();

  time_t now = time(nullptr);
  if (now < 1700000000) return;
  struct tm* t = localtime(&now);
  if (!t) return;

  if (ptCache.yday != t->tm_yday) {
    computePrayerTimesNU(t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
                         cfg.latitude, cfg.longitude, cfg.tzOffset);
    ptCache.yday = t->tm_yday;
  }

  int curMin = t->tm_hour * 60 + t->tm_min;
  int bzIdx = pinIndexByName(cfg.bzPin);
  for (int i = 0; i < NUM_CTRL_PINS; i++) {
    if (i == bzIdx) continue; // Hindari bentrok dengan pin buzzer
    if (strcmp(cfg.pins[i].mode, "sholat") != 0) continue;
    bool shouldOn = false;
    int activeKey = -1;
    for (int p = 0; p < 5; p++) {
      int startM = (ptCache.mins[p] + cfg.pins[i].offsetMin + 1440) % 1440;
      int endM = (startM + cfg.pins[i].durationMin) % 1440;
      bool inWin = (startM <= endM)
        ? (curMin >= startM && curMin < endM)
        : (curMin >= startM || curMin < endM);
      if (inWin) {
        shouldOn = true;
        activeKey = t->tm_yday * 10 + p;
        break;
      }
    }
    if (shouldOn) {
      if (!cfg.pins[i].state) {
        if (cfg.pins[i].autoOffSec > 0 && lastPrayerTrigKey[i] == activeKey) continue;
        lastPrayerTrigKey[i] = activeKey;
        setPinState(i, true);
        if (cfg.bzCntSholat > 0) startBuzzer(cfg.bzCntSholat);
      }
    } else {
      lastPrayerTrigKey[i] = -1;
      if (cfg.pins[i].state) {
        setPinState(i, false);
      }
    }
  }
}

inline int getNextPrayerIndex(int curMin) {
  for (int i = 0; i < 5; i++) {
    if (ptCache.mins[i] > curMin) return i;
  }
  return 0;
}
