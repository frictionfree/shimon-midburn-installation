/*
  Diagnostic Mode (party-only build) - field check of the Variant P board
  Buttons: press = its wing on + serial log, release = off; ghost clicks logged.
  Signals (no button held): GREEN flashes on each MIDI beat, BLUE = I2S level meter,
  RED slow blink when neither MIDI clock nor audio is present.
  Serial status line every 1 s. Hold YELLOW 3s: exit (handled by main.cpp).
  I2S config and decode match Party Mode (slave, stereo, 24-bit right-justified).
*/

#include <Arduino.h>
#include <math.h>
#include "driver/i2s.h"
#include "shimon.h"
#include "hw.h"
#include "mode_diagnostic.h"

// ---- Tunables ----
static constexpr uint8_t  DIAG_BTN_DUTY        = 200;
static constexpr uint8_t  DIAG_BEAT_DUTY       = 180;     // GREEN beat flash
static constexpr uint32_t DIAG_BEAT_FLASH_MS   = 80;
static constexpr uint8_t  DIAG_NOSIG_DUTY      = 120;     // RED slow blink
static constexpr uint32_t DIAG_SIGNAL_LOSS_MS  = 1500;    // matches Party Mode CLOCK_LOSS_US / AUDIO_LOSS_US
static constexpr float    DIAG_AUDIO_MIN_RMS   = 0.004f;  // matches Party Mode AUDIO_PRESENT_MIN_RMS
static constexpr float    DIAG_METER_FULL_RMS  = 0.25f;   // RMS that drives the BLUE meter to full
static constexpr uint32_t DIAG_METER_WIN_MS    = 50;
static constexpr uint32_t DIAG_STATUS_MS       = 1000;

// ---- MIDI (UART1) ----
static HardwareSerial diagMidi(1);
static uint32_t midiTicksSec, midiBytesSec;
static uint32_t midiTickCount;           // ticks since entry (beat = 24)
static uint32_t midiStarts, midiStops, midiConts;
static uint32_t lastBeatUs;
static float    midiBpm;
static unsigned long lastTickMs;
static bool     seenTick;

// ---- I2S ----
static constexpr i2s_port_t DIAG_I2S_PORT   = I2S_NUM_0;
static constexpr int        DIAG_I2S_FRAMES = 256;
static bool     i2sOk;
static uint32_t i2sFramesSec;
static double   i2sSumSqSec;
static float    i2sPeakSec;
static double   meterSumSq;
static uint32_t meterN;
static float    meterRms;
static unsigned long meterMs;
static unsigned long lastAudioMs;
static bool     seenAudio;

// ---- Buttons ----
static bool          wasPressed[4];
static bool          rawActive[4];
static bool          rawDebounced[4];
static unsigned long rawStartMs[4];

// ---- Indicators / status ----
static unsigned long beatFlashUntil;
static unsigned long statusMs;

static bool i2sStart() {
  i2s_config_t cfg = {};
  cfg.mode                 = (i2s_mode_t)(I2S_MODE_SLAVE | I2S_MODE_RX);
  cfg.sample_rate          = I2S_SAMPLE_RATE;
  cfg.bits_per_sample      = I2S_BITS_PER_SAMPLE_32BIT;
  cfg.channel_format       = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags     = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count        = 6;
  cfg.dma_buf_len          = 256;
  cfg.use_apll             = false;

  i2s_pin_config_t pins = {};
  pins.bck_io_num   = I2S_PIN_BCLK;
  pins.ws_io_num    = I2S_PIN_LRCK;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num  = I2S_PIN_DATA;

  esp_err_t err = i2s_driver_install(DIAG_I2S_PORT, &cfg, 0, nullptr);
  if (err != ESP_OK) {
    Serial.printf("  I2S driver install FAILED (err=%d) — button/MIDI test still functional.\n", (int)err);
    return false;
  }
  i2s_set_pin(DIAG_I2S_PORT, &pins);
  i2s_zero_dma_buffer(DIAG_I2S_PORT);
  return true;
}

