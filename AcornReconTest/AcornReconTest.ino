// ============================================================================
//  ACORN RECON HARDWARE TEST  v1.0 Beta 1                by Squirrel Hunter XP
//  For the Waveshare ESP32-S3-Touch-AMOLED-2.06 watch
//  Copyright (c) 2026 Squirrel Hunter XP. MIT License. Written with Claude (Anthropic).
//
//  Checks every part of the watch, one page at a time, and keeps a PASS / FAIL
//  list on the last page. It does not install any watch software.
//
//  ARDUINO IDE:  Board "Waveshare ESP32-S3-Touch-AMOLED-2.06", other settings
//                as they come. One library: "GFX Library for Arduino".
//  MOVE AROUND:  swipe left/right or press BOOT.
//  NEVER hold PWR for 6 seconds during the test: that switches the watch off.
//  Results are also printed to the Serial Monitor at 115200.
//  Full steps are in README.md.
// ============================================================================
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <Preferences.h>
#include <SD_MMC.h>
#include <SD.h>
#include <SPI.h>
#include <driver/sdmmc_host.h>
#include <sdmmc_cmd.h>
#include <esp_vfs_fat.h>
#include <esp_flash.h>
#include "Config.h"
// Test lines must reach the PC even when Tools > "USB CDC On Boot" is Disabled:
// then Serial would go to pins nobody can plug into, so use the USB port directly.
#if !ARDUINO_USB_CDC_ON_BOOT
#include <HWCDC.h>
HWCDC PcPort;
#undef Serial
#define Serial PcPort
#endif
#include "Hw.h"
#include "AudioTest.h"
#include "NetTest.h"
#include "BtTest.h"

// ---------------------------------------------------------------- Screen
Arduino_DataBus *bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
Arduino_CO5300 *panel = new Arduino_CO5300(bus, LCD_RESET, 0, LCD_WIDTH, LCD_HEIGHT, LCD_COL_OFFSET, 0, 0, 0);
// The CO5300 only takes pixels in pairs (even start, even width and height). Single lines
// sent straight to it get dropped: striped circles, missing frames, fake "cracks".
// So everything is drawn into memory first, and show() sends the whole picture.
Arduino_Canvas *gfx = new Arduino_Canvas(LCD_WIDTH, LCD_HEIGHT, panel);
uint32_t shownAt = 0;

#define C(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
const uint16_t BLK = 0x0000, WHT = 0xFFFF;
const uint16_t CAMO = C(47, 58, 34), CAMO2 = C(91, 74, 46), SAND = C(240, 230, 200);
const uint16_t GRN = C(99, 153, 34), YEL = C(239, 159, 39), RED_ = C(226, 75, 74);
const uint16_t GRY = C(90, 90, 85), DGRY = C(40, 40, 38), BLU = C(55, 138, 221);

const int W = LCD_WIDTH, H = LCD_HEIGHT;

// SAFE AREA: the glass has big round corners and the case lip hides the bottom.
// Nothing to read goes below SAFE_Y. Page content stops at BODY_Y, above the footer.
const int SAFE_Y = 462, BODY_Y = 430;

// Touch buttons (defined up here so the Arduino IDE's auto prototypes can see it)
struct Btn { int x, y, w, h; String label; uint16_t col; };

// Sends the finished picture to the screen. Must stay below Btn (first function in the file).
void show() { gfx->flush(); shownAt = millis(); }

// ---------------------------------------------------------------- Results
enum Result : uint8_t { R_NONE, R_PASS, R_FAIL, R_SKIP, R_WARN };
enum Page { P_SETUP, P_SCREEN, P_TOUCH, P_BUTTONS, P_MOTION, P_CLOCK, P_POWER,
            P_SOUND, P_SD, P_WIFI, P_BT, P_SLEEP, P_BATT, P_RESULTS, P_COUNT };
const char *pageNames[P_COUNT] = { "Setup", "Screen", "Touch", "Buttons", "Motion", "Clock",
                                   "Power", "Sound", "SD card", "Wi-Fi", "Bluetooth", "Sleep",
                                   "Battery", "Results" };
Result results[P_COUNT];
String notes[P_COUNT];

void setResult(int p, Result r, const String &note = "") {
  if (results[p] != r || notes[p] != note) {
    results[p] = r; notes[p] = note;
    const char *rs[] = { "--", "PASS", "FAIL", "SKIP", "WARN" };
    Serial.printf("[RESULT] %-9s %s  %s\n", pageNames[p], rs[r], note.c_str());
  }
}

// ---------------------------------------------------------------- UI helpers
void text(int x, int y, const String &s, uint8_t size, uint16_t fg, uint16_t bg = BLK) {
  int room = (W - 6 - x) / (6 * size);          // letters that fit before the right edge
  gfx->setTextWrap(false);                      // never spill onto the bare left edge
  gfx->setTextSize(size);
  gfx->setTextColor(fg, bg);
  gfx->setCursor(x, y);
  gfx->print((int)s.length() > room ? s.substring(0, room) : s);
}
void textC(int y, const String &s, uint8_t size, uint16_t fg, uint16_t bg = BLK) {
  int w = s.length() * 6 * size;
  text((W - w) / 2, y, s, size, fg, bg);
}
// Clears a line area then prints (for live numbers)
void line(int y, const String &s, uint8_t size = 3, uint16_t fg = WHT) {
  gfx->fillRect(0, y, W, 8 * size + 2, BLK);
  text(24, y, s, size, fg);
}

int page = P_SETUP;
uint32_t pageStart = 0;

void header() {
  gfx->fillScreen(BLK);
  gfx->fillRect(0, 0, W, 74, CAMO);
  gfx->fillEllipse(60, 25, 45, 16, CAMO2);
  gfx->fillEllipse(300, 50, 55, 14, DGRY);
  gfx->fillEllipse(370, 18, 30, 10, CAMO2);
  textC(25, "ACORN RECON TEST", 3, SAND, CAMO);
  String t = String(page + 1) + "/" + String(P_COUNT) + "  " + pageNames[page];
  textC(53, t, 2, WHT, CAMO);
}
void footer(const String &hint = "Swipe or BOOT for next") {
  gfx->fillRect(0, BODY_Y + 4, W, H - BODY_Y - 4, DGRY);   // bar runs past the edge, words stay above SAFE_Y
  textC(SAFE_Y - 20, hint, 2, SAND, DGRY);
}

void drawBtn(const Btn &b) {
  gfx->fillRoundRect(b.x, b.y, b.w, b.h, 14, b.col);
  int tw = b.label.length() * 12;
  text(b.x + (b.w - tw) / 2, b.y + (b.h - 16) / 2, b.label, 2, WHT, b.col);
}
bool hit(const Btn &b, int x, int y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }

void drawResultBadge(int p, int y, int h = 30) {
  const char *rs[] = { "  --  ", " PASS ", " FAIL ", " SKIP ", " WARN " };
  uint16_t cs[] = { GRY, GRN, RED_, GRY, YEL };
  gfx->fillRoundRect(W - 120, y, 100, h, 8, cs[results[p]]);
  text(W - 106, y + (h - 14) / 2, rs[results[p]], 2, WHT, cs[results[p]]);
}

// ---------------------------------------------------------------- Globals
GestureReader gest;
Button bBoot{ bootDown }, bPwr{ pwrDown };
StepCounter stepper;
RaiseDetector raiser;
Preferences prefs;
uint32_t bootCount = 0;
bool sdTried = false;

