#include <Arduino.h>
#include "shimon.h"
#include "hw.h"
#include "sys.h"
#include "mode_game.h"
#include "mode_stress.h"
#include "mode_diagnostic.h"
#include "mode_stats.h"

// Shimon - Top-level orchestrator (Event: Game + Stress Test + Diagnostic + Stats)
//
// Boot behaviour:
//   Power-on / crash    → auto-start Game Mode (no operator intervention needed)
//   Yellow held at boot → Mode Selection (hold Yellow until LEDs go off and menu appears)
//
// Mode Selection (blocking, shared sys_mode_select()):
//   BLUE   → Game Mode
//   RED    → Diagnostic Mode
//   GREEN  → Stats Mode (Wi-Fi page with game counter + high scores)
//   YELLOW → Stress Test Mode  (hold 3s → restart to game mode)
//
// Boot checks, mode menu, passive mode and uptime logging live in the shared sys.cpp.

// ---- Mode ----
enum TopMode : uint8_t { GAME_MODE = 0, STRESS_MODE = 1, DIAG_MODE = 2, STATS_MODE = 3 };
static TopMode activeMode = GAME_MODE;

static const char* const MODE_NAMES[4] = {   // indexed by Color: BLUE, RED, GREEN, YELLOW
  "Game Mode", "Diagnostic Mode", "Stats Mode", "Stress Test Mode"
};
static const char* const MODE_HINTS[4] = {
  "", "", "(Wi-Fi \"" STATS_WIFI_SSID "\", http://192.168.4.1)", "(hold 3s = restart to game mode)"
};

static TopMode modeForButton(Color c) {
  switch (c) {
    case BLUE:  return GAME_MODE;
    case RED:   return DIAG_MODE;
    case GREEN: return STATS_MODE;
    default:    return STRESS_MODE;
  }
}

static void stopActiveMode() {
  switch (activeMode) {
    case STRESS_MODE: stress_stop(); break;
    case DIAG_MODE:   diag_stop();   break;
    case STATS_MODE:  stats_mode_stop(); break;
    default:          game_stop();   break;
  }
}

// =============================================================================
// SETUP
// =============================================================================
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== Shimon v" SHIMON_VERSION " ===");
  hw_led_init();
  hw_btn_init();
  sys_boot();

  // --- Mode decision ---
  // Yellow held at boot → mode selection (user holds Yellow through the restart)
  // Otherwise → stuck button check → auto-start Game Mode
  if (sys_boot_yellow_held()) {
    activeMode = modeForButton(sys_mode_select(MODE_NAMES, MODE_HINTS));
  } else {
    if (sys_boot_stuck_button()) return;  // passive mode entered
    activeMode = GAME_MODE;
    Serial.println("[BOOT] Auto-start: Game Mode.");
  }

  switch (activeMode) {
    case STRESS_MODE: stress_init(); break;
    case DIAG_MODE:   diag_init();   break;
    case STATS_MODE:  stats_mode_init(); break;
    default:          game_init();   break;
  }

  // --- Post-init health check (game mode: DFPlayer) ---
  if (activeMode == GAME_MODE && !game_dfpOk()) {
    game_stop();
    sys_enter_passive("DFPlayer init failed");
    return;
  }

  // Ghost storm monitor: sys_ghost_monitor_tick() is available but not called (trigger disabled)
  sys_ghost_monitor_reset();
  Serial.println("[BOOT] Ready.");
}

// =============================================================================
// LOOP
// =============================================================================
void loop() {
  hw_btn_update();

  // Passive mode: suspend all other logic
  if (sys_is_passive()) {
    sys_passive_tick();
    return;
  }

  // Yellow 3s from any active mode → restart to mode selection
  if (sys_yellow_exit()) {
    Serial.println("[SYS] Yellow held: restarting to mode selection.");
    stopActiveMode();
    delay(200); ESP.restart();
  }

  // DFPlayer consecutive timeout check (game mode only)
  if (activeMode == GAME_MODE && game_audioFailCount() >= AUDIO_FAIL_THRESHOLD) {
    game_stop();
    sys_enter_passive("DFPlayer unresponsive");
    return;
  }

  sys_uptime_tick((activeMode == STRESS_MODE) ? "stress"
                : (activeMode == DIAG_MODE)   ? "diag"
                : (activeMode == STATS_MODE)  ? "stats"
                :                               "game");

  switch (activeMode) {
    case STRESS_MODE: stress_tick(); break;
    case DIAG_MODE:   diag_tick();   break;
    case STATS_MODE:  stats_mode_tick(); break;
    default:          game_tick();   break;
  }
}
