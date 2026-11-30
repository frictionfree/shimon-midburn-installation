# Shimon – System Requirements

**Status:** Validated
**Scope:** Shared system behaviors for Game Mode, Party Mode, and Diagnostic Mode

This document defines system-level requirements that apply consistently across all operating modes. Mode-specific requirements are documented separately in `GAME_MODE_REQUIREMENTS.md` and `PARTY_MODE_REQUIREMENTS.md`.

Hardware interfaces and electrical constraints are defined in the frozen `hardware-baseline.md`.

> **On `party-only`:** `PARTY_ONLY_REQUIREMENTS.md` takes precedence. Game documents referenced below exist only on `game-only`; this file is trimmed to party-relevant content in P7.
>
> **Single-purpose builds (Dec 2026):** the unified build is split into two branches — `game-only` (Variant G board) and `party-only` (Variant P board) — that share one hardware layer (§14). Each has its own build document that overrides this one: `GAME_ONLY_REQUIREMENTS.md` and `PARTY_ONLY_REQUIREMENTS.md` (on `party-only`).
>
> **`game-only` branch overrides** (renamed from `event/midburn-oct-2026`, Dec 2026) — this document describes the full build (Game + Party + Diagnostic). On the game-only build, `GAME_ONLY_REQUIREMENTS.md` takes precedence for:
> - **§3.1 / §10 Boot & Mode Selection:** Auto-boot to Game Mode; Mode Selection only when Yellow is held at boot. Menu: Blue=Game, Red=Diagnostic, Green=Stats (Wi-Fi stats page), Yellow=Stress Test (no Party Mode).
> - **§3.2 Universal exit:** Yellow hold is **3 s** (`YELLOW_EXIT_HOLD_MS = 3000`), not 5 s.
> - **§7 Ghost filter:** Fast mode ghost hold is **20 ms** (`HW_BTN_GHOST_MS_FAST`), not 0 ms; `SEQ_INPUT` release uses `hw_btn_pressed()`.
> - **§9 Failure handling:** Passive Mode (stuck button / DFPlayer failure → RED breathing, auto-restart every 5 min, max 3 attempts).
> - **§12 Diagnostic Mode:** Replaced by an interactive button/LED/audio tester with ghost-click logging — no phases.
> - **§8 Stress testing:** Stress Test Mode is an automated click simulation with unexpected-activity monitoring.

---

## 1. Document Hierarchy

```
hardware-baseline.md        ← Frozen hardware truth
        ↓
SYSTEM_REQUIREMENTS.md      ← This document (shared behaviors)
        ↓
    ┌───┼───────────┐
    ↓   ↓           ↓
GAME  PARTY_MODE  DIAG_MODE ← Mode-specific requirements
```

---

## 2. Interaction Model

### Design Evolution

Early sketches used level-based button logic, which led to:
- Re-entrant actions
- Overlapping fades
- Audio contention

### Final Interaction Model (Validated)

- **Edge-based handling only**
- Actions occur on press and release
- No logic executes while a button is held

Button presses trigger:
- Immediate visual response
- Asynchronous fade progression
- A single audio event (Game Mode only)

This model significantly reduced instability and improved perceived responsiveness.

---

## 3. System Mode Lifecycle

### Purpose

This chapter defines system-level interaction rules that govern:
- Operating mode selection
- Mode exit
- Recovery behavior

These rules operate **above** individual modes and are independent of internal mode logic, visual patterns, or synchronization mechanisms.

The goal is to provide a simple, deterministic, and recoverable system lifecycle.

---

### 3.1 Mode Selection State

#### Entry Conditions

The system enters `MODE_SELECTION` under the following conditions:
- Initial power-up
- Any system reboot (manual or software-initiated)
- Forced reboot triggered by the universal reboot gesture

`MODE_SELECTION` is a **blocking state**; the system remains here until the user explicitly selects an operating mode.

#### Visual Feedback

While in `MODE_SELECTION`:
- Blue, Red, and Green LEDs rotate in sequence (1 second each, cyclically)
- Yellow LED is not included in the rotation (reserved for global reset)
- The pattern continues indefinitely (no timeout)