// ============================================================================
//  PAGE 1 - SETUP
// ============================================================================
void enterSetup() {
  header();
  int y = 90;
  // PSRAM: must be OPI on this watch
  bool psram = psramFound();
  size_t psz = ESP.getPsramSize();
#if defined(CONFIG_SPIRAM_MODE_OCT)
  bool opi = true;
#else
  bool opi = false;
#endif
  uint32_t physFlash = 0;
  esp_flash_get_physical_size(NULL, &physFlash);
  uint32_t setFlash = ESP.getFlashChipSize();
#if ARDUINO_USB_CDC_ON_BOOT
  bool cdc = true;
#else
  bool cdc = false;
#endif
  String chips = i2cScan();

  String psramTxt = psram ? String(String(psz / 1048576) + " MB") : String("NOT FOUND");
  text(24, y, "PSRAM: " + psramTxt, 3,
       psram ? GRN : RED_);  y += 34;
  text(24, y, String("Mode: ") + (opi ? "OPI (right)" : "QSPI (WRONG)"), 2, opi ? GRN : RED_); y += 28;
  text(24, y, "Flash chip: " + String(physFlash / 1048576) + " MB", 2, WHT); y += 24;
  text(24, y, "Flash set:  " + String(setFlash / 1048576) + " MB", 2,
       setFlash >= physFlash ? GRN : YEL); y += 28;
  text(24, y, String("Text to PC: on (") + (cdc ? "CDC" : "USB port") + ")", 2, GRN); y += 34;
  int nChips = 0;
  for (unsigned k = 0; k < chips.length(); k++) if (chips[k] == 'x') nChips++;
  String chipLine = chips; chipLine.replace("0x", "");         // short, so all of them fit on one line
  text(24, y, "Chips answering: " + String(nChips), 2, SAND); y += 24;
  text(24, y, chipLine.length() ? chipLine : String("none!"), 2, chips.length() ? WHT : RED_); y += 44;
  text(24, y, "Restarts counted: " + String(bootCount), 2, WHT); y += 24;
  text(24, y, "Unplug + replug: number", 2, GRY); y += 22;
  text(24, y, "should go up by 1 (save test)", 2, GRY); y += 34;
  text(24, y, "Free memory: " + String(ESP.getFreeHeap() / 1024) + " KB", 2, GRY);

  String n;
  Result r = R_PASS;
  if (!psram || !opi) { r = R_FAIL; n = "set PSRAM to OPI"; }
  else if (setFlash < physFlash) { r = R_WARN; n = "set Flash Size 32MB"; }
  else if (chips.length() == 0) { r = R_FAIL; n = "no I2C chips"; }
  else n = "boots: " + String(bootCount);
  setResult(P_SETUP, r, n);
  drawResultBadge(P_SETUP, 90);
  footer();
  Serial.printf("[SETUP] PSRAM %u bytes, OPI=%d, flash chip %u, flash set %u, CDC=%d, I2C: %s\n",
                (unsigned)psz, opi, (unsigned)physFlash, (unsigned)setFlash, cdc, chips.c_str());
}

// ============================================================================
//  PAGE 2 - SCREEN
// ============================================================================
Btn bLooksOk{ 30, 318, 160, 56, "Looks right", GRN }, bLooksBad{ 220, 318, 160, 56, "Looks wrong", RED_ };
uint8_t brightStep = 3;
void drawScreenPage() {
  header();
  // color bars
  uint16_t cols[] = { RED_, YEL, GRN, BLU, WHT, CAMO, CAMO2 };
  for (int i = 0; i < 7; i++) gfx->fillRect(i * W / 7, 80, W / 7 + 1, 70, cols[i]);
  // smooth gray ramp
  for (int x = 0; x < W; x++) { uint8_t v = x * 255 / (W - 1); gfx->drawFastVLine(x, 154, 32, C(v, v, v)); }
  // white frame: the round corners of the glass cut it, the 4 straight sides must show
  gfx->drawRect(0, 0, W, H, WHT);
  textC(200, "Tap here to change", 2, WHT);
  textC(224, "brightness: " + String(brightStep) + "/4", 2, WHT);
  textC(262, "Bright colors, smooth fade,", 2, GRY);
  textC(284, "white line on all 4 sides?", 2, GRY);
  drawBtn(bLooksOk); drawBtn(bLooksBad);
  drawResultBadge(P_SCREEN, 388);
  footer();
}
void enterScreen() { drawScreenPage(); }
void tapScreen(int x, int y) {
  if (hit(bLooksOk, x, y)) { setResult(P_SCREEN, R_PASS); drawResultBadge(P_SCREEN, 388); }
  else if (hit(bLooksBad, x, y)) { setResult(P_SCREEN, R_FAIL, "you said it looks wrong"); drawResultBadge(P_SCREEN, 388); }
  else if (y > 190 && y < 250) {
    brightStep = brightStep % 4 + 1;
    panel->setBrightness(brightStep * 63);
    gfx->fillRect(2, 220, W - 4, 24, BLK);
    textC(224, "brightness: " + String(brightStep) + "/4", 2, WHT);
  }
}

// ============================================================================
//  PAGE 3 - TOUCH
// ============================================================================
bool swiped[4];      // left, right, up, down
Btn bTouchNext{ 250, 372, 140, 50, "Next >", GRY }, bTouchPrev{ 20, 372, 140, 50, "< Back", GRY };
void drawSwipeChecks() {
  const char *nm[4] = { "LEFT", "RIGHT", "UP", "DOWN" };
  for (int i = 0; i < 4; i++) {
    uint16_t c = swiped[i] ? GRN : DGRY;
    gfx->fillRoundRect(12 + i * 98, 82, 92, 36, 8, c);
    text(12 + i * 98 + (92 - strlen(nm[i]) * 12) / 2, 92, nm[i], 2, WHT, c);
  }
}
void enterTouch() {
  header();
  drawSwipeChecks();
  textC(130, touchOk ? "Draw, then swipe all 4 ways" : "TOUCH CHIP NOT FOUND", 2, touchOk ? WHT : RED_);
  textC(152, "(dots follow your finger)", 2, GRY);
  drawBtn(bTouchPrev); drawBtn(bTouchNext);
  footer("Use the buttons above");
  if (!touchOk) setResult(P_TOUCH, R_FAIL, "touch chip 0x38 missing");
}

// ============================================================================
//  PAGE 4 - BUTTONS
// ============================================================================
int bootPresses = 0, pwrPresses = 0;
void drawButtonCounts() {
  line(160, "BOOT presses: " + String(bootPresses), 3, bootPresses ? GRN : WHT);
  line(210, "PWR taps:     " + String(pwrPresses), 3, pwrPresses ? GRN : WHT);
}
void enterButtons() {
  header();
  textC(95, "Press BOOT a couple times,", 2, WHT);
  textC(117, "then TAP PWR quickly.", 2, WHT);
  gfx->fillRoundRect(20, 270, W - 40, 80, 12, RED_);
  textC(285, "DON'T HOLD PWR", 3, WHT, RED_);
  textC(318, "(6 sec = watch turns off)", 2, WHT, RED_);
  drawButtonCounts();
  drawBtn(bTouchPrev); drawBtn(bTouchNext);
  footer("Use the buttons above");
}

