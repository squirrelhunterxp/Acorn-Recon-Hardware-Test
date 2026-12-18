// ============================================================================
//  Hw.h  -  talks straight to the watch chips over I2C (no extra libraries)
//  Touch FT3168, motion QMI8658, clock PCF85063, power AXP2101, buttons.
// ============================================================================
#pragma once
#include <Wire.h>
#include "Config.h"

// ---------------------------------------------------------------- I2C basics
static bool i2cPing(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}
static bool i2cWrite8(uint8_t addr, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}
static int i2cRead8(uint8_t addr, uint8_t reg) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom((int)addr, 1) != 1) return -1;
  return Wire.read();
}
static bool i2cReadN(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)addr, (int)n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

// List every chip that answers, for the serial log and the setup page
static String i2cScan() {
  String s;
  for (uint8_t a = 1; a < 127; a++) {
    if (i2cPing(a)) {
      char t[8];
      snprintf(t, sizeof(t), "0x%02X ", a);
      s += t;
    }
  }
  return s;
}

// ---------------------------------------------------------------- Buttons
static bool bootDown() { return digitalRead(BTN_BOOT) == LOW; }
static bool pwrDown()  { return digitalRead(BTN_PWR) == HIGH; }

// Edge detection with a little debounce. Returns true once per press.
struct Button {
  bool (*isDown)();
  bool last = false;
  uint32_t changed = 0;
  bool pressed() {
    bool d = isDown();
    if (d != last && millis() - changed > 40) {
      last = d;
      changed = millis();
      return d;              // true only on the press, not the release
    }
    return false;
  }
};

// ---------------------------------------------------------------- Touch
struct TouchPoint { bool down; int x; int y; };

static bool touchOk = false;

static bool touchBegin() {
  pinMode(TP_RESET, OUTPUT);
  digitalWrite(TP_RESET, LOW);  delay(10);
  digitalWrite(TP_RESET, HIGH); delay(120);
  pinMode(TP_INT, INPUT_PULLUP);
  touchOk = i2cPing(ADDR_TOUCH);
  if (touchOk) i2cWrite8(ADDR_TOUCH, 0x00, 0x00);   // normal working mode
  return touchOk;
}

static TouchPoint touchRead() {
  TouchPoint p = { false, 0, 0 };
  if (!touchOk) return p;
  uint8_t b[5];
  if (!i2cReadN(ADDR_TOUCH, 0x02, b, 5)) return p;
  uint8_t n = b[0] & 0x0F;
  if (n == 0 || n > 2) return p;
  p.down = true;
  p.x = ((b[1] & 0x0F) << 8) | b[2];
  p.y = ((b[3] & 0x0F) << 8) | b[4];
  p.x = constrain(p.x, 0, LCD_WIDTH - 1);
  p.y = constrain(p.y, 0, LCD_HEIGHT - 1);
  return p;
}

// Turns raw touches into taps and swipes
enum Gesture { G_NONE, G_TAP, G_LEFT, G_RIGHT, G_UP, G_DOWN };
struct GestureReader {
  bool wasDown = false;
  int sx = 0, sy = 0, lx = 0, ly = 0;
  uint32_t t0 = 0;
  int tapX = 0, tapY = 0;
  TouchPoint now = { false, 0, 0 };
  Gesture poll() {
    now = touchRead();
    if (now.down) {
      if (!wasDown) { sx = now.x; sy = now.y; t0 = millis(); }
      lx = now.x; ly = now.y;
      wasDown = true;
      return G_NONE;
    }
    if (!wasDown) return G_NONE;
    wasDown = false;
    int dx = lx - sx, dy = ly - sy;
    if (abs(dx) < 40 && abs(dy) < 40) { tapX = sx; tapY = sy; return G_TAP; }
    if (millis() - t0 > 1500) return G_NONE;        // slow drag, not a swipe
    if (abs(dx) > abs(dy)) return dx < 0 ? G_LEFT : G_RIGHT;
    return dy < 0 ? G_UP : G_DOWN;
  }
};

// ---------------------------------------------------------------- Motion (QMI8658)
static uint8_t imuAddr = 0;
static bool imuOk = false;
static int imuWho = -1;

static bool imuBegin() {
  uint8_t tryAddr[2] = { ADDR_IMU, ADDR_IMU_ALT };
  for (uint8_t a : tryAddr) {
    int w = i2cRead8(a, 0x00);             // WHO_AM_I, should be 0x05
    if (w == 0x05) { imuAddr = a; imuWho = w; break; }
    if (w >= 0) imuWho = w;
  }
  if (!imuAddr) return false;
  i2cWrite8(imuAddr, 0x60, 0xB0);  delay(20);  // soft reset
  i2cWrite8(imuAddr, 0x02, 0x40);              // CTRL1: auto-increment address
  i2cWrite8(imuAddr, 0x03, 0x16);              // CTRL2: accel +/-4 g, ~125 Hz
  i2cWrite8(imuAddr, 0x04, 0x56);              // CTRL3: gyro 512 dps, ~125 Hz
  i2cWrite8(imuAddr, 0x08, 0x03);              // CTRL7: accel + gyro on
  delay(30);
  imuOk = true;
  return true;
}