No audio feedback is produced in this state.

#### User Input

Mode selection is performed using a **single button press**:

| Button | Action |
|--------|--------|
| **Blue** | Enter Game Mode |
| **Green** | Enter Party Mode |
| **Red** | Enter Diagnostic Mode |
| **Yellow hold ≥5 s** | Global reboot (see Section 3.2) |

**Notes:**
- A single press on Blue, Green, or Red immediately selects the corresponding mode
- There is no timeout; the system waits indefinitely for a valid selection
- Yellow is only active as the long-hold reboot gesture; a short Yellow press has no effect

#### Confirmation Sequence

Upon valid mode selection:
1. Rotating LED animation stops immediately
2. All LEDs flash in sequence (confirmation animation) as visual confirmation
3. Control transfers to the selected mode

After confirmation, the selected mode assumes full ownership of LED and audio behavior.

---

### 3.2 Universal Mode Exit & Reboot

#### Trigger Gesture

A global reboot gesture is available at all times, regardless of the current mode or internal state:

> **Yellow button held for ≥ 5 seconds**

This gesture is **always active** — detected in the `MODE_SELECTION` loop and in `loop()` via the shared hw layer (`hw_btn_held_ms(YELLOW) >= 5000`). It is not masked by any mode-specific logic.

#### Action

When the reboot gesture is detected:
- The active mode's `*_stop()` function is called before restart (Game: `game_stop()`, Party: `party_stop()`, Diagnostic: `diag_stop()`)
- `game_stop()` must sleep the DFPlayer (`dfPlayer.sleep()`) before releasing its UART, to prevent the chip remaining active and generating heat in the next mode
- The system performs an immediate reboot (`ESP.restart()`)
- No attempt is made to gracefully transition between modes
- After reboot, the system returns to the boot sequence and enters `MODE_SELECTION`

#### Design Rationale

This mechanism serves as a:
- Simple panic button
- Reliable way to exit any mode
- Guaranteed recovery path from invalid or stuck states

**Design principles:**
- No complex inter-mode transitions
- No shared state between modes
- Every mode change starts from a clean slate

This approach prioritizes robustness, predictability, and ease of use over seamless mode switching.

---

### 3.3 Party Mode — Red Button In-Mode Actions

Within Party Mode, the Red button has a dual role based on hold duration:

| Hold Duration | Action | Effect |
|--------------|--------|--------|
| Short press (< 3 s) | MIDI Resync | `resetForResumeLike()` — resets bar/beat counter, baseline **kept** |
| Long press (≥ 3 s) | Hard Reset | `doManualResync()` → `resetForHardReset()` — clears baseline |

**Notes:**
- Action triggers on button **release** (rising edge), using press-start timestamp to calculate hold duration
- Yellow long-hold (≥5 s) remains the global reboot gesture and is checked independently
- Diagnostic Mode and Game Mode do not use in-mode Red button actions

---

## 4. PWM Fade Strategy

### Problem Statement

Initial linear fade-in from zero duty caused:
- Delayed visual response
- Missed flashes on short presses

This was due to MOSFET non-linearity at low gate voltages (see `hardware-baseline.md` Section 11.1).

### Final Strategy (Validated)

**On press / LED activation:**
- Immediately jump PWM duty to minimum visible value (~70/255)
- After jump, linearly ramp to target brightness

**On release / LED deactivation:**
- Fade out to zero with no minimum clamp

This compensates for MOSFET non-linearity and guarantees instant visual feedback.

### Configuration

The minimum effective duty is defined in firmware configuration:
```cpp
PWM_MIN_EFFECTIVE_DUTY = 70  // ~27% duty
```

---

## 5. DFPlayer Mini Stability (Game Mode)

### Observed Issues

During Game Mode development:
- Occasional lock-ups under rapid interaction
- Missed or overlapping playback commands

### Mitigations Applied (Validated)

| Mitigation | Purpose |
|------------|---------|
| Stop before play | Prevent overlapping audio |
| Inter-command delays | Allow DFPlayer processing time |
| Re-entrancy guards | Prevent concurrent commands |
| Centralized helper | Single point of audio control |

