#pragma once
#include <ESP8266WiFi.h>
#include <WebSocketsServer.h>
#include "config.h"

#define TCP_SERIAL_PORT 2323
#define WS_SERIAL_PORT  81
#define UART_BUF_SIZE   2048
#define WS_CHUNK_SIZE   256
#define WS_FLUSH_MS     25

static WiFiServer tcpSerialServer(TCP_SERIAL_PORT);
static WiFiClient tcpSerialClient;
static WebSocketsServer wsSerialServer(WS_SERIAL_PORT);

// Ring buffer sederhana untuk fallback HTTP WebSerial
static char uartRing[UART_BUF_SIZE];
static size_t ringHead = 0;
static size_t ringTail = 0;

// Buffer chunk WebSocket agar tidak spam frame 1 byte
static uint8_t wsTxBuf[WS_CHUNK_SIZE];
static size_t wsTxLen = 0;
static unsigned long wsLastFlushMs = 0;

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

inline void flushWsTx() {
  if (wsTxLen == 0) return;
  if (wsSerialServer.connectedClients() > 0) {
    wsSerialServer.broadcastBIN(wsTxBuf, wsTxLen);
  }
  wsTxLen = 0;
  wsLastFlushMs = millis();
}

inline void onWsSerialEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
  (void)num;
  if (type == WStype_TEXT || type == WStype_BIN) {
    if (length > 0) {
      Serial.write(payload, length);
    }
  }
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
  wsSerialServer.begin();
  wsSerialServer.onEvent(onWsSerialEvent);
}

inline void writeUartBytes(const uint8_t* data, size_t len) {
  Serial.write(data, len);
}

inline void writeUartString(const String& s) {
  Serial.print(s);
}

inline void loopUartBridge() {
  wsSerialServer.loop();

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

  // Forward data dari UART (B860H) -> WebSocket, TCP PuTTY, & fallback ring buffer
  while (Serial.available()) {
    uint8_t b = Serial.read();
    ringPush(b);

    if (tcpSerialClient && tcpSerialClient.connected()) {
      tcpSerialClient.write(b);
    }

    if (wsSerialServer.connectedClients() > 0) {
      wsTxBuf[wsTxLen++] = b;
      if (wsTxLen >= WS_CHUNK_SIZE || b == '\n') {
        flushWsTx();
      }
    }
  }

  if (wsTxLen > 0 && (millis() - wsLastFlushMs >= WS_FLUSH_MS)) {
    flushWsTx();
  }

  // Forward data dari TCP PuTTY -> UART (B860H)
  if (tcpSerialClient && tcpSerialClient.connected()) {
    while (tcpSerialClient.available()) {
      Serial.write(tcpSerialClient.read());
    }
  }
}
