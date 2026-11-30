#include <Arduino.h>
#include "shimon.h"
#include "hw.h"
#include "sys.h"
#include "mode_party.h"
#include "mode_diagnostic.h"

// Shimon Party - Top-level orchestrator (party-only build, Variant P board)
//
// Boot behaviour:
//   Power-on / crash    → auto-start Party Mode (no operator intervention needed)
//   Yellow held at boot → Mode Selection (hold Yellow until LEDs go off and menu appears)
//
// Mode Selection (blocking, shared sys_mode_select()):
//   BLUE   → Party Mode
//   RED    → Diagnostic Mode   (buttons + live MIDI/I2S monitor)
//   GREEN  → reserved          (open item OI-2)
//   YELLOW → Stress Test Mode  (not available yet — P4)
//
// Boot checks, mode menu, passive mode and uptime logging live in the shared sys.cpp.

// ---- Mode ----
enum TopMode : uint8_t { PARTY_MODE = 0, DIAG_MODE = 1 };
static TopMode activeMode = PARTY_MODE;

static const char* const MODE_NAMES[4] = {   // indexed by Color: BLUE, RED, GREEN, YELLOW
  "Party Mode", "Diagnostic Mode", "Green", "Stress Test Mode"
};
static const char* const MODE_HINTS[4] = {
  "", "(buttons + MIDI/I2S monitor)", "(reserved)", "(not available yet)"
};
static const bool MODE_AVAILABLE[4] = { true, true, false, false };

static const char* modeName() {
  return (activeMode == DIAG_MODE) ? "diag" : "party";
}

static void stopActiveMode() {
  switch (activeMode) {
    case DIAG_MODE: diag_stop();  break;
    default:        party_stop(); break;
  }
}

// =============================================================================
// SETUP
// =============================================================================
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== Shimon Party v" SHIMON_VERSION " ===");
  hw_led_init();
  hw_btn_init();
  sys_boot();

  // --- Mode decision ---
  // Yellow held at boot → mode selection (user holds Yellow through the restart)
  // Otherwise → stuck button check → auto-start Party Mode
  if (sys_boot_yellow_held()) {
    Color sel = sys_mode_select(MODE_NAMES, MODE_HINTS, MODE_AVAILABLE);  // only available modes return
    activeMode = (sel == RED) ? DIAG_MODE : PARTY_MODE;
  } else {
    if (sys_boot_stuck_button()) return;  // passive mode entered
    activeMode = PARTY_MODE;
    Serial.println("[BOOT] Auto-start: Party Mode.");
  }

  switch (activeMode) {
    case DIAG_MODE: diag_init();  break;
    default:        party_init(); break;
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

  sys_uptime_tick(modeName());

  switch (activeMode) {
    case DIAG_MODE: diag_tick();  break;
    default:        party_tick(); break;
  }
}