**Result:** DFPlayer behavior is stable during normal interaction.

### Implementation Notes

- Playback function: `dfp.playMp3Folder(trackNumber)`
- Always stop previous playback before starting new audio
- Use `audioFinished` flag to detect playback completion
- Timeout fallbacks remain for safety

---

## 6. Fast Interaction Risk Analysis

### Observations

Rare ESP32 stalls were observed when buttons were pressed extremely rapidly.

### Identified Risks

| Risk | Description |
|------|-------------|
| Re-entrant transitions | State changes interrupting each other |
| Distributed ownership | Multiple code paths controlling PWM/audio |
| No recovery path | System stuck in invalid states |

### Status

These observations motivated architectural recommendations (Section 7) but are not fully resolved in current implementation.

Hardware stress testing (Section 8) validated that the hardware layer is robust; remaining risks are software-architectural.

---

## 7. Shared Hardware Abstraction Layer (hw.h / hw.cpp)

A shared hardware abstraction layer was introduced to eliminate duplicated LED/button code across all three modes and to establish a single, correct debounce implementation.

### LED PWM API

| Function | Description |
|----------|-------------|
| `hw_led_init()` | Initialize LEDC channels 0–3 (one per color) |
| `hw_led_duty(Color, duty)` | Set PWM duty 0–255 (single channel, caller ensures power safety) |
| `hw_led_all_off()` | Zero all four channels |
| `hw_led_all_set(duties[4])` | Write all 4 channels atomically; scales proportionally if sum > `HW_GLOBAL_DUTY_CAP` |
| `hw_led_name(Color)` | Human-readable color name |

### Button Debounce API

| Function | Description |
|----------|-------------|
| `hw_btn_init()` | Configure INPUT_PULLUP on all four button pins |
| `hw_btn_update()` | Called **once per loop tick** (in `loop()` before mode dispatch) |
| `hw_btn_set_fast(bool)` | `true` = fast-input mode (0 ms ghost hold); `false` = standard (15 ms) |
| `hw_btn_edge(Color)` | True for exactly one tick after a confirmed press |
| `hw_btn_pressed(Color)` | True while button is confirmed held |
| `hw_btn_raw(Color)` | Fresh `digitalRead` — for release-wait checks only |
| `hw_btn_any_edge(Color*)` | Returns first edge this tick; writes color to pointer |
| `hw_btn_held_ms(Color)` | Milliseconds since press confirmed (0 if not pressed) |
| `hw_btn_reset_edges()` | Clear all edge flags |

### Ghost-Press Filter

The hw layer requires **3 consecutive matching reads** before a PRESS is confirmed, plus a minimum hold time that varies by context:

| Mode | `hw_btn_set_fast` | Ghost hold | Total confirm time |
|------|-------------------|------------|--------------------|
| Standard (idle, menu, ambient) | `false` | 15 ms | ~25 ms |
| Fast input (SEQ_INPUT, diag Phase B) | `true` | 0 ms | ~5–10 ms |

**Why 15 ms is safe in standard mode:** Hardware RC debouncing (10 kΩ + 100 nF per button) eliminates sub-ms electrical transients and MOSFET switching artifacts. 15 ms is well above any real noise floor while being short enough that taps ≥ 20 ms are reliably detected.

**Why fast mode uses 0 ms:** During active player input, the hardware filter alone (3 consistent reads ≈ 5–10 ms) is sufficient. The extra hold time is not needed and would cause missed presses for quick players.

**Fast mode usage:**
- `hw_btn_set_fast(true)` called when entering `SEQ_INPUT` in game mode
- `hw_btn_set_fast(false)` called on every exit from `SEQ_INPUT` (correct, wrong, timeout)
- `hw_btn_set_fast(true/false)` bracketing Phase B in diagnostic mode

**Phase B button test order: GREEN → RED → BLUE → YELLOW**
Starting with GREEN avoids auto-passing BLUE (the button used to navigate into Phase B). Ending with YELLOW avoids the YELLOW press conflicting with the BLUE confirmation in Phase C_PROMPT. The `phB_enter()` release-wait loop (up to 500 ms) clears any held buttons before the first LED lights, removing the need for a per-button minimum visibility delay.