// ============================================================================
//  PAGE 5 - MOTION
// ============================================================================
uint32_t raises = 0;
void enterMotion() {
  header();
  if (!imuOk) {
    textC(200, "MOTION CHIP NOT FOUND", 3, RED_);
    textC(240, "WHO_AM_I read: " + String(imuWho), 2, GRY);
    setResult(P_MOTION, R_FAIL, "QMI8658 missing");
  } else {
    textC(322, "Unplug, walk 20 steps, shake,", 2, GRY);
    textC(342, "let arm hang, then look at it", 2, GRY);
    textC(364, "Turn it every way: 6 sides", 2, GRY);
  }
  footer();
}
// Gravity on each of the 6 sides: turn the watch every way and all 6 boxes go green
bool sideFelt[6];
void drawSides() {
  const char *nm[6] = { "X+", "X-", "Y+", "Y-", "Z+", "Z-" };
  for (int i = 0; i < 6; i++) {
    uint16_t c = sideFelt[i] ? GRN : DGRY;
    gfx->fillRoundRect(26 + i * 60, 384, 54, 30, 8, c);
    text(26 + i * 60 + 15, 391, nm[i], 2, WHT, c);
  }
}
void updateMotion() {
  static uint32_t last = 0;
  if (!imuOk || millis() - last < 120) return;
  last = millis();
  float x, y, z;
  if (!imuRead(x, y, z)) return;
  char b[40];
  snprintf(b, sizeof(b), "X%+.2f Y%+.2f Z%+.2f", x, y, z);
  line(90, b, 2, WHT);
  float g[3] = { x, y, z };
  for (int i = 0; i < 3; i++) { if (g[i] > 0.8f) sideFelt[i * 2] = true; if (g[i] < -0.8f) sideFelt[i * 2 + 1] = true; }
  drawSides();
  // tilt bubble
  gfx->fillRect(W / 2 - 60, 115, 120, 70, BLK);
  gfx->drawRect(W / 2 - 60, 115, 120, 70, GRY);
  int bx = W / 2 + constrain((int)(-x * 50), -55, 55), by = 150 + constrain((int)(y * 30), -30, 30);
  gfx->fillCircle(bx, by, 8, SAND);
  line(200, "Steps:  " + String(stepper.steps), 3, stepper.steps >= 10 ? GRN : WHT);
  line(240, "Shakes: " + String(stepper.shakes), 3, stepper.shakes ? GRN : WHT);
  line(280, "Wrist raises: " + String(raises), 3, raises ? GRN : WHT);
  bool ok = stepper.steps >= 10 && stepper.shakes > 0 && raises > 0;
  if (ok) setResult(P_MOTION, R_PASS, String(stepper.steps) + " steps");
  else setResult(P_MOTION, R_NONE, "need 10 steps, 1 shake, 1 raise");
}

