#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>

// =============================================================================
// SHIMON - SHARED BOARD HEADER
// =============================================================================
// Pins, hardware limits and system constants shared by the game-only and
// party-only builds. This file must stay identical on both branches —
// change it only on `hw/common` (see SYSTEM_REQUIREMENTS.md §14).
// Build-specific settings belong in shimon.h.
// =============================================================================

// Matches verified wiring as of Nov 2025 (Channel 1=Blue, 2=Red, 3=Green, 4=Yellow)
// Both board variants (G = game, P = party) use this pin map. Pins of parts not fitted
// on a variant stay defined here and unused — never reassign a GPIO between variants.

// --- Hardware Pin Configuration ---
// LED strip MOSFET gates (all on right header now)
constexpr uint8_t LED_BLUE   = 23;  // Blue  strip gate (GPIO23)
constexpr uint8_t LED_RED    = 19;  // Red   strip gate (GPIO19)
constexpr uint8_t LED_GREEN  = 18;  // Green strip gate (GPIO18)
constexpr uint8_t LED_YELLOW = 5;   // Yellow strip gate (GPIO5)

// Button inputs (to GND, use INPUT_PULLUP)
// All four pins are on the right header, grouped together away from LED pins.
constexpr uint8_t BTN_BLUE   = 26;  // Blue  button input (GPIO26) — moved from GPIO32 Mar 2026
constexpr uint8_t BTN_RED    = 13;  // Red   button input (GPIO13)
constexpr uint8_t BTN_GREEN  = 14;  // Green button input (GPIO14)
constexpr uint8_t BTN_YELLOW = 27;  // Yellow button input (GPIO27)

// Button LEDs - HARDWARE-CONTROLLED (GPIOs UNUSED/RESERVED)
// NOTE: Button LEDs are hardwired to mirror LED strips via MOSFET channels.
// Button LEDs automatically turn on/off when LED strips do (hardware-controlled).
// NOTE: GPIO26 is now BTN_BLUE; GPIO32 is now I2S DATA; GPIO33 is now I2S BCLK.

constexpr uint8_t LED_SERVICE = 2;  // Service/heartbeat LED pin (onboard LED)

// DFPlayer Mini pins (Serial2) — Variant G only
constexpr uint8_t DFPLAYER_RX = 16;  // ESP32 pin connected to DFPlayer TX
constexpr uint8_t DFPLAYER_TX = 17;  // ESP32 pin connected to DFPlayer RX

// I2S audio input (SPDIF→I2S converter, slave mode) — Variant P only
constexpr int     I2S_PIN_BCLK    = 33;    // Bit clock    (GPIO33) — moved from GPIO26 Mar 2026
constexpr int     I2S_PIN_LRCK    = 25;    // Word select  (GPIO25)
constexpr int     I2S_PIN_DATA    = 32;    // Data in      (GPIO32) — moved from GPIO22 Mar 2026
constexpr int     I2S_SAMPLE_RATE = 48000; // Hz

// MIDI clock input (DIN-5 via 6N138 optocoupler, UART1) — Variant P only
constexpr int      MIDI_PIN_RX    = 34;    // GPIO34 (input-only pin, external 10k pull-up)
constexpr uint32_t MIDI_BAUD_RATE = 31250; // Standard MIDI baud rate

// --- Notes ---
// - Button switches: connect to GND (use INPUT_PULLUP with 10kΩ pull-up + 100nF + 1µF caps to GND).
// - Button LEDs: HARDWARE-CONTROLLED (12V LEDs hardwired to mirror LED strips via MOSFET).
// - MOSFET gates: GPIO → 330Ω → Gate; 10k Gate→GND.
//   Drain → LED strip "–"; strip "+" → +12V rail.
// - Common ground shared between ESP32, PSU, and DFPlayer.
// - Keep TVS diode (SA5.0A) across +5V/GND after main fuse.
// - Add per-channel PTC fuses on LED + lines after tests.
// - See hardware-baseline.md for complete as-built hardware documentation.

// --- Hardware Constraints (FROM AS-BUILT BASELINE - DO NOT MODIFY) ---
// These values are validated in hardware and must be respected by all firmware.

// PWM Minimum Duty (MOSFET Conduction Threshold)
// IRF540N MOSFETs driven at 3.3V do not conduct linearly below this duty value.
// Firmware MUST jump to this minimum on LED activation for instant visual feedback.
constexpr uint8_t PWM_MIN_EFFECTIVE_DUTY = 70;  // Minimum duty for visible LED output (70/255)

// Power Budget Constraint
// LED PSU: 12V / 100W (~8.3A max). Each wing uses ~3A at full brightness.
// hw_led_all_set() enforces this cap: sum of all 4 channel duties must not exceed 320.
// 320/255 × 3A/wing ≈ 3.8A total — safe below the 8.3A limit even with transient peaks.
constexpr uint16_t HW_GLOBAL_DUTY_CAP = 320;

// PWM frequency/resolution: see HW_PWM_FREQ / HW_PWM_BITS in hw.h (12.5 kHz, 8-bit).

// --- Button Debounce Settings ---
// HW_BTN_GHOST_MS_STANDARD: minimum hold time for press confirmation in normal states.
// 15 ms is safe given hardware RC debouncing (10kΩ + 100nF per button); electrical
// ghosts from MOSFET switching are sub-ms and are filtered by the RC network.
// HW_BTN_GHOST_MS_FAST: hold time used in active-input states (SEQ_INPUT, diag Phase B).
// 20 ms compensates for faster loop speed vs original firmware; filters contact bounce
// on release without affecting responsiveness (real taps last 50ms+).
constexpr uint32_t HW_BTN_GHOST_MS_STANDARD = 15;  // Normal debounce hold (ms)
constexpr uint32_t HW_BTN_GHOST_MS_FAST     = 20;  // Fast-input debounce hold (ms)

// --- System Health / Passive Mode (used by sys.cpp) ---
constexpr uint32_t STUCK_BUTTON_MS           = 2000;    // button held at boot to trigger passive (ms)
constexpr uint32_t YELLOW_EXIT_HOLD_MS       = 3000;    // yellow hold to exit to mode selection (ms)
constexpr uint8_t  GHOST_STORM_COUNT         = 10;      // ghost clicks within window to trigger passive
constexpr uint32_t GHOST_STORM_WINDOW_MS     = 30000;   // sliding window for ghost counting (ms)
constexpr uint8_t  PASSIVE_MAX_RETRIES       = 3;       // auto-restart attempts from passive mode
constexpr uint32_t PASSIVE_RETRY_INTERVAL_MS = 300000;  // interval between auto-restarts (ms, 5 min)

#endif // BOARD_H