**SEQ_INPUT non-blocking release:** After a correct mid-sequence press, the wing LED stays on while the button is held and the input timeout is frozen. A non-blocking `awaitingRelease` flag replaces the former `while(hw_btn_raw()) { delay(10) }` loop — `hw_btn_update()` continues to run every tick so presses on other buttons are never missed.

Releases are confirmed after 3 consistent reads with no hold-time requirement (no delay on release).

### Color Enum

```cpp
enum Color : uint8_t { BLUE=0, RED=1, GREEN=2, YELLOW=3, COLOR_COUNT=4 };
```

This enum is the shared type used across all modes. Mode-specific aliases (`Wing`, local `Color`) have been removed.

### Architectural Status

| Component | Status |
|-----------|--------|
| Shared button debounce (hw layer) | ✅ Implemented |
| Shared LED PWM (hw layer) | ✅ Implemented |
| Edge-based button handling | ✅ Implemented (via `hw_btn_edge`) |
| Central state machine | ❌ Not implemented (per-mode FSMs remain) |
| Single audio control point | ❌ Not implemented |
| Software watchdog | ❌ Not implemented |

The successful Party Mode POC confirms that a centralized timing service (MIDI Clock) is viable and should be treated as a first-class system component.

---

## 8. Hardware Stress Testing Results

### Test Configuration

- **Duration:** ~1 hour continuous operation
- **Active subsystems:**
  - LED PWM fades on all four channels
  - Button scanning and interaction logic
  - DFPlayer Mini audio playback

### Results

| Subsystem | Result |
|-----------|--------|
| LED behavior | Smooth, stable fades |
| Button behavior | Zero ghost presses |
| Audio behavior | Stable playback, no glitches |

### Failure Observed

- Rare ESP32 lock-up during extremely rapid interaction
- Manual reset restores operation

### Conclusion

**Hardware layer is validated.** Remaining risks are software-architectural.

---

## 9. System Failure Handling

### Failure Classification

The system distinguishes between:
- **Mode-specific errors** (handled within each mode)
- **System-level failures** (require recovery to `MODE_SELECTION`)

### Recovery Mechanisms

| Mechanism | Trigger | Action |
|-----------|---------|--------|
| Universal reboot | Yellow held ≥5 s | Immediate reboot → `MODE_SELECTION` |
| Watchdog timeout | System unresponsive | Auto-reboot → `MODE_SELECTION` |
| Manual reset | Hardware reset button | Full restart |

### Design Principles

- Failure always results in a **visible** state change
- Recovery always returns to a **known-good** state
- No silent failures or undefined states

---

## 10. Boot Sequence

### Power-Up Flow

```
Power On
    ↓
setup(): Serial.begin, hw_led_init, hw_btn_init
    ↓
Common boot sweep: BLUE → RED → GREEN → YELLOW (100ms each, ~400ms total)
    ↓
Enter MODE_SELECTION (Blue/Red/Green rotation, no timeout)
    ↓
Wait for single button press: Blue / Green / Red
  (Yellow held ≥5 s → reboot)
    ↓
Confirmation animation (selConfirmAnimation — capped via hw_led_all_set)
    ↓
mode_init(): mode-specific splash + mode-specific hw init only
    ↓
Enter selected mode (Game / Party / Diagnostic)
```

### Common Boot Sweep (`setup()`)

**Duration:** ~400 ms

**Visual:** Sequential single-wing flash — BLUE on/off → RED on/off → GREEN on/off → YELLOW on/off (100 ms each).

**Purpose:** Confirms all four LED channels are live before mode selection begins.

### Mode-Specific Entry Splashes (in `mode_init()`)

| Mode | Splash | Duration |
|------|--------|----------|
| **Game** | Rainbow wave ×3 + sparkle (`bootSequence()`) | ~3 s |
| **Party** | 2× all-wing pulse (capped via `hw_led_all_set`) | ~500 ms |
| **Diagnostic** | BLUE blinks 2× | ~700 ms |

---

## 11. DFPlayer Power Management

