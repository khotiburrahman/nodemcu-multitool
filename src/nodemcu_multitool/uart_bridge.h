#pragma once
#include <ESP8266WiFi.h>
#include "config.h"

#define TCP_SERIAL_PORT 2323
#define UART_BUF_SIZE   2048

static WiFiServer tcpSerialServer(TCP_SERIAL_PORT);
static WiFiClient tcpSerialClient;

// Ring buffer sederhana untuk log WebSerial
static char uartRing[UART_BUF_SIZE];
static size_t ringHead = 0;
static size_t ringTail = 0;

inline void ringPush(uint8_t b) {
  uartRing[ringHead] = (char)b;
  ringHead = (ringHead + 1) % UART_BUF_SIZE;
  if (ringHead == ringTail) {
    ringTail = (ringTail + 1) % UART_BUF_SIZE;
  }
}

inline String ringDrain() {
  size_t avail = (ringHead >= ringTail)
    ? (ringHead - ringTail)
    : (UART_BUF_SIZE - ringTail + ringHead);
  String out;
  if (avail == 0) return out;
  out.reserve(avail + 1); // Hindari realokasi berulang (fragmentasi heap)
  while (ringTail != ringHead) {
    out += uartRing[ringTail];
    ringTail = (ringTail + 1) % UART_BUF_SIZE;
  }
  return out;
}

inline void applyUartBaud(uint32_t baud) {
  cfg.uartBaud = baud;
  Serial.flush();
  Serial.begin(baud);
  Serial.swap();  // Pindah ke D7 (RX) & D8 (TX) untuk B860H / CH340 replacement
}

inline void setupUartBridge() {
  Serial.setDebugOutput(false);
  applyUartBaud(cfg.uartBaud ? cfg.uartBaud : 115200);
  tcpSerialServer.begin();
  tcpSerialServer.setNoDelay(true);
}

inline void writeUartBytes(const uint8_t* data, size_t len) {
  Serial.write(data, len);
}

inline void writeUartString(const String& s) {
  Serial.print(s);
}

inline void loopUartBridge() {
  // Terima koneksi baru dari PuTTY (Raw TCP port 2323)
  if (tcpSerialServer.hasClient()) {
    if (!tcpSerialClient || !tcpSerialClient.connected()) {
      tcpSerialClient = tcpSerialServer.available();
      tcpSerialClient.setNoDelay(true);
    } else {
      WiFiClient extra = tcpSerialServer.available();
      extra.stop();
    }
  }

  // Forward data dari UART (B860H) -> Web ring buffer & TCP PuTTY
  while (Serial.available()) {
    uint8_t b = Serial.read();
    ringPush(b);
    if (tcpSerialClient && tcpSerialClient.connected()) {
      tcpSerialClient.write(b);
    }
  }

  // Forward data dari TCP PuTTY -> UART (B860H)
  if (tcpSerialClient && tcpSerialClient.connected()) {
    while (tcpSerialClient.available()) {
      Serial.write(tcpSerialClient.read());
    }
  }
}
