#pragma once
#include <Arduino.h>
#include "hw.h"

// Shared System Services — boot checks, mode selection menu, passive mode, uptime.
// Identical on the game-only and party-only builds (SYSTEM_REQUIREMENTS.md §14.3).
// Call hw_led_init() / hw_btn_init() before any of these.

const char* sys_uptime_str();          // "XhYYmZZs"

// ---- Boot ----
void sys_boot();                       // log reset reason; clear passive retry counter on cold start / brownout
bool sys_boot_yellow_held();           // Yellow held at boot → waits for release, returns true (enter mode selection)
bool sys_boot_stuck_button();          // any button held > STUCK_BUTTON_MS → enters passive, returns true

// ---- Mode selection (blocking) ----
// names: mode name per button {BLUE, RED, GREEN, YELLOW}; hints: extra menu text ("" for none).
// available (optional): false = button has no mode yet → logs "not available yet", menu stays open.
// Returns the pressed button. Yellow held 3 s restarts to the default mode.
Color sys_mode_select(const char* const names[4], const char* const hints[4],
                      const bool available[4] = nullptr);

// ---- Passive mode ----
void sys_enter_passive(const char* reason);
bool sys_is_passive();
void sys_passive_tick();               // call every loop tick while passive

// ---- Runtime ----
bool sys_yellow_exit();                // Yellow held >= YELLOW_EXIT_HOLD_MS (caller stops its mode, then restarts)
void sys_uptime_tick(const char* modeName); // [SYS] Uptime log every 5 min
void sys_ghost_monitor_reset();
bool sys_ghost_monitor_tick();         // true on ghost storm (caller stops its mode, then enters passive)