DFPlayer Mini draws ~45 mA in its active/idle state (chip powered, no playback). The chip supports a standby command (`sleep()`) that reduces consumption to ~5 mA, but this was investigated and removed (Task 8 / commit `f7d7d50`).

### Policy

DFPlayer is **left always-on** across all mode switches. No sleep/wake cycles are used.

**Why sleep was removed:** The DFPlayer Mini's UART wake circuit is unreliable after `ESP.restart()`. The TX pin glitches during UART reassignment regardless of the pull-up on GPIO17, causing the chip to miss the wake command. A hardware MOSFET on VCC would be required for reliable power-cycle-based sleep — not currently implemented.

**Mitigation:** A 10kΩ pull-up resistor on GPIO17 (ESP32 TX → DFPlayer RX) keeps the line HIGH during UART reassignment and restarts, preventing spurious commands.

---

## 12. Configuration Constants

### System-Level Constants

| Constant | Value | Description |
|----------|-------|-------------|
| `PWM_MIN_EFFECTIVE_DUTY` | 70 | Minimum PWM for visible output |
| `HW_GLOBAL_DUTY_CAP` | 320 | Max sum of all 4 channel duties; enforced by `hw_led_all_set()` |
| `HW_PWM_FREQ` (hw.h) | 12500 Hz | PWM carrier frequency |
| `HW_PWM_BITS` (hw.h) | 8-bit | 0-255 duty range |
| `YELLOW_HOLD_RESET_MS` | 5000 | Yellow hold duration for global reboot |
| `PARTY_RED_LONG_PRESS_MS` | 3000 | Red hold threshold: short=resync, long=hard reset |

### Pin Assignments

See `hardware-baseline.md` for authoritative pin mappings.

---

## 12. Diagnostic Mode Lifecycle

### Overview

Diagnostic Mode runs a 5-phase hardware verification sequence (LED / Buttons / MIDI / I2S / DFPlayer) and then enters a **summary state** until the operator explicitly exits.

### Phase Navigation

The operator can advance or exit at any time without waiting for phases to complete.

#### Skip Current Phase

Any button press skips the current phase and advances to the next:

| Phase | Skip available | Notes |
|-------|----------------|-------|
| A (LED cycling) | ✅ Any button | 200 ms window at phase start where presses are ignored |
| A_CONFIRM | ✅ Any button | Detected via edge (first new press after A completes) |
| B (Buttons) | ❌ Not available | All four buttons are under test; no neutral button available for skip |
| C_PROMPT | ✅ BLUE (primary) | **Edge only** — a BLUE button still held from Phase B cannot confirm instantly |
| C (MIDI listen) | ✅ Any button | **Edge only** — a button held from C_PROMPT cannot skip Phase C with 0 bytes (would falsely FAIL) |
| D (I2S) | ❌ Not available | 3 s blocking measurement; too short to warrant skip |
| E (DFPlayer) | ✅ BLUE | **Edge only** — first new BLUE press after track starts; BLUE LED blinks at 400 ms while waiting; DFPlayer stops immediately on BLUE confirm |
| DONE | ✅ Any button | **Edge only** — prevents PWM-switching ghost clicks from triggering spurious restart |

#### Exit to Mode Selection

**At any point during the diagnostic run:**
> **YELLOW held ≥ 5 seconds → `ESP.restart()` → Mode Selection**

This is the universal exit gesture defined in Section 3.2. It is active in all phases including Phase B and Phase D (blocking). It is always announced in the diagnostic startup banner.

#### Design Rationale

- Phase B cannot offer a skip because there is no neutral button — all four are the test subject
- Phase D (I2S) is a 3-second blocking measurement; the complexity of adding a skip outweighs the cost of waiting
- Skip evaluates partial results (e.g. Phase C may have collected some ticks before skip), preserving useful diagnostic information

---

### Phase Results — Three-Tier Logic (C and D)

Phases C (MIDI) and D (I2S) use a three-tier result model that distinguishes hardware connectivity from signal readiness:

#### Phase C — MIDI Clock