// ============================================================================
//  PAGE 6 - CLOCK
// ============================================================================
int clockFirstSec = -1;
uint32_t clockFirstMs = 0;
void enterClock() {
  header();
  if (!rtcOk) { textC(200, "CLOCK CHIP NOT FOUND", 3, RED_); setResult(P_CLOCK, R_FAIL, "PCF85063 missing"); }
  textC(290, "Wait 5 seconds here.", 2, WHT);
  textC(330, "Yellow is normal on a new", 2, GRY);
  textC(352, "watch. The Wi-Fi page sets", 2, GRY);
  textC(374, "the time, then it turns green", 2, GRY);
  clockFirstSec = -1;
  footer();
}
void updateClock() {
  static uint32_t last = 0;
  if (!rtcOk || millis() - last < 250) return;
  last = millis();
  struct tm t; bool lost;
  if (!rtcRead(t, lost)) { line(120, "read failed", 3, RED_); return; }
  char b[32];
  snprintf(b, sizeof(b), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
  gfx->fillRect(0, 110, W, 60, BLK);
  textC(115, b, 6, WHT);
  snprintf(b, sizeof(b), "%02d/%02d/20%02d", t.tm_mon + 1, t.tm_mday, t.tm_year % 100);
  line(185, String("Date: ") + b, 3, WHT);
  line(225, lost ? "Clock lost power: not set yet" : "Clock was never interrupted", 2, lost ? YEL : GRN);
  int secs = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
  if (clockFirstSec < 0) { clockFirstSec = secs; clockFirstMs = millis(); }
  else if (millis() - clockFirstMs > 3000) {
    int moved = secs - clockFirstSec;
    if (moved >= 2 && moved <= 5) setResult(P_CLOCK, lost ? R_WARN : R_PASS, lost ? "ticking, needs time set" : "ticking");
    else if (moved == 0) setResult(P_CLOCK, R_FAIL, "clock is stopped");
  }
}

// ============================================================================
//  PAGE 7 - POWER
// ============================================================================
void enterPower() {
  header();
  if (!pmuOk) { textC(200, "POWER CHIP NOT FOUND", 3, RED_); setResult(P_POWER, R_FAIL, "AXP2101 missing"); }
  else text(24, 90, "Power chip ID: 0x" + String(pmuId, HEX), 2, GRY);
  textC(380, "Try with and without USB", 2, GRY);
  footer();
}
void updatePower() {
  static uint32_t last = 0;
  if (!pmuOk || millis() - last < 1000) return;
  last = millis();
  PowerInfo p = pmuRead();
  line(130, String("USB: ") + (p.usb ? "plugged in" : "not plugged"), 3, p.usb ? GRN : WHT);
  line(175, String("Battery: ") + (p.battery ? "connected" : "NONE"), 3, p.battery ? GRN : YEL);
  if (p.battery) {
    line(220, String(p.mv / 1000.0f, 2) + " V   " + String(p.pct) + "%", 3, WHT);
    line(265, p.charging ? "Charging" : "Not charging", 3, p.charging ? GRN : WHT);
  } else {
    line(220, "Plug the watch battery in", 2, YEL);
    line(265, "", 2);
  }
  if (p.battery && p.mv > 3000) setResult(P_POWER, R_PASS, String(p.pct) + "% battery");
  else if (!p.battery) setResult(P_POWER, R_WARN, "no battery found");
  else setResult(P_POWER, R_WARN, "battery very low");
}

// ============================================================================
//  PAGE 8 - SOUND
// ============================================================================
Btn bChime{ 20, 84, 180, 46, "Play chime", BLU }, bRotor{ 210, 84, 180, 46, "Rotor sound", CAMO2 };
Btn bHeardY{ 20, 138, 180, 46, "Heard it", GRN }, bHeardN{ 210, 138, 180, 46, "Silent", RED_ };
Btn bRecord{ 20, 192, 370, 46, "Record 3 sec + play back", GRY };
bool heard = false, heardAsked = false;
int micMax = 0, micQuiet = 99999;
void enterSound() {
  header();
  drawBtn(bChime); drawBtn(bRotor); drawBtn(bHeardY); drawBtn(bHeardN); drawBtn(bRecord);
  text(24, 248, String("Speaker chip: ") + (dacOk ? "OK" : "NOT FOUND"), 2, dacOk ? GRN : RED_);
  String micTxt = adcOk ? String(String("OK at 0x") + String(adcAddr, HEX)) : String("NOT FOUND");
  text(24, 270, "Mic chip: " + micTxt, 2, adcOk ? GRN : RED_);
  textC(302, "Mic level - clap or whistle:", 2, WHT);
  footer();
  micMax = 0; micQuiet = 99999;
}
void updateSound() {
  static uint32_t last = 0;
  if (millis() - last < 60) return;
  last = millis();
  int pk = micPeak();
  if (pk < 0) return;
  micMax = max(micMax, pk);
  micQuiet = min(micQuiet, pk);
  int bar = map(constrain(pk, 0, 20000), 0, 20000, 0, W - 48);
  gfx->fillRect(24, 330, bar, 30, pk > 8000 ? GRN : SAND);
  gfx->fillRect(24 + bar, 330, W - 48 - bar, 30, DGRY);
  line(372, "peak " + String(micMax) + "  quiet " + String(micQuiet), 2, GRY);
  bool micOk = adcOk && micMax > 8000 && micMax > micQuiet * 4;
  if (heardAsked) {
    if (heard && micOk) setResult(P_SOUND, R_PASS, "speaker + mics");
    else if (heard) setResult(P_SOUND, R_WARN, "speaker ok, mics not yet");
    else setResult(P_SOUND, R_FAIL, "speaker silent");
  } else if (micOk) setResult(P_SOUND, R_NONE, "mics ok, play a sound");
}
// Records 3 seconds into PSRAM, then plays it back so you can hear the mics
void recordAndPlay() {
  if (!i2sOk || !adcOk || !dacOk) return;
  const size_t bytes = AUDIO_RATE * 3 * 4;                // 16-bit, 2 mics
  int16_t *b = (int16_t *)ps_malloc(bytes);
  if (!b) return;
  line(396, "Talk now: recording...", 2, RED_);  show();
  i2s.readBytes((char *)b, 8192);                         // throw away old sound
  size_t got = 0;
  while (got < bytes) { size_t n = i2s.readBytes((char *)b + got, min((size_t)4096, bytes - got)); if (!n) break; got += n; }
  int peak = 1;
  for (size_t i = 0; i < got / 2; i++) peak = max(peak, abs((int)b[i]));
  float gain = min(8.0f, 24000.0f / peak);
  for (size_t i = 0; i < got / 2; i++) b[i] = (int16_t)(b[i] * gain);
  line(396, "Playing it back", 2, GRN);  show();
  digitalWrite(PA_ENABLE, HIGH);
  for (size_t p = 0; p < got; p += 1024) i2s.write((uint8_t *)b + p, min((size_t)1024, got - p));
  ampOff();
  free(b);
  Serial.printf("[SOUND] recorded %u bytes, peak %d\n", (unsigned)got, peak);
  line(396, "Did you hear yourself?", 2, WHT);
}
void tapSound(int x, int y) {
  if (hit(bChime, x, y)) playChime();
  else if (hit(bRotor, x, y)) playRotor();
  else if (hit(bRecord, x, y)) recordAndPlay();
  else if (hit(bHeardY, x, y)) { heard = true; heardAsked = true; }
  else if (hit(bHeardN, x, y)) { heard = false; heardAsked = true; }
}

// ============================================================================
//  PAGE 9 - SD CARD
// ============================================================================
const int SD_D3_PIN = 17;            // card pin D3. Low at start-up = card switches to SPI mode, so hold it HIGH
SPIClass sdSpi(HSPI);                // own SPI port: the screen uses the other one
fs::FS *sdFs = nullptr;
String sdHow;
bool sdCanFormat = false, sdArmed = false, sdThere = false;
String sdWhat;
Btn bSdTry{ 60, 280, 290, 56, "Try again", BLU }, bSdFmt{ 60, 350, 290, 56, "Format card", RED_ };

void sdClose() { if (sdHow == "SPI") SD.end(); else SD_MMC.end(); sdFs = nullptr; }

// When it can't be opened: is there a card at all, and how is it formatted?
bool sdProbe(String &what) {
  pinMode(SD_D3_PIN, OUTPUT); digitalWrite(SD_D3_PIN, HIGH); delay(20);
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.flags = SDMMC_HOST_FLAG_1BIT;
  sdmmc_slot_config_t sc = SDMMC_SLOT_CONFIG_DEFAULT();
  sc.width = 1; sc.clk = (gpio_num_t)SD_CLK; sc.cmd = (gpio_num_t)SD_CMD; sc.d0 = (gpio_num_t)SD_D0;
  sc.d1 = sc.d2 = sc.d3 = GPIO_NUM_NC;
  sc.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
  bool there = false;
  esp_err_t e = sdmmc_host_init();
  if (e == ESP_OK) {
    e = sdmmc_host_init_slot(host.slot, &sc);
    static sdmmc_card_t card;
    if (e == ESP_OK) e = sdmmc_card_init(&host, &card);
    if (e == ESP_OK) {
      there = true;
      const char *kind = "unknown format";
      uint8_t *b = (uint8_t *)heap_caps_malloc(512, MALLOC_CAP_DMA);
      if (b && sdmmc_read_sectors(&card, b, 0, 1) == ESP_OK) {
        uint32_t lba = b[454] | b[455] << 8 | b[456] << 16 | (uint32_t)b[457] << 24;   // first partition
        bool direct = !memcmp(b + 3, "EXFAT", 5) || !memcmp(b + 3, "NTFS", 4) || !memcmp(b + 82, "FAT32", 5);
        if (!direct && b[510] == 0x55 && lba && lba < (uint32_t)card.csd.capacity) sdmmc_read_sectors(&card, b, lba, 1);
        if (!memcmp(b + 3, "EXFAT", 5)) kind = "exFAT";
        else if (!memcmp(b + 3, "NTFS", 4)) kind = "NTFS";
        else if (!memcmp(b + 82, "FAT32", 5)) kind = "FAT32, damaged";
      }
      free(b);
      what = String((uint32_t)((uint64_t)card.csd.capacity * card.csd.sector_size / 1000000000ULL)) + " GB, " + kind;
    }
    sdmmc_host_deinit();
  }
  if (!there) what = String("no answer, ") + esp_err_to_name(e);
  return there;
}

// Opens the card: normal way, slower, then the backup way (SPI). format = only if it can't be read.
bool sdOpen(bool format) {
  pinMode(SD_D3_PIN, OUTPUT); digitalWrite(SD_D3_PIN, HIGH); delay(20);
  SD_MMC.setPins(SD_CLK, SD_CMD, SD_D0);
  sdHow = "SD";
  if (SD_MMC.begin("/sdcard", true, format)) { sdFs = &SD_MMC; return true; }
  SD_MMC.end();
  if (SD_MMC.begin("/sdcard", true, false, 10000)) { sdFs = &SD_MMC; sdHow = "SD slow"; return true; }
  SD_MMC.end();
  // Look BEFORE trying SPI: SPI switches the card over and then it stops answering here until power-off.
  sdThere = sdProbe(sdWhat);
  if (sdThere) return false;                     // card works, only the format is wrong
  sdSpi.begin(SD_CLK, SD_D0, SD_CMD, SD_D3_PIN);
  sdHow = "SPI";
  if (SD.begin(SD_D3_PIN, sdSpi, 4000000, "/sd", 5, format)) { sdFs = &SD; return true; }
  SD.end(); sdSpi.end();
  return false;
}

// The format runs on its own task, so the screen can count the seconds and prove it's alive.
volatile bool sdJobDone = false, sdJobOk = false;
int sdFormatSecs = -1;             // how long the last good format took
// Own quick format with 32 KB blocks: a small table, so it takes seconds.
bool sdQuickFormat() {
  pinMode(SD_D3_PIN, OUTPUT); digitalWrite(SD_D3_PIN, HIGH); delay(20);
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.flags = SDMMC_HOST_FLAG_1BIT;
  sdmmc_slot_config_t sc = SDMMC_SLOT_CONFIG_DEFAULT();
  sc.width = 1; sc.clk = (gpio_num_t)SD_CLK; sc.cmd = (gpio_num_t)SD_CMD; sc.d0 = (gpio_num_t)SD_D0;
  sc.d1 = sc.d2 = sc.d3 = GPIO_NUM_NC;
  sc.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
  // 1) blank the first sector, so a half-finished or old format can't be mistaken for a good one
  bool blanked = false;
  if (sdmmc_host_init() == ESP_OK) {
    static sdmmc_card_t card;
    if (sdmmc_host_init_slot(host.slot, &sc) == ESP_OK && sdmmc_card_init(&host, &card) == ESP_OK) {
      uint8_t *z = (uint8_t *)heap_caps_calloc(1, 512, MALLOC_CAP_DMA);
      blanked = z && sdmmc_write_sectors(&card, z, 0, 1) == ESP_OK;
      free(z);
    }
    sdmmc_host_deinit();
  }
  if (!blanked) { Serial.println("[SD] can't write to the card"); return false; }
  // 2) mount it: there is nothing to mount now, so this makes a fresh FAT32
  esp_vfs_fat_sdmmc_mount_config_t mc = {};
  mc.format_if_mount_failed = true;
  mc.max_files = 5;
  mc.allocation_unit_size = 32 * 1024;
  sdmmc_card_t *c = nullptr;
  esp_err_t e = esp_vfs_fat_sdmmc_mount("/sdfmt", &host, &sc, &mc, &c);
  Serial.printf("[SD] quick format: %s\n", esp_err_to_name(e));
  if (e != ESP_OK) return false;
  esp_vfs_fat_sdcard_unmount("/sdfmt", c);
  return true;
}
void sdFormatJob(void *) { sdJobOk = sdQuickFormat(); sdJobDone = true; vTaskDelete(nullptr); }
bool sdFormatWithTimer() {
  sdJobDone = sdJobOk = false;
  if (xTaskCreatePinnedToCore(sdFormatJob, "sdformat", 8192, nullptr, 1, nullptr, 0) != pdPASS) return sdQuickFormat();
  uint32_t t0 = millis(), lastLog = 0;
  while (!sdJobDone) {
    uint32_t sec = (millis() - t0) / 1000;
    char b[16]; snprintf(b, sizeof(b), "%u:%02u", (unsigned)(sec / 60), (unsigned)(sec % 60));
    gfx->fillRect(0, 160, W, 60, BLK);
    textC(165, b, 6, WHT);
    textC(240, "Should take seconds.", 2, GRY);
    textC(264, "Counting = still working.", 2, GRY);
    textC(300, "Don't turn it off.", 2, YEL);
    show();
    if (sec / 10 != lastLog) { lastLog = sec / 10; Serial.printf("[SD] still formatting, %u s\n", (unsigned)sec); }
    delay(250);
  }
  sdFormatSecs = sdJobOk ? (int)((millis() - t0) / 1000) : -1;
  gfx->fillRect(0, 110, W, BODY_Y - 110, BLK);
  Serial.printf("[SD] format %s after %u s\n", sdJobOk ? "done" : "FAILED", (unsigned)((millis() - t0) / 1000));
  return sdJobOk;
}

void enterSD() { runSD(false); }
void runSD(bool format) {
  header();
  footer();
  sdCanFormat = sdArmed = false;
  textC(120, format ? "Formatting..." : "Checking card...", 3, WHT);
  show();
  bool fmtOk = !format || sdFormatWithTimer();
  bool opened = sdOpen(false);
  gfx->fillRect(0, 110, W, 40, BLK);
  if (!opened) {
    Serial.printf("[SD] can't open the card: %s\n", sdWhat.c_str());
    if (sdThere) {
      textC(95, "Card found,", 3, YEL);
      textC(127, "can't read it", 3, YEL);
      textC(170, sdWhat, 2, WHT);
      textC(200, "It needs to be FAT32.", 2, GRY);
      textC(224, "Format ERASES the card!", 2, RED_);
      drawBtn(bSdFmt);
      sdCanFormat = true;
      setResult(P_SD, R_WARN, "needs FAT32 format");
    } else {
      textC(100, "No card found", 3, YEL);
      textC(145, "Card in? Push it in until it", 2, WHT);
      textC(169, "clicks. Turn watch off + on.", 2, WHT);
      textC(205, "No card? That's fine, it's", 2, GRY);
      textC(229, "optional.", 2, GRY);
      setResult(P_SD, R_SKIP, "no card");
    }
    drawBtn(bSdTry);
    show();
    return;
  }
  uint64_t bytes = sdHow == "SPI" ? SD.cardSize() : SD_MMC.cardSize();
  uint32_t mb = bytes / (1024 * 1024);
  int files = 0;
  File root = sdFs->open("/");
  if (root) {
    File f = root.openNextFile();
    while (f && files < 50) {
      files++;
      if (files <= 12) Serial.printf("[SD] on the card: %s%s\n", f.name(), f.isDirectory() ? "/" : "");
      f = root.openNextFile();
    }
    root.close();
  }
  bool ar = sdFs->exists("/AcornRecon");
  const char *path = "/acorn_recon_test.txt";
  bool ok = false;
  File f = sdFs->open(path, FILE_WRITE);
  if (f) {
    f.print("Acorn Recon by Squirrel Hunter XP"); f.close();
    f = sdFs->open(path, FILE_READ);
    if (f) { ok = f.readString() == "Acorn Recon by Squirrel Hunter XP"; f.close(); }
    sdFs->remove(path);
  }
  text(24, 110, "Card: " + String(mb) + " MB", 3, GRN);
  text(24, 150, ok ? "Write + read: OK" : "Write + read: FAILED", 3, ok ? GRN : RED_);
  text(24, 192, "(test file removed after)", 2, GRY);
  text(24, 222, "Things on the card: " + String(files), 2, WHT);
  if (ar) text(24, 246, "Has an AcornRecon folder", 2, WHT);
  Serial.printf("[SD] %u MB, opened by %s, write+read %s, AcornRecon folder: %s\n", (unsigned)mb, sdHow.c_str(), ok ? "OK" : "FAILED", ar ? "yes" : "no");
  sdClose();
  if (format && files > 0) fmtOk = false;        // a fresh format leaves nothing on the card
  if (!fmtOk) sdFormatSecs = -1;
  setResult(P_SD, ok && fmtOk ? R_PASS : R_FAIL, fmtOk ? String(mb) + " MB card" : String("format failed"));
  if (!fmtOk) text(24, 285, "Format FAILED", 2, RED_);
  drawResultBadge(P_SD, 388 - 110);
  if (sdFormatSecs >= 0) text(24, 285, "Formatted in " + String(sdFormatSecs) + " s", 2, GRN);
  drawBtn(bSdFmt);                               // format test on a good card too (two taps)
  sdCanFormat = true;
  show();
}
void tapSD(int x, int y) {
  if (results[P_SD] != R_PASS && hit(bSdTry, x, y)) { runSD(false); return; }
  if (!sdCanFormat || !hit(bSdFmt, x, y)) return;
  if (!sdArmed) { sdArmed = true; Btn b = bSdFmt; b.label = "Sure? Tap = ERASE ALL"; drawBtn(b); show(); return; }
  Serial.println("[SD] formatting (tapped twice on the watch)");
  runSD(true);
}

// ============================================================================
//  PAGE 10 - WI-FI
// ============================================================================
Btn bNetTest{ 40, 170, 330, 50, "Test Wi-Fi", BLU }, bNetPhone{ 40, 230, 330, 50, "Set up with phone", GRN };
Btn bNetForget{ 40, 290, 330, 44, "Forget Wi-Fi", GRY };
void enterWifi() {
  header();
  footer();
  if (netSeen >= 0) text(24, 88, String(netSeen) + (netSeen == 1 ? " network, best " : " networks, best ") + String(netBest) + " dBm", 2, netSeen ? GRN : RED_);
  else text(24, 88, "Not tested yet", 2, GRY);
  text(24, 114, netSsid.length() ? "Saved: " + netSsid : String("No Wi-Fi saved yet."), 2, WHT);
  text(24, 138, netSsid.length() ? "Tap Test Wi-Fi." : "Set it up from your phone.", 2, GRY);
  drawBtn(bNetTest); drawBtn(bNetPhone);
  if (netSsid.length()) drawBtn(bNetForget);
}
void wifiLine(int row, const String &s, uint16_t c) { line(346 + row * 22, s, 2, c); show(); }
void runWifi() {
  gfx->fillRect(0, 340, W, BODY_Y - 340, BLK);
  wifiLine(0, "Scanning...", WHT);
  WiFi.mode(WIFI_STA);
  int n = netScan(false);
  Serial.printf("[WIFI] %d networks, best %d dBm\n", n, netBest);
  if (!n) { netOff(); enterWifi(); setResult(P_WIFI, R_FAIL, "found no networks"); wifiLine(0, "Found no networks", RED_); return; }
  if (!netSsid.length()) {
    netOff(); enterWifi();
    setResult(P_WIFI, R_WARN, "radio ok, not set up");
    wifiLine(0, "Radio works. To test the", YEL); wifiLine(1, "internet, set up with phone.", YEL);
    return;
  }
  enterWifi();
  wifiLine(0, "Connecting...", WHT);
  if (!netConnect()) {
    netOff();
    setResult(P_WIFI, R_FAIL, "could not connect");
    wifiLine(0, "Could not connect", RED_); wifiLine(1, "Check name + password", YEL); wifiLine(2, "(2.4 GHz Wi-Fi only)", GRY);
    return;
  }
  wifiLine(0, "Connected, " + String(WiFi.RSSI()) + " dBm", GRN);
  wifiLine(1, "Getting internet time...", WHT);
  bool rtcSet = false, ok = netTime(rtcSet);
  netOff();
  wifiLine(1, ok ? (rtcSet ? "Internet OK, clock set" : "Internet OK") : "Connected, but no internet", ok ? GRN : RED_);
  if (rtcSet && results[P_CLOCK] != R_FAIL) setResult(P_CLOCK, R_PASS, "ticking, time set by Wi-Fi");
  setResult(P_WIFI, ok ? R_PASS : R_FAIL, ok ? "connected + internet time" : "no internet");
}
void startPortal() {
  header(); footer("Swipe to cancel");
  textC(200, "Starting...", 3, WHT); show();
  if (!portalStart()) { netOff(); enterWifi(); setResult(P_WIFI, R_FAIL, "setup network won't start"); return; }
  gfx->fillRect(0, 76, W, BODY_Y - 76, BLK);
  text(24, 92, "1. On your phone, join", 2, WHT);
  text(24, 114, "   this Wi-Fi:", 2, WHT);
  textC(142, SETUP_AP, 3, YEL);
  text(24, 188, "2. A page opens. If not,", 2, WHT);
  text(24, 210, "   open this in a browser:", 2, WHT);
  textC(238, "192.168.4.1", 3, YEL);
  text(24, 284, "3. Pick your Wi-Fi, type", 2, WHT);
  text(24, 306, "   the password, tap", 2, WHT);
  text(24, 328, "   Save and test.", 2, WHT);
  textC(372, "Waiting for your phone...", 2, GRY);
  show();
  Serial.println("[WIFI] phone setup is on");
}
void updateWifi() {
  if (!portalOn) return;
  portalPoll();
  if (portalSaved) {
    uint32_t t = millis();
    while (millis() - t < 1500) { portalPoll(); delay(5); }     // let the phone get its "Saved" page
    portalStop();
    Serial.println("[WIFI] saved from the phone");
    enterWifi();
    runWifi();
  }
}
void tapWifi(int x, int y) {
  if (portalOn) return;
  if (hit(bNetTest, x, y)) runWifi();
  else if (hit(bNetPhone, x, y)) startPortal();
  else if (netSsid.length() && hit(bNetForget, x, y)) { netForget(); enterWifi(); Serial.println("[WIFI] forgotten"); }
}

// ============================================================================
//  PAGE 11 - BLUETOOTH
// ============================================================================
Btn bBtScan{ 60, 200, 290, 60, "Listen for 5 sec", BLU };
void enterBt() {
  header();
  textC(92, "Listens for Bluetooth", 2, WHT);
  textC(114, "things near you: a phone,", 2, WHT);
  textC(136, "earbuds, a TV. Sends nothing.", 2, WHT);
  textC(164, "Phone near? Bluetooth on.", 2, GRY);
  drawBtn(bBtScan);
  footer();
}
void runBt() {
  textC(290, "Listening...", 3, WHT); show();
  bool on = btListenStart();
  uint32_t t0 = millis();
  while (on && millis() - t0 < 5000) { line(330, "  Heard: " + String((int)btCount), 3, btCount ? GRN : WHT); show(); delay(200); }
  int n = btCount, best = btBest;
  btListenStop();
  gfx->fillRect(0, 280, W, BODY_Y - 280, BLK);
  if (!on) { textC(300, "Bluetooth won't start", 2, RED_); setResult(P_BT, R_FAIL, "radio won't start"); }
  else if (!n) { textC(300, "Radio is on, heard nothing.", 2, YEL); textC(324, "Put a phone next to it and", 2, YEL); textC(346, "listen again.", 2, YEL); setResult(P_BT, R_WARN, "on, heard nothing"); }
  else { textC(296, "Heard " + String(n), 4, GRN); textC(344, "Strongest: " + String(best) + " dBm", 2, WHT); setResult(P_BT, R_PASS, "heard " + String(n) + " devices"); }
  Serial.printf("[BT] on=%d devices=%d packets=%u best=%d dBm\n", on, n, (unsigned)btPackets, best);
  drawResultBadge(P_BT, 388);
}

// ============================================================================
//  PAGE 12 - SLEEP / RAISE TO WAKE
// ============================================================================
Btn bSleep{ 60, 200, 290, 70, "Start sleep test", BLU };
bool sleeping = false;
uint32_t sleepAt = 0;
void enterSleep() {
  header();
  textC(100, "Screen goes dark. Let your", 2, WHT);
  textC(122, "arm hang 2 sec, then raise", 2, WHT);
  textC(144, "the watch to look at it.", 2, WHT);
  drawBtn(bSleep);
  textC(292, "Easier with the cable out.", 2, WHT);
  textC(318, "(Tap or BOOT also wakes it)", 2, GRY);
  footer();
}
void startSleep() {
  sleeping = true; sleepAt = millis();
  panel->setBrightness(0);
  panel->displayOff();
  raiser.armed = false; raiser.lowSince = 0;
}
void wake(const char *how) {
  sleeping = false;
  enterSleep();
  bool byRaise = strcmp(how, "raise") == 0;
  textC(380, String("Woke by ") + how + "!", 3, byRaise ? GRN : YEL);
  show();
  panel->displayOn();
  panel->setBrightness(brightStep * 63);
  if (byRaise) setResult(P_SLEEP, R_PASS, "raise-to-wake works");
  else if (results[P_SLEEP] != R_PASS) setResult(P_SLEEP, R_WARN, String("woke by ") + how + ", try raise");
}

// ============================================================================
//  PAGE 13 - BATTERY DRAIN
//  Unplug it and leave it. The screen stays on (dim), so this is a worst case.
//  Saved every minute, so the answer survives the battery running out.
// ============================================================================
enum BattState : uint8_t { B_IDLE, B_WAIT, B_RUN };
BattState battState = B_IDLE;
uint32_t battT0 = 0, battLast = 0;
int battPct0 = 0;
struct BattRun { int from, to, minutes; } lastRun = { 0, 0, 0 };
Btn bBatt{ 60, 350, 290, 56, "Start", BLU };
void battLoad() {
  Preferences p;
  if (p.begin("acornbatt", false)) { if (p.getBytesLength("run") == sizeof(lastRun)) p.getBytes("run", &lastRun, sizeof(lastRun)); p.end(); }
}
void battSave() {
  Preferences p;
  if (p.begin("acornbatt", false)) { p.putBytes("run", &lastRun, sizeof(lastRun)); p.end(); }
}
void battResult() {
  if (lastRun.minutes < 20) return;
  setResult(P_BATT, R_PASS, String(lastRun.from) + "% to " + String(lastRun.to) + "% in " + String(lastRun.minutes) + " min");
}
void battButton(const char *label, uint16_t c) { bBatt.label = label; bBatt.col = c; drawBtn(bBatt); }
void enterBatt() {
  header();
  footer();
  textC(88, "Optional: how fast does", 2, WHT);
  textC(110, "the battery go down?", 2, WHT);
  textC(140, "Best from 100%. Takes 20", 2, GRY);
  textC(162, "minutes or more. Screen on.", 2, GRY);
  if (lastRun.minutes > 0) {
    textC(204, "Last run:", 2, SAND);
    textC(230, String(lastRun.from) + "% to " + String(lastRun.to) + "%", 3, GRN);
    textC(264, "in " + String(lastRun.minutes) + " minutes", 2, WHT);
    if (lastRun.minutes < 20) textC(290, "(too short to count)", 2, YEL);
    else textC(290, "about " + String((lastRun.from - lastRun.to) * 60 / lastRun.minutes) + "% an hour", 2, WHT);
  }
  battButton("Start", BLU);
  battResult();
}
void battStop() {
  battState = B_IDLE;
  panel->setBrightness(brightStep * 63);
  Serial.printf("[BATTERY] stopped: %d%% to %d%% in %d min\n", lastRun.from, lastRun.to, lastRun.minutes);
  enterBatt();
}
void tapBatt(int x, int y) {
  if (!hit(bBatt, x, y)) return;
  if (battState != B_IDLE) { battStop(); return; }
  PowerInfo p = pmuRead();
  header(); footer("Tap the button to stop");
  if (!p.battery) { textC(200, "No battery found", 3, RED_); setResult(P_BATT, R_SKIP, "no battery"); return; }
  battState = B_WAIT;
  battLast = 0;
  battButton("Stop", RED_);
}
void updateBatt() {
  if (battState == B_IDLE || (battLast && millis() - battLast < 1000)) return;
  battLast = millis();
  PowerInfo p = pmuRead();
  if (battState == B_WAIT) {
    gfx->fillRect(0, 80, W, 260, BLK);
    textC(110, String(p.pct) + "%", 8, WHT);
    if (p.usb) { textC(210, "UNPLUG THE CABLE", 3, YEL); textC(250, "to start the test", 2, WHT); return; }
    battState = B_RUN; battT0 = millis(); battPct0 = p.pct;
    lastRun = { p.pct, p.pct, 0 };
    panel->setBrightness(63);
    Serial.printf("[BATTERY] started at %d%%, %d mV\n", p.pct, p.mv);
  }
  if (p.usb) { battStop(); return; }                          // plugged back in = done
  int mins = (millis() - battT0) / 60000, secs = (millis() - battT0) / 1000 % 60;
  if (mins != lastRun.minutes) { lastRun.minutes = mins; lastRun.to = p.pct; battSave(); }
  lastRun.to = p.pct;
  gfx->fillRect(0, 80, W, 260, BLK);
  textC(96, "TEST RUNNING", 3, GRN);
  textC(128, "Leave the watch alone", 2, WHT);
  textC(170, String(p.pct) + "%", 8, WHT);
  char b[24]; snprintf(b, sizeof(b), "%d:%02d", mins, secs);
  textC(252, b, 3, SAND);
  textC(290, "started at " + String(battPct0) + "%", 2, GRY);
  textC(314, "Plug in = finish", 2, GRY);
}

// ============================================================================
//  PAGE 14 - RESULTS
// ============================================================================
String bootInfo;                                 // what the chips said at power-up
void printResults() {
  Serial.println("===== ACORN RECON HARDWARE TEST " TEST_VERSION " RESULTS =====");
  Serial.println(bootInfo);
  const char *rs[] = { "--", "PASS", "FAIL", "SKIP", "WARN" };
  for (int p = 0; p < P_RESULTS; p++)
    Serial.printf("%-9s %-4s  %s\n", pageNames[p], rs[results[p]], notes[p].c_str());
}
// A copy on the SD card, if the card test passed
bool saveResultsToCard() {
  if (results[P_SD] != R_PASS || !sdOpen(false)) return false;
  File f = sdFs->open("/acorn_test_results.txt", FILE_WRITE);
  bool ok = (bool)f;
  if (ok) {
    const char *rs[] = { "--", "PASS", "FAIL", "SKIP", "WARN" };
    f.print("Acorn Recon Hardware Test " TEST_VERSION "\r\n" + bootInfo + "\r\n");
    for (int p = 0; p < P_RESULTS; p++) f.print(String(pageNames[p]) + ": " + rs[results[p]] + "  " + notes[p] + "\r\n");
    f.close();
  }
  sdClose();
  return ok;
}
void enterResults() {
  header();
  int y = 79;
  int pass = 0, fail = 0;
  for (int p = 0; p < P_RESULTS; p++) {
    text(20, y + 3, pageNames[p], 2, WHT);
    if (notes[p].length()) text(134, y + 7, notes[p].substring(0, 25), 1, GRY);
    drawResultBadge(p, y, 21);
    if (results[p] == R_PASS) pass++;
    if (results[p] == R_FAIL) fail++;
    y += 24;
  }
  results[P_RESULTS] = fail ? R_FAIL : R_NONE;
  textC(y + 6, String(pass) + " pass  " + String(fail) + " fail", 3, fail ? RED_ : GRN);
  footer(saveResultsToCard() ? "Saved on the SD card too" : "Take a photo of this");
  printResults();
}

// ============================================================================
//  Page switching
// ============================================================================
void enterPage(int p) {
  portalStop();                                  // leaving the Wi-Fi page ends the phone setup
  page = (p + P_COUNT) % P_COUNT;
  pageStart = millis();
  switch (page) {
    case P_SETUP:   enterSetup();   break;
    case P_SCREEN:  enterScreen();  break;
    case P_TOUCH:   enterTouch();   break;
    case P_BUTTONS: enterButtons(); break;
    case P_MOTION:  enterMotion();  break;
    case P_CLOCK:   enterClock();   break;
    case P_POWER:   enterPower();   break;
    case P_SOUND:   enterSound();   break;
    case P_SD:      enterSD();      break;
    case P_WIFI:    enterWifi();    break;
    case P_BT:      enterBt();      break;
    case P_SLEEP:   enterSleep();   break;
    case P_BATT:    enterBatt();    break;
    case P_RESULTS: enterResults(); break;
  }
  show();
}

// ============================================================================
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nACORN RECON HARDWARE TEST " TEST_VERSION " - by Squirrel Hunter XP");
  pinMode(BTN_BOOT, INPUT_PULLUP);
  pinMode(BTN_PWR, INPUT);

  // Count restarts in flash (save-across-restart test)
  prefs.begin("acorntest", false);
  bootCount = prefs.getUInt("boots", 0) + 1;
  prefs.putUInt("boots", bootCount);
  prefs.end();

  if (!gfx->begin()) Serial.println("[ERROR] screen did not start");
  panel->setBrightness(brightStep * 63);
  gfx->fillScreen(BLK);
  textC(200, "ACORN RECON", 4, SAND);
  textC(250, "Hardware Test", 3, WHT);
  textC(300, "by Squirrel Hunter XP", 2, GRY);
  textC(330, TEST_VERSION, 2, GRY);
  show();

  Wire.begin(I2C_SDA, I2C_SCL, 400000);
  Serial.printf("[I2C] chips: %s\n", i2cScan().c_str());
  touchBegin();  Serial.printf("[TOUCH] %s\n", touchOk ? "ok" : "MISSING");
  imuBegin();    Serial.printf("[MOTION] %s (addr 0x%02X, who 0x%02X)\n", imuOk ? "ok" : "MISSING", imuAddr, imuWho);
  rtcBegin();    Serial.printf("[CLOCK] %s\n", rtcOk ? "ok" : "MISSING");
  pmuBegin();    Serial.printf("[POWER] %s (id 0x%02X)\n", pmuOk ? "ok" : "MISSING", pmuId);
  audioBegin();  Serial.printf("[SOUND] i2s %d, speaker %d, mics %d (0x%02X)\n", i2sOk, dacOk, adcOk, adcAddr);
  {
    char b[200];
    snprintf(b, sizeof(b), "chips %s| touch %d, motion %d, clock %d, power %d, speaker %d, mics %d | PSRAM %u MB | boots %u",
             i2cScan().c_str(), touchOk, imuOk, rtcOk, pmuOk, dacOk, adcOk, (unsigned)(ESP.getPsramSize() / 1048576), (unsigned)bootCount);
    bootInfo = b;
  }
  netLoad();
  battLoad();
  if (dacOk) playChime();
  delay(400);
  enterPage(P_SETUP);
}

