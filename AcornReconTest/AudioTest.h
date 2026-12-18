// ============================================================================
//  AudioTest.h  -  speaker (ES8311) and the two mics (ES7210)
//  Waveshare's own audio example never sets up the ES7210 mic chip, so this
//  test sets it up properly and shows a live mic level.
// ============================================================================
#pragma once
#include "ESP_I2S.h"
#include "Config.h"
#include "Hw.h"
#include "es8311.h"

#define AUDIO_RATE 16000

static I2SClass i2s;
static bool i2sOk = false, dacOk = false, adcOk = false;
static uint8_t adcAddr = 0;

// ---- ES7210 mic chip: 16 kHz, 16-bit I2S, MCLK = 256 x rate, mics 1 + 2 ----
static bool es7210Begin() {
  for (uint8_t a = ADDR_ADC; a <= ADDR_ADC + 3; a++) {
    if (i2cPing(a)) { adcAddr = a; break; }
  }
  if (!adcAddr) return false;
  const uint8_t A = adcAddr;
  i2cWrite8(A, 0x00, 0xFF);  delay(5);   // reset
  i2cWrite8(A, 0x00, 0x41);
  i2cWrite8(A, 0x01, 0x1F);              // clocks off while setting up
  i2cWrite8(A, 0x09, 0x30);              // power-up timing
  i2cWrite8(A, 0x0A, 0x30);
  i2cWrite8(A, 0x23, 0x2A);              // high-pass filters
  i2cWrite8(A, 0x22, 0x0A);
  i2cWrite8(A, 0x20, 0x0A);
  i2cWrite8(A, 0x21, 0x2A);
  int m = i2cRead8(A, 0x08); if (m >= 0) i2cWrite8(A, 0x08, m & ~0x01);  // slave mode
  i2cWrite8(A, 0x40, 0xC3);              // analog power
  i2cWrite8(A, 0x41, 0x70);              // mic 1/2 bias
  i2cWrite8(A, 0x42, 0x70);              // mic 3/4 bias
  i2cWrite8(A, 0x07, 0x20);              // oversampling
  i2cWrite8(A, 0x02, 0x81);              // clock divider for 4.096 MHz / 16 kHz
  i2cWrite8(A, 0x04, 0x01);              // LRCK divider high
  i2cWrite8(A, 0x05, 0x00);              // LRCK divider low
  i2cWrite8(A, 0x11, 0x60);              // I2S, 16-bit
  i2cWrite8(A, 0x12, 0x00);              // no TDM
  i2cWrite8(A, 0x43, 0x1A);              // mic 1 on, ~30 dB gain
  i2cWrite8(A, 0x44, 0x1A);              // mic 2 on, ~30 dB gain
  i2cWrite8(A, 0x45, 0x00);              // mic 3 off
  i2cWrite8(A, 0x46, 0x00);              // mic 4 off
  i2cWrite8(A, 0x47, 0x08);              // mic 1 power
  i2cWrite8(A, 0x48, 0x08);              // mic 2 power
  i2cWrite8(A, 0x49, 0xFF);              // mic 3 power down
  i2cWrite8(A, 0x4A, 0xFF);              // mic 4 power down
  i2cWrite8(A, 0x4B, 0x00);              // mic 1/2 power on
  i2cWrite8(A, 0x4C, 0xFF);              // mic 3/4 power off
  i2cWrite8(A, 0x01, 0x14);              // clocks on for ADC 1/2
  i2cWrite8(A, 0x06, 0x00);              // chip power on
  return true;
}

static bool audioBegin() {
  pinMode(PA_ENABLE, OUTPUT);
  digitalWrite(PA_ENABLE, LOW);
  i2s.setPins(I2S_BCLK, I2S_WS, I2S_DOUT, I2S_DIN, I2S_MCLK);
  i2sOk = i2s.begin(I2S_MODE_STD, AUDIO_RATE, I2S_DATA_BIT_WIDTH_16BIT,
                    I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH);
  if (!i2sOk) return false;

  es8311_handle_t es = es8311_create(0, ADDR_DAC);
  if (es) {
    const es8311_clock_config_t clk = {
      .mclk_inverted = false, .sclk_inverted = false, .mclk_from_mclk_pin = true,
      .mclk_frequency = AUDIO_RATE * 256, .sample_frequency = AUDIO_RATE
    };
    dacOk = es8311_init(es, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) == ESP_OK;
    if (dacOk) {
      es8311_sample_frequency_config(es, clk.mclk_frequency, clk.sample_frequency);
      es8311_voice_volume_set(es, 70, NULL);
    }
  }
  adcOk = es7210Begin();
  return dacOk;
}