| Result | Condition | Meaning |
|--------|-----------|---------|
| PASS | `0xF8` ticks received | Clock running — ready for Party Mode |
| WARN | Bytes received but no `0xF8` | Device connected and talking, clock not started |
| FAIL | Zero bytes received | No MIDI signal — cable disconnected or device off |

**Rationale:** Mixers typically emit Active Sensing bytes (0xFE) every ~300 ms when powered and connected but not playing. "Some bytes, no clock" therefore reliably indicates a wired device that hasn't started playback, distinguishable from a completely dead connection.

#### Phase D — I2S Audio

| Result | Condition | Meaning |
|--------|-----------|---------|
| PASS | `frames ≥ 10000` AND `RMS ≥ 0.050` | I2S clock present, music signal confirmed |
| WARN | `frames ≥ 10000` AND `RMS < 0.050` | Converter connected and clocking, no music playing |
| FAIL | `frames < 10000` | No I2S clock received — converter absent or unpowered |

**Rationale:** When the SPDIF → I2S converter is absent or unpowered, the I2S peripheral receives no clock and `i2s_read` returns 0 bytes (times out). Frame count therefore separates hardware connectivity from content. The RMS threshold of 0.050 is set above the measured idle noise floor (~0.012) and above the Party Mode `BASELINE_MIN_RMS` (0.020) to confirm a genuine music signal.

**Configuration constants** (in `mode_diagnostic.cpp`):
```cpp
D_MIN_FRAMES = 10000   // FAIL below this frame count (no I2S clock)
D_MUSIC_RMS  = 0.050   // PASS above this RMS (music signal present)
```

---

### End-State Behavior (DS_DONE)

After all phases complete and the summary is printed:

1. **Initial visual feedback** (blocking):
   - FAIL: RED wing flashes 6× rapidly
   - WARN: YELLOW wing pulses 4× slowly
   - PASS: All wings light for 2 seconds

2. **Continuous result blink** (non-blocking, indefinite):
   - The result color blinks at ~750 ms on / 750 ms off
   - RED = FAIL, YELLOW = WARN, GREEN = PASS
   - This provides persistent visual feedback for no-monitor use

3. **Exit: any button edge → `ESP.restart()`**
   - A **new** button press (edge, not raw level) reboots the system
   - Raw level detection is explicitly avoided here: the LED blink drives the MOSFET at 12.5 kHz, which can generate ghost LOW readings on button pins; edge detection suppresses these
   - The system returns to `MODE_SELECTION`
   - Yellow held ≥5 s (global reboot gesture) also remains active via `loop()`

### Design Rationale

- Without a monitor, the result must be readable from LEDs alone
- Continuous blinking keeps the result visible even if the operator looks away during the initial flash
- Any-button-to-exit is consistent with the mode selection model (single press = action)
- `ESP.restart()` keeps mode transitions simple — every mode change starts from a clean slate (see Section 3.2)

---

## 13. References

| Document | Content |
|----------|---------|
| `hardware-baseline.md` | Frozen hardware configuration |
| `GAME_MODE_REQUIREMENTS.md` | Game Mode specific requirements |
| `PARTY_MODE_REQUIREMENTS.md` | Party Mode specific requirements |
| `src/mode_diagnostic.cpp` | Diagnostic Mode implementation (5-phase hardware check) |
| `CLAUDE.md` | Developer guide and implementation notes |

---

## 14. Branch Structure & Shared Hardware Layer

**Status:** Shared layer implemented on `game-only` (Dec 2026, `GAME_ONLY_REQUIREMENTS.md §6.10`); game-board hardware test pending.

### 14.1 Branches

| Branch | Firmware | Board | Build document |
|---|---|---|---|
| `game-only` | Game, Diagnostic, Stress Test, Stats | Variant G (DFPlayer + TRS) | `GAME_ONLY_REQUIREMENTS.md` |
| `party-only` | Party, Diagnostic, Stress Test (+ open items) | Variant P (SPDIF→I2S + DIN MIDI) | `PARTY_ONLY_REQUIREMENTS.md` |
| `hw/common` | Shared hardware layer only | Both | this section + `hardware-baseline.md` |

