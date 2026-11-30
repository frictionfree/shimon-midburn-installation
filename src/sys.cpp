#include <esp_system.h>
#include <math.h>
#include "sys.h"

// Shared System Services (moved from main.cpp, Dec 2026). Identical on game-only and party-only.

const char* sys_uptime_str() {
  static char buf[16];
  unsigned long s = millis() / 1000;
  snprintf(buf, sizeof(buf), "%luh%02lum%02lus", s / 3600, (s % 3600) / 60, s % 60);
  return buf;
}

// ---- Persistent state (survives SW restart; cleared to 0 on power-on) ----
RTC_DATA_ATTR static uint8_t rtcPassiveRetries; // counts passive-mode auto-restart attempts

// ---- System health ----
static bool          passive        = false;
static unsigned long passiveEnterMs = 0;
static char          passiveReason[48];

// ---- Ghost storm monitor state ----
static bool          gsRawActive[4];
static bool          gsGotDebounced[4];
static unsigned long gsRawStartMs[4];
static uint8_t       gsWindowCount = 0;
static unsigned long gsWindowStart = 0;

// =============================================================================
// BOOT
// =============================================================================
void sys_boot() {
  esp_reset_reason_t resetReason = esp_reset_reason();
  // Clear retry counter on cold start or brownout
  if (resetReason == ESP_RST_POWERON || resetReason == ESP_RST_BROWNOUT) {
    rtcPassiveRetries = 0;
    Serial.println("[BOOT] Cold start — passive retry counter cleared.");
  }
  Serial.printf("[BOOT] Reset reason=%d  passiveRetries=%u\n",
                (int)resetReason, (unsigned)rtcPassiveRetries);
}

bool sys_boot_yellow_held() {
  // Yellow held at boot → mode selection (user holds Yellow through the restart)
  if (!hw_btn_raw(YELLOW)) return false;
  Serial.println("[BOOT] Yellow held: entering mode selection.");
  while (hw_btn_raw(YELLOW)) delay(10);  // wait for release
  delay(50);
  hw_btn_reset_edges();
  return true;
}

bool sys_boot_stuck_button() {
  static char stuckBuf[40];
  for (int i = 0; i < 4; i++) {
    Color c = (Color)i;
    unsigned long t = millis();
    while (hw_btn_raw(c) && millis() - t < STUCK_BUTTON_MS) delay(10);
    if (hw_btn_raw(c)) {
      snprintf(stuckBuf, sizeof(stuckBuf), "Stuck button: %s", hw_led_name(c));
      sys_enter_passive(stuckBuf);
      return true;
    }
  }
  return false;
}

// =============================================================================
// MODE SELECTION  (blocking — only reached via Yellow held at boot)
// =============================================================================
static void selConfirmAnimation() {
  for (int lap = 0; lap < 2; lap++) {
    for (int i = 0; i < 4; i++) {
      hw_led_duty((Color)i, 180); delay(120); hw_led_duty((Color)i, 0);
    }
  }
  uint8_t f[4] = {180, 180, 180, 180};
  hw_led_all_set(f);
  delay(300);
  hw_led_all_off();
}

Color sys_mode_select(const char* const names[4], const char* const hints[4],
                      const bool available[4]) {
  static const char* const BTN_LABEL[4] = {"BLUE  ", "RED   ", "GREEN ", "YELLOW"};
  Serial.println("\n=== MODE SELECTION ===");
  for (int i = 0; i < 4; i++) {
    Serial.printf("  %s -> %s%s%s\n", BTN_LABEL[i], names[i], hints[i][0] ? "  " : "", hints[i]);
  }
  static const Color SEL_COLORS[] = {BLUE, RED, GREEN, YELLOW};
  uint8_t rotSlot = 0;
  hw_led_duty(SEL_COLORS[0], 180);
  unsigned long ledTimer = millis();
  while (true) {
    unsigned long now = millis();
    hw_btn_update();
    if (now - ledTimer >= 1000UL) {
      hw_led_duty(SEL_COLORS[rotSlot], 0);
      rotSlot = (rotSlot + 1) % 4;
      hw_led_duty(SEL_COLORS[rotSlot], 180);
      ledTimer = now;
    }
    // Yellow 3s in mode selection → restart to default mode
    // Wait for release first so Yellow isn't held on the next boot
    if (hw_btn_held_ms(YELLOW) >= YELLOW_EXIT_HOLD_MS) {
      hw_led_all_off();
      Serial.println("[SYS] Yellow 3s in mode selection: restarting to default mode.");
      while (hw_btn_raw(YELLOW)) delay(10);
      delay(200); ESP.restart();
    }
    Color pressed;
    if (hw_btn_any_edge(&pressed)) {
      if (available && !available[pressed]) {
        Serial.printf("[MODE] %s: not available yet\n", names[pressed]);
        continue;
      }
      hw_led_all_off();
      Serial.printf("[MODE] %s selected.\n", names[pressed]);
      selConfirmAnimation();
      return pressed;
    }
    delay(10);
  }
}

