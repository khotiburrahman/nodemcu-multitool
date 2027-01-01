#include "config.h"
#include "wifi_ntp.h"
#include "prayer_nu.h"
#include "watchdog.h"
#include "uart_bridge.h"
#include "web_server.h"

void setup() {
  loadConfig();
  initPins();
  setupWifi();
  setupUartBridge();
  setupWebServer();
}

void loop() {
  loopWifiNtp();
  loopUartBridge();
  loopPrayerNU();
  loopWatchdog();
  loopWebServer();
}
