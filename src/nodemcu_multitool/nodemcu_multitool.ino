#include "config.h"
#include "wifi_ntp.h"
#include "prayer_nu.h"
#include "gpio_scheduler.h"
#include "watchdog.h"
#include "uart_bridge.h"
#include "web_server.h"

void setup() {
  loadConfig();
  initPins();
  initFlashButton();
  setupWifi();
  setupUartBridge();
  setupWebServer();
}

void loop() {
  loopWifiNtp();
  loopUartBridge();
  loopBuzzer();
  loopFlashButton();
  loopPrayerNU();
  loopGpioScheduler();
  loopWatchdog();
  loopWebServer();
}
