// ============================================================================
//  BtTest.h  -  Bluetooth radio test: listens for nearby Bluetooth devices.
//  Talks straight to the radio (no Bluetooth library), listen-only: it sends
//  nothing, and device addresses are only counted, never shown or saved.
// ============================================================================
#pragma once
#include <Arduino.h>
#include "esp32-hal-bt.h"
#include "esp_bt.h"

// Newer ESP32 board packages free the Bluetooth memory at start-up unless the
// program says it needs it, and then the radio can never start. So: we need it.
extern "C" bool btInUse(void) { return true; }

#define BT_MAX 100
static uint8_t btAddr[BT_MAX][6];
static volatile int btCount = 0, btBest = -127;
static volatile uint32_t btPackets = 0;

static void btCanSend() {}
static int btReceive(uint8_t *d, uint16_t len) {
  if (len < 15 || d[0] != 0x04 || d[1] != 0x3E || d[3] != 0x02) return 0;   // only "heard a device"
  int dataLen = d[13];
  if (len < 15 + dataLen) return 0;
  int rssi = (int8_t)d[14 + dataLen];
  btPackets++;
  if (rssi < 20 && rssi > btBest) btBest = rssi;
  for (int i = 0; i < btCount; i++) if (!memcmp(btAddr[i], d + 7, 6)) return 0;
  if (btCount < BT_MAX) { memcpy(btAddr[btCount], d + 7, 6); btCount = btCount + 1; }
  return 0;
}
static const esp_vhci_host_callback_t btCallbacks = { btCanSend, btReceive };

static bool btSend(const uint8_t *cmd, uint16_t len) {
  uint32_t t = millis();
  while (!esp_vhci_host_check_send_available()) { if (millis() - t > 500) return false; delay(2); }
  esp_vhci_host_send_packet((uint8_t *)cmd, len);
  delay(30);
  return true;
}
static bool btListenStart() {
  btCount = 0; btBest = -127; btPackets = 0;
  if (!btStart()) return false;
  if (esp_vhci_host_register_callback(&btCallbacks) != ESP_OK) return false;
  static const uint8_t reset[]  = { 0x01, 0x03, 0x0C, 0x00 };
  static const uint8_t events[] = { 0x01, 0x01, 0x0C, 0x08, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x3F };
  static const uint8_t params[] = { 0x01, 0x0B, 0x20, 0x07, 0x00, 0x50, 0x00, 0x50, 0x00, 0x00, 0x00 };   // passive
  static const uint8_t on[]     = { 0x01, 0x0C, 0x20, 0x02, 0x01, 0x00 };
  return btSend(reset, sizeof(reset)) && btSend(events, sizeof(events)) && btSend(params, sizeof(params)) && btSend(on, sizeof(on));
}
static void btListenStop() {
  static const uint8_t off[] = { 0x01, 0x0C, 0x20, 0x02, 0x00, 0x00 };
  if (btStarted()) { btSend(off, sizeof(off)); btStop(); }
}