// =============================================================================
// PASSIVE MODE
// =============================================================================
void sys_enter_passive(const char* reason) {
  if (passive) return;
  passive        = true;
  passiveEnterMs = millis();
  snprintf(passiveReason, sizeof(passiveReason), "%s", reason);
  hw_led_all_off();
  Serial.printf("[PASSIVE] Entering at %s: %s\n", sys_uptime_str(), passiveReason);
  Serial.printf("[PASSIVE] Retry budget: %u/%u (auto-restart in %lu s)\n",
                (unsigned)rtcPassiveRetries, (unsigned)PASSIVE_MAX_RETRIES,
                (unsigned long)(PASSIVE_RETRY_INTERVAL_MS / 1000));
}

bool sys_is_passive() { return passive; }

void sys_passive_tick() {
  unsigned long now = millis();

  // Slow RED breathing — signals "alive but unhealthy"
  uint8_t duty = (uint8_t)(20.0f + 25.0f * sinf((float)(now % 3000) * 6.2832f / 3000.0f));
  hw_led_duty(RED, duty);

  // Manual exit: hold Yellow → mode selection (keep holding through reboot)
  if (hw_btn_held_ms(YELLOW) >= YELLOW_EXIT_HOLD_MS) {
    hw_led_all_off();
    Serial.println("[PASSIVE] Yellow held: restarting to mode selection.");
    delay(200); ESP.restart();
  }

  // Auto-restart (up to PASSIVE_MAX_RETRIES attempts)
  if (rtcPassiveRetries < PASSIVE_MAX_RETRIES) {
    if (now - passiveEnterMs >= PASSIVE_RETRY_INTERVAL_MS) {
      rtcPassiveRetries++;
      hw_led_all_off();
      Serial.printf("[PASSIVE] Auto-restart attempt %u/%u — restarting to default mode.\n",
                    (unsigned)rtcPassiveRetries, (unsigned)PASSIVE_MAX_RETRIES);
      delay(200); ESP.restart();
    }
    // Periodic status log (every 60 s)
    static unsigned long lastLog = 0;
    if (now - lastLog >= 60000UL) {
      lastLog = now;
      Serial.printf("[PASSIVE] %s — auto-restart in %lu s (attempt %u/%u)\n",
                    passiveReason,
                    (PASSIVE_RETRY_INTERVAL_MS - (now - passiveEnterMs)) / 1000,
                    (unsigned)(rtcPassiveRetries + 1), (unsigned)PASSIVE_MAX_RETRIES);
    }
  }
  // Max retries reached: stay dark indefinitely until power-cycle or yellow 3s
}

// =============================================================================
// RUNTIME
// =============================================================================
bool sys_yellow_exit() {
  return hw_btn_held_ms(YELLOW) >= YELLOW_EXIT_HOLD_MS;
}

void sys_uptime_tick(const char* modeName) {
  // Periodic uptime heartbeat (every 5 min)
  static unsigned long lastUptimeLog = 0;
  if (millis() - lastUptimeLog >= 300000UL) {
    lastUptimeLog = millis();
    Serial.printf("[SYS] Uptime: %s  mode=%s\n", sys_uptime_str(), modeName);
  }
}

// =============================================================================
// GHOST STORM MONITOR
// =============================================================================
void sys_ghost_monitor_reset() {
  memset(gsRawActive,    0, sizeof(gsRawActive));
  memset(gsGotDebounced, 0, sizeof(gsGotDebounced));
  gsWindowCount = 0;
  gsWindowStart = millis();
}

bool sys_ghost_monitor_tick() {
  unsigned long now = millis();

  // Slide the window
  if (now - gsWindowStart > GHOST_STORM_WINDOW_MS) {
    gsWindowStart = now;
    gsWindowCount = 0;
  }

  for (int i = 0; i < 4; i++) {
    Color c        = (Color)i;
    bool  raw      = hw_btn_raw(c);
    bool  debounced = hw_btn_pressed(c);

    if (!gsRawActive[i]) {
      if (raw) {
        gsRawActive[i]    = true;
        gsGotDebounced[i] = false;
        gsRawStartMs[i]   = now;
      }
    } else {
      if (debounced) gsGotDebounced[i] = true;
      if (!raw) {
        if (!gsGotDebounced[i]) {
          // Raw LOW resolved without debounce confirmation → ghost
          gsWindowCount++;
          Serial.printf("[GHOST] %s dur=%lums window=%u/%u\n",
                        hw_led_name(c), now - gsRawStartMs[i],
                        (unsigned)gsWindowCount, (unsigned)GHOST_STORM_COUNT);
          if (gsWindowCount >= GHOST_STORM_COUNT) return true;
        }
        gsRawActive[i]    = false;
        gsGotDebounced[i] = false;
      }
    }
  }
  return false;
}