`main` and `feat/party-mode-poc` remain as history of the unified build. The last commit with the complete unified Party Mode is `3d79383` (the party-only port starts from there, not from `feat/party-mode-poc`, which is 25 commits older).

### 14.2 Shared Files

These files must be **byte-identical** on `game-only` and `party-only`:

| File | Content |
|---|---|
| `include/board.h` | All GPIO assignments (LED, buttons, I2S, MIDI, DFPlayer, service LED — every pin, fitted or not); hardware limits (`PWM_MIN_EFFECTIVE_DUTY`, `HW_GLOBAL_DUTY_CAP`); debounce (`HW_BTN_GHOST_MS_*`); system-health constants (`STUCK_BUTTON_MS`, `YELLOW_EXIT_HOLD_MS`, `PASSIVE_*`, `GHOST_STORM_*`) |
| `include/hw.h` + `src/hw.cpp` | HAL: `Color` enum, LED PWM, global duty cap, button debounce (§7) |
| `include/sys.h` + `src/sys.cpp` | System services (§14.3) |
| `hardware-baseline.md` | Hardware truth for both board variants |
| `SYSTEM_REQUIREMENTS.md` §14 | This section (the rest of the file is per build) |

Build-specific: `include/shimon.h` (`#include "board.h"` + `SHIMON_VERSION` + that build's tuning), `src/main.cpp` (mode list + dispatch), all `mode_*` files, the build document, `CLAUDE.md`, `platformio.ini`.

**Rules:**
- A GPIO is never reassigned between variants. Pins for parts not fitted on a board stay defined in `board.h` and are left unused.
- Shared files contain no mode- or build-specific code (no game/party names, no DFPlayer/I2S calls).
- Build-specific code must not redefine a shared constant.

### 14.3 System Services (`sys.cpp`)

Moved out of `main.cpp` so both builds get identical boot/health behavior. Build-specific `main.cpp` keeps only the mode list, mode init/tick/stop dispatch and build-specific health checks (e.g. DFPlayer failure on `game-only`).

| Function | Behavior (unchanged from game-only build) |
|---|---|
| `sys_uptime_str()` | `"XhYYmZZs"` uptime string |
| `sys_boot()` | Reset-reason log; clears passive retry counter on cold start / brownout |
| `sys_boot_yellow_held()` | Yellow held at boot → wait for release → `true` (enter Mode Selection) |
| `sys_boot_stuck_button()` | Any button held > `STUCK_BUTTON_MS` → Passive Mode, returns `true` |
| `sys_mode_select(names[4], hints[4], available[4] = nullptr)` | Mode Selection menu (1 s rotation, confirm animation, Yellow 3 s → restart); mode names + menu hints supplied by the build; a button marked not available logs `[MODE] <name>: not available yet` and the menu stays open; returns the pressed `Color` |
| `sys_enter_passive(reason)` / `sys_is_passive()` / `sys_passive_tick()` | Passive Mode: RED breathing, auto-restart every 5 min (max 3), Yellow 3 s exit |
| `sys_yellow_exit()` | `true` when Yellow held ≥ `YELLOW_EXIT_HOLD_MS` (caller stops its mode, then `ESP.restart()`) |
| `sys_uptime_tick(modeName)` | `[SYS] Uptime` log every 5 min |
| `sys_ghost_monitor_reset()` / `sys_ghost_monitor_tick()` | Ghost-storm counter; tick returns `true` on storm (not called — trigger disabled) |

Serial log lines stay the same, except that "restarting to game mode" becomes "restarting to default mode".

### 14.4 Sync Workflow

`hw/common` starts at the commit where both product branches share the refactored layout. Shared-file changes are made **only** there and merged into both:

```bash
git switch hw/common        # edit shared files only → commit
git switch game-only  && git merge hw/common
git switch party-only && git merge hw/common
```

`hw/common` never contains build-specific changes, so these merges stay conflict-free. Fallback (small fixes made on a product branch by mistake): keep the commit limited to shared files and `git cherry-pick` it to `hw/common`, then merge as above.

After every shared-layer merge, each branch must build (`pio run -e hardware`) and be smoke-tested on its board.