void loop() {
  Gesture g = gest.poll();

  // ---- sleep test owns everything while the screen is dark
  if (sleeping) {
    float x, y, z;
    if (imuRead(x, y, z) && raiser.check(x, y, z) && millis() - sleepAt > 1500) wake("raise");
    else if (g == G_TAP) wake("tap");
    else if (bBoot.pressed()) wake("BOOT");
    delay(20);
    return;
  }

  // ---- feed the motion sensor all the time (steps, raises)
  {
    static uint32_t lastImu = 0;
    if (imuOk && millis() - lastImu >= 20) {
      lastImu = millis();
      float x, y, z;
      if (imuRead(x, y, z)) {
        stepper.feed(x, y, z);
        if (raiser.check(x, y, z)) raises++;
      }
    }
  }

  // ---- pages that use swipes / BOOT as part of their test
  if (page == P_TOUCH) {
    if (gest.now.down) gfx->fillCircle(gest.now.x, gest.now.y, 6, SAND);
    if (g == G_TAP) {
      if (hit(bTouchNext, gest.tapX, gest.tapY)) { enterPage(page + 1); return; }
      if (hit(bTouchPrev, gest.tapX, gest.tapY)) { enterPage(page - 1); return; }
    }
    int idx = g == G_LEFT ? 0 : g == G_RIGHT ? 1 : g == G_UP ? 2 : g == G_DOWN ? 3 : -1;
    if (idx >= 0) {
      swiped[idx] = true; drawSwipeChecks();
      Serial.printf("[TOUCH] swipe %d\n", idx);
      if (swiped[0] && swiped[1] && swiped[2] && swiped[3]) setResult(P_TOUCH, R_PASS, "all 4 swipes");
    }
    if (bBoot.pressed()) enterPage(page + 1);
    if (millis() - shownAt > 40) show();
    delay(10);
    return;
  }
  if (page == P_BUTTONS) {
    if (bBoot.pressed()) { bootPresses++; drawButtonCounts(); }
    if (bPwr.pressed())  { pwrPresses++;  drawButtonCounts(); }
    if (bootPresses && pwrPresses) setResult(P_BUTTONS, R_PASS, "BOOT + PWR");
    else if (bootPresses) setResult(P_BUTTONS, R_NONE, "BOOT ok, tap PWR");
    if (g == G_TAP) {
      if (hit(bTouchNext, gest.tapX, gest.tapY)) { enterPage(page + 1); return; }
      if (hit(bTouchPrev, gest.tapX, gest.tapY)) { enterPage(page - 1); return; }
    }
    if (g == G_LEFT) { enterPage(page + 1); return; }
    if (g == G_RIGHT) { enterPage(page - 1); return; }
    if (millis() - shownAt > 100) show();
    delay(10);
    return;
  }

  // ---- battery test running: only its Stop button works, so a sleeve can't end it
  if (page == P_BATT && battState != B_IDLE) {
    bBoot.pressed(); bPwr.pressed();
    if (g == G_TAP) tapBatt(gest.tapX, gest.tapY);
    updateBatt();
    if (millis() - shownAt > 200) show();
    delay(20);
    return;
  }

  // ---- normal pages: swipe left = next, right = back, BOOT = next
  if (g == G_LEFT || bBoot.pressed()) { enterPage(page + 1); return; }
  if (g == G_RIGHT) { enterPage(page - 1); return; }
  bPwr.pressed();   // keep PWR edge tracking fresh

  if (g == G_TAP) {
    int x = gest.tapX, y = gest.tapY;
    if (page == P_SCREEN) tapScreen(x, y);
    else if (page == P_SOUND) tapSound(x, y);
    else if (page == P_WIFI) tapWifi(x, y);
    else if (page == P_BT && hit(bBtScan, x, y)) runBt();
    else if (page == P_BATT) tapBatt(x, y);
    else if (page == P_SLEEP && hit(bSleep, x, y)) startSleep();
    else if (page == P_SD) tapSD(x, y);
  }

  switch (page) {
    case P_MOTION: updateMotion(); break;
    case P_CLOCK:  updateClock();  break;
    case P_POWER:  updatePower();  break;
    case P_SOUND:  updateSound();  break;
    case P_WIFI:   updateWifi();   break;
    case P_BATT:   updateBatt();   break;
    case P_RESULTS: {                           // repeat, so the PC can be opened any time
      static uint32_t last = 0;
      if (millis() - last > 5000) { last = millis(); printResults(); }
      break;
    }
    default: break;
  }
  if (!sleeping && millis() - shownAt > 100) show();
  delay(10);
}