// One tone. Short, quiet-ish; the amp is only on while playing.
static void playTone(float hz, int ms, float vol = 0.35f) {
  if (!dacOk) return;
  digitalWrite(PA_ENABLE, HIGH);
  const int N = 256;
  int16_t buf[N * 2];
  int total = AUDIO_RATE * ms / 1000;
  static float ph = 0;
  float step = 2.0f * PI * hz / AUDIO_RATE;
  for (int done = 0; done < total; done += N) {
    for (int i = 0; i < N; i++) {
      float env = 1.0f;
      int k = done + i;
      if (k < 160) env = k / 160.0f;                       // soft start
      if (total - k < 160) env = max(0, total - k) / 160.0f; // soft stop
      int16_t s = (int16_t)(sinf(ph) * 32000 * vol * env);
      ph += step; if (ph > 2 * PI) ph -= 2 * PI;
      buf[i * 2] = s; buf[i * 2 + 1] = s;
    }
    i2s.write((uint8_t *)buf, sizeof(buf));
  }
}

// Quiet tail before the amp switches off, so there's no pop
static void silence(int ms) {
  if (!dacOk) return;
  int16_t buf[256 * 2] = { 0 };
  int total = AUDIO_RATE * ms / 1000;
  for (int done = 0; done < total; done += 256) i2s.write((uint8_t *)buf, sizeof(buf));
}
static void ampOff() { silence(60); digitalWrite(PA_ENABLE, LOW); }

// Start-up chime: three rising notes
static void playChime() {
  playTone(784, 120); playTone(988, 120); playTone(1319, 220);
  ampOff();
}

// One rotor blade slap: buzzy square wave + a little noise, fast fade.
// Small watch speakers can't play deep bass, so the "whop" sits at 180-400 Hz
// and the buzz (harmonics) makes it sound lower than it is.
static void playWhop(float hz, int ms, float vol) {
  if (!dacOk) return;
  digitalWrite(PA_ENABLE, HIGH);
  const int N = 256;
  int16_t buf[N * 2];
  int total = AUDIO_RATE * ms / 1000;
  static float ph = 0;
  for (int done = 0; done < total; done += N) {
    for (int i = 0; i < N; i++) {
      int k = done + i;
      float env = k < total ? 1.0f - (float)k / total : 0;      // decays to 0: no click
      env *= env;
      float sq = (ph < PI) ? 1.0f : -1.0f;
      float noise = ((esp_random() & 0xFFFF) / 32768.0f - 1.0f) * 0.35f;
      int16_t s = (int16_t)((sq * 0.65f + noise) * 30000 * vol * env);
      ph += 2.0f * PI * hz / AUDIO_RATE; if (ph > 2 * PI) ph -= 2 * PI;
      buf[i * 2] = s; buf[i * 2 + 1] = s;
    }
    i2s.write((uint8_t *)buf, sizeof(buf));
  }
}

// Rotor spin-up: whops that start slow and low, then speed up and rise
static void playRotor() {
  int gap = 280;
  float hz = 180;
  for (int i = 0; i < 22; i++) {
    playWhop(hz, 70, 0.55f);
    silence(gap);                 // amp stays on between slaps
    gap = max(45, gap - 14);
    hz = min(400.0f, hz + 10);
  }
  ampOff();
}

// Loudest mic sample in the next ~30 ms (0 - 32767)
static int micPeak() {
  if (!i2sOk) return -1;
  int16_t buf[512 * 2];
  size_t n = i2s.readBytes((char *)buf, sizeof(buf));
  int peak = 0;
  for (size_t i = 0; i < n / 2; i++) peak = max(peak, abs((int)buf[i]));
  return peak;
}