void diag_init() {
  Serial.println("\n=== DIAGNOSTIC MODE ===");
  Serial.println("  Press any button: its wing lights while held.");
  Serial.println("  No button held: GREEN = MIDI beat, BLUE = audio level, RED blink = no MIDI and no audio.");
  Serial.println("  Hold YELLOW 3s: return to mode selection.");

  memset(wasPressed,   0, sizeof(wasPressed));
  memset(rawActive,    0, sizeof(rawActive));
  memset(rawDebounced, 0, sizeof(rawDebounced));
  hw_led_all_off();
  hw_btn_set_fast(true);

  for (int b = 0; b < 2; b++) {
    hw_led_duty(BLUE, 200); delay(200); hw_led_duty(BLUE, 0); delay(150);
  }

  midiTicksSec = midiBytesSec = midiTickCount = 0;
  midiStarts = midiStops = midiConts = 0;
  lastBeatUs = 0; midiBpm = 0.0f; lastTickMs = 0; seenTick = false;
  diagMidi.begin(MIDI_BAUD_RATE, SERIAL_8N1, MIDI_PIN_RX, -1);
  Serial.printf("  MIDI: listening on GPIO%d at %lu bps.\n", MIDI_PIN_RX, (unsigned long)MIDI_BAUD_RATE);

  i2sFramesSec = 0; i2sSumSqSec = 0.0; i2sPeakSec = 0.0f;
  meterSumSq = 0.0; meterN = 0; meterRms = 0.0f; meterMs = millis();
  lastAudioMs = 0; seenAudio = false;
  i2sOk = i2sStart();
  if (i2sOk) Serial.printf("  I2S: slave RX, BCLK=%d LRCK=%d DATA=%d, %d Hz.\n",
                           I2S_PIN_BCLK, I2S_PIN_LRCK, I2S_PIN_DATA, I2S_SAMPLE_RATE);

  beatFlashUntil = 0;
  statusMs = millis();
  Serial.println("[DIAG] Ready.");
}

static void midiTick() {
  while (diagMidi.available() > 0) {
    uint8_t b = (uint8_t)diagMidi.read();
    midiBytesSec++;
    if (b == 0xF8) {                         // CLOCK
      midiTicksSec++;
      midiTickCount++;
      lastTickMs = millis();
      if (!seenTick) { seenTick = true; Serial.println("[DIAG] MIDI clock detected."); }
      if (midiTickCount % 24 == 0) {         // beat
        uint32_t us = micros();
        if (lastBeatUs != 0 && us != lastBeatUs) midiBpm = 60000000.0f / (float)(us - lastBeatUs);
        lastBeatUs = us;
        beatFlashUntil = millis() + DIAG_BEAT_FLASH_MS;
      }
    } else if (b == 0xFA) { midiStarts++; midiTickCount = 0; Serial.println("[DIAG] MIDI START"); }
    else if (b == 0xFB) { midiConts++;  Serial.println("[DIAG] MIDI CONTINUE"); }
    else if (b == 0xFC) { midiStops++;  Serial.println("[DIAG] MIDI STOP"); }
  }
}

static void i2sTick() {
  if (!i2sOk) return;
  static int32_t buf[DIAG_I2S_FRAMES * 2];
  size_t bytesRead = 0;
  if (i2s_read(DIAG_I2S_PORT, buf, sizeof(buf), &bytesRead, 0) != ESP_OK || bytesRead == 0) return;

  const int frames = (bytesRead / 4) / 2;
  double blockSumSq = 0.0;
  for (int i = 0; i < frames; i++) {
    const int32_t vL = buf[i * 2 + 0] >> 8;   // 24-bit right-justified decode (hardware-baseline.md §9)
    const int32_t vR = buf[i * 2 + 1] >> 8;
    const float x = 0.5f * ((float)vL + (float)vR) * (1.0f / 8388608.0f);
    const float ax = fabsf(x);
    if (ax > i2sPeakSec) i2sPeakSec = ax;
    blockSumSq += (double)(x * x);
  }
  i2sFramesSec += frames;
  i2sSumSqSec  += blockSumSq;
  meterSumSq   += blockSumSq;
  meterN       += frames;

  if (frames > 0 && sqrtf((float)(blockSumSq / frames)) >= DIAG_AUDIO_MIN_RMS) {
    lastAudioMs = millis();
    if (!seenAudio) { seenAudio = true; Serial.println("[DIAG] Audio detected."); }
  }
}