// Acceleration in g (about 1.0 total when sitting still)
static bool imuRead(float &x, float &y, float &z) {
  if (!imuOk) return false;
  uint8_t b[6];
  if (!i2cReadN(imuAddr, 0x35, b, 6)) return false;
  int16_t ax = (int16_t)(b[1] << 8 | b[0]);
  int16_t ay = (int16_t)(b[3] << 8 | b[2]);
  int16_t az = (int16_t)(b[5] << 8 | b[4]);
  x = ax / 8192.0f; y = ay / 8192.0f; z = az / 8192.0f;
  return true;
}

// Simple step counter: counts bumps in total acceleration, with a minimum
// gap so one step can't count twice. The real game will tune this.
struct StepCounter {
  float avg = 1.0f;
  bool above = false;
  uint32_t lastStep = 0;
  uint32_t steps = 0;
  uint32_t shakes = 0;
  uint32_t lastShake = 0;
  void feed(float x, float y, float z) {
    float m = sqrtf(x * x + y * y + z * z);
    avg = avg * 0.95f + m * 0.05f;
    float d = m - avg;
    if (m > 2.6f && millis() - lastShake > 400) { shakes++; lastShake = millis(); }
    if (!above && d > 0.18f && millis() - lastStep > 300) {
      above = true; steps++; lastStep = millis();
    } else if (above && d < 0.02f) {
      above = false;
    }
  }
};

// Wrist raise: watch was hanging/flat-ish and then tips face-up toward you
struct RaiseDetector {
  uint32_t lowSince = 0;
  bool armed = false;
  bool check(float x, float y, float z) {
    bool faceUp = z > 0.75f;
    if (!faceUp) { if (!lowSince) lowSince = millis(); if (millis() - lowSince > 400) armed = true; return false; }
    lowSince = 0;
    if (armed) { armed = false; return true; }
    return false;
  }
};

// ---------------------------------------------------------------- Clock (PCF85063)
static bool rtcOk = false;
static uint8_t bcd2dec(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
static uint8_t dec2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

static bool rtcBegin() {
  rtcOk = i2cPing(ADDR_RTC);
  return rtcOk;
}

// Reads the chip's clock. lostPower = the chip says it stopped at some point.
static bool rtcRead(struct tm &t, bool &lostPower) {
  if (!rtcOk) return false;
  uint8_t b[7];
  if (!i2cReadN(ADDR_RTC, 0x04, b, 7)) return false;
  lostPower = b[0] & 0x80;
  t.tm_sec  = bcd2dec(b[0] & 0x7F);
  t.tm_min  = bcd2dec(b[1] & 0x7F);
  t.tm_hour = bcd2dec(b[2] & 0x3F);
  t.tm_mday = bcd2dec(b[3] & 0x3F);
  t.tm_wday = b[4] & 0x07;
  t.tm_mon  = bcd2dec(b[5] & 0x1F) - 1;
  t.tm_year = bcd2dec(b[6]) + 100;
  return true;
}

// Only ever called with real internet time (never a made-up date)
static bool rtcWrite(const struct tm &t) {
  if (!rtcOk) return false;
  Wire.beginTransmission(ADDR_RTC);
  Wire.write(0x04);
  Wire.write(dec2bcd(t.tm_sec) & 0x7F);   // also clears the "lost power" flag
  Wire.write(dec2bcd(t.tm_min));
  Wire.write(dec2bcd(t.tm_hour));
  Wire.write(dec2bcd(t.tm_mday));
  Wire.write(t.tm_wday & 0x07);
  Wire.write(dec2bcd(t.tm_mon + 1));
  Wire.write(dec2bcd(t.tm_year % 100));
  return Wire.endTransmission() == 0;
}

// ---------------------------------------------------------------- Power (AXP2101)
static bool pmuOk = false;
static int pmuId = -1;

static bool pmuBegin() {
  pmuId = i2cRead8(ADDR_PMU, 0x03);
  pmuOk = pmuId >= 0;
  if (!pmuOk) return false;
  int v = i2cRead8(ADDR_PMU, 0x68); if (v >= 0) i2cWrite8(ADDR_PMU, 0x68, v | 0x01);  // battery detect on
  v = i2cRead8(ADDR_PMU, 0x30);     if (v >= 0) i2cWrite8(ADDR_PMU, 0x30, v | 0x01);  // battery voltage ADC on
  v = i2cRead8(ADDR_PMU, 0x18);     if (v >= 0) i2cWrite8(ADDR_PMU, 0x18, v | 0x08);  // fuel gauge on
  return true;
}

struct PowerInfo {
  bool usb = false, battery = false, charging = false;
  int mv = 0, pct = -1;
};

static PowerInfo pmuRead() {
  PowerInfo p;
  if (!pmuOk) return p;
  int s1 = i2cRead8(ADDR_PMU, 0x00);
  int s2 = i2cRead8(ADDR_PMU, 0x01);
  if (s1 < 0 || s2 < 0) return p;
  p.battery  = s1 & 0x08;
  p.usb      = (s1 & 0x20) && !(s2 & 0x08);
  p.charging = ((s2 >> 5) & 0x07) == 0x01;
  if (p.battery) {
    int h = i2cRead8(ADDR_PMU, 0x34), l = i2cRead8(ADDR_PMU, 0x35);
    if (h >= 0 && l >= 0) p.mv = ((h & 0x1F) << 8) | l;
    p.pct = i2cRead8(ADDR_PMU, 0xA4);
  }
  return p;
}