static void buttonsTick(unsigned long now) {
  for (int i = 0; i < 4; i++) {
    Color c       = (Color)i;
    bool  raw     = hw_btn_raw(c);
    bool  pressed = hw_btn_pressed(c);

    // Ghost monitoring: raw LOW that resolves without debounce confirmation
    if (!rawActive[i]) {
      if (raw) {
        rawActive[i]    = true;
        rawDebounced[i] = false;
        rawStartMs[i]   = now;
      }
    } else {
      if (pressed) rawDebounced[i] = true;
      if (!raw) {
        if (!rawDebounced[i]) {
          Serial.printf("[DIAG] GHOST: %s  dur=%lums\n", hw_led_name(c), now - rawStartMs[i]);
        }
        rawActive[i]    = false;
        rawDebounced[i] = false;
      }
    }

    if (hw_btn_edge(c)) {
      Serial.printf("[DIAG] PRESS: %s\n", hw_led_name(c));
      wasPressed[i] = true;
    }
    if (wasPressed[i] && !pressed) {
      Serial.printf("[DIAG] RELEASE: %s\n", hw_led_name(c));
      wasPressed[i] = false;
    }
  }
}

static void indicatorsTick(unsigned long now) {
  uint8_t duties[4] = {0, 0, 0, 0};
  bool anyHeld = false;
  for (int i = 0; i < 4; i++) {
    if (wasPressed[i]) { duties[i] = DIAG_BTN_DUTY; anyHeld = true; }
  }

  if (!anyHeld) {
    // BLUE level meter (updated every DIAG_METER_WIN_MS)
    if (now - meterMs >= DIAG_METER_WIN_MS) {
      meterRms   = (meterN > 0) ? sqrtf((float)(meterSumSq / (double)meterN)) : 0.0f;
      meterSumSq = 0.0; meterN = 0; meterMs = now;
    }
    if (meterRms >= DIAG_AUDIO_MIN_RMS) {
      // Jump to the minimum visible duty, then scale (MOSFET rule — hardware-baseline.md §11.1)
      float level = meterRms / DIAG_METER_FULL_RMS;
      if (level > 1.0f) level = 1.0f;
      duties[BLUE] = (uint8_t)(HW_PWM_MIN_DUTY + level * (255 - HW_PWM_MIN_DUTY));
    }

    bool clockPresent = seenTick  && (now - lastTickMs  < DIAG_SIGNAL_LOSS_MS);
    bool audioPresent = seenAudio && (now - lastAudioMs < DIAG_SIGNAL_LOSS_MS);
    if (clockPresent && now < beatFlashUntil) duties[GREEN] = DIAG_BEAT_DUTY;
    if (!clockPresent && !audioPresent) duties[RED] = ((now / 1000) & 1) ? DIAG_NOSIG_DUTY : 0;
  }

  hw_led_all_set(duties);  // global power cap applies
}

static void statusTick(unsigned long now) {
  if (now - statusMs < DIAG_STATUS_MS) return;
  float secs = (float)(now - statusMs) / 1000.0f;
  statusMs = now;

  char midiPart[96];
  if (midiTicksSec > 0) {
    snprintf(midiPart, sizeof(midiPart), "bpm=%.1f ticks/s=%.1f start=%lu stop=%lu cont=%lu",
             midiBpm, midiTicksSec / secs,
             (unsigned long)midiStarts, (unsigned long)midiStops, (unsigned long)midiConts);
  } else if (midiBytesSec > 0) {
    snprintf(midiPart, sizeof(midiPart), "no clock (%lu other bytes)", (unsigned long)midiBytesSec);
  } else {
    snprintf(midiPart, sizeof(midiPart), "none");
  }

  char i2sPart[96];
  if (!i2sOk) {
    snprintf(i2sPart, sizeof(i2sPart), "driver failed");
  } else if (i2sFramesSec == 0) {
    snprintf(i2sPart, sizeof(i2sPart), "no frames (no clock from converter?)");
  } else {
    float rms = sqrtf((float)(i2sSumSqSec / (double)i2sFramesSec));
    snprintf(i2sPart, sizeof(i2sPart), "%s rms=%.4f peak=%.3f frames/s=%.0f",
             (rms >= DIAG_AUDIO_MIN_RMS) ? "audio" : "silent",
             rms, i2sPeakSec, i2sFramesSec / secs);
  }

  Serial.printf("[DIAG] MIDI: %s | I2S: %s\n", midiPart, i2sPart);

  midiTicksSec = 0; midiBytesSec = 0;
  i2sFramesSec = 0; i2sSumSqSec = 0.0; i2sPeakSec = 0.0f;
}

void diag_tick() {
  unsigned long now = millis();
  midiTick();
  i2sTick();
  buttonsTick(now);
  indicatorsTick(now);
  statusTick(now);
}

void diag_stop() {
  hw_led_all_off();
  hw_btn_set_fast(false);
  diagMidi.end();
  if (i2sOk) { i2s_driver_uninstall(DIAG_I2S_PORT); i2sOk = false; }
  Serial.println("[DIAG] Mode stopped.");
}
