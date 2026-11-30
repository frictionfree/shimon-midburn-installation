# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Development Workflow

**IMPORTANT**: Before suggesting code changes:
1. **Explain the plan** - Describe what you intend to change and why
2. **Wait for approval** - User verifies the approach is correct
3. **Implement changes** - Make the approved code modifications
4. **Update documentation** - Update relevant requirement `.md` files to reflect changes

This ensures alignment before coding and keeps documentation in sync with implementation.

## Project Overview

This is the **party-only** build of Shimon (branch `party-only`, Dec 2026): a PlatformIO ESP32 firmware that drives the four butterfly wings with beat-synchronous light patterns for live DJ sets. Timing comes from **MIDI clock**; musical context (STANDARD / BREAK / DROP) comes from **I2S audio analysis** of the mixer's S/PDIF output.

The sibling build `game-only` (Simon Says game, DFPlayer audio) lives on its own branch. Both share one hardware layer synced through `hw/common` — see `SYSTEM_REQUIREMENTS.md §14`.

**Authoritative documents on this branch:**
- `PARTY_ONLY_REQUIREMENTS.md` — build behavior, modes, plan (P1–P7), open items
- `PARTY_MODE_REQUIREMENTS.md` — detection, state machine, patterns, power budget
- `hardware-baseline.md` — hardware (Variant P board: §1.1, §9, §10)
- `SYSTEM_REQUIREMENTS.md` — shared behaviors; §14 shared hardware layer (rest still describes the unified build — trimmed in P7)

## Architecture

### Hardware Setup (Variant P board)
- **Platform**: ESP32 DevKitC (espressif32), USB-C ESP32-WROOM-32E board (CH340K)
- **USB-C board power**: USB does NOT power the 5 V rail (diode on the 5 V pin). Keep system power on while using USB. See `hardware-baseline.md §2.1`.
- **Framework**: Arduino
- **Pin Configuration** (`include/board.h` is the single source of truth — shared with `game-only`):
  - **LED Strips (MOSFET gates)**: BLUE=23, RED=19, GREEN=18, YELLOW=5
  - **Button Inputs**: BLUE=26, RED=13, GREEN=14, YELLOW=27 (INPUT_PULLUP)
  - **Button LEDs**: hardware-controlled (hardwired to mirror the LED strips)
  - **I2S audio input**: BCLK=33, LRCK=25, DATA=32 (slave, 48 kHz, 24-bit right-justified)
  - **MIDI clock input**: RX=34, 31250 bps (UART1, DIN via 6N138 optocoupler)
  - **Service LED**: Pin 2
  - DFPlayer pins 16/17: not fitted on this board (defined in `board.h`, unused)

### Signal Sources
- **MIDI clock**: Focusrite Scarlett 16i16 DIN MIDI OUT, or Pioneer DJM-900NXS2 USB MIDI → DORMIDI USB host box → DIN. One at a time, no firmware setting.
- **Audio**: Scarlett S/PDIF coax out or DJM digital coax out → SPDIF→I2S converter.

### Hardware Constraints (Critical - From As-Built Baseline)

**IMPORTANT**: These constraints are validated in hardware and **must be respected** in all firmware:

#### PWM Minimum Duty Limitation
- IRF540N MOSFETs driven at 3.3 V gate voltage do not conduct linearly at very low PWM duty
- **Minimum Effective Duty**: ~70/255 (`PWM_MIN_EFFECTIVE_DUTY` in `board.h`)
- On LED activation, **jump immediately to the minimum visible duty**, then ramp. Do NOT ramp from 0. Fade-out to zero needs no clamp.

#### Power Budget Constraint
- **LED PSU**: 12 V / 100 W (~8.3 A max); ~3 A per wing at full brightness
- Sustained full brightness on all four wings is **not allowed**
- Any simultaneous multi-wing write must use `hw_led_all_set()`, which scales all duties if their sum exceeds `HW_GLOBAL_DUTY_CAP = 320` (`board.h`)
- Single-wing writes via `hw_led_duty()` are uncapped (safe by construction)

#### PWM Configuration
- `HW_PWM_FREQ` / `HW_PWM_BITS` in `hw.h`: 12.5 kHz, 8-bit. Higher frequency/resolution combinations are unstable.

#### Button LED Behavior
- Button LEDs mirror the LED strips in hardware — firmware has no direct control

### Mode Architecture

| Button (Mode Selection) | Mode | Status |
|---|---|---|
| Blue | **Party Mode** (default, auto-boot) | Ported from `3d79383` |
| Red | Diagnostic Mode | Buttons + live MIDI/I2S monitor (`PARTY_ONLY_REQUIREMENTS.md §4`) |
| Green | Reserved | Open item OI-2 (party Stats Mode) |
| Yellow | Stress Test Mode | Not available yet (P4) |

- **Boot**: auto-start Party Mode after a stuck-button check. **Yellow held at boot** → Mode Selection.
- **Universal exit**: Yellow held **3 s** (`YELLOW_EXIT_HOLD_MS`) → restart; keep holding for Mode Selection.
- **Passive Mode**: stuck button at boot → RED breathing, auto-restart every 5 min (max 3). Missing MIDI/audio is handled inside Party Mode, not by Passive Mode.
- Boot checks, mode menu, passive mode and uptime logging are the shared `sys.cpp` (`SYSTEM_REQUIREMENTS.md §14.3`).

### Party Mode (summary — details in `PARTY_MODE_REQUIREMENTS.md`)
- **Timing**: MIDI clock (24 ppqn) drives beat/half-beat events; Tempo Integrity Guard (CLOCK_HOLD) freezes tempo during erratic clock in breaks
- **Analysis**: I2S RMS, transient and kick-band features per 75 ms window and per bar, compared to a learned baseline
- **Context state machine**: STANDARD → BREAK_CANDIDATE → BREAK_CONFIRMED → DROP (Return-Impact model)
- **Visuals**: 12 patterns (6 STD / 3 BRK / 3 DRP) in `party_patterns.cpp`, round-robin per state, 8-bar windows, state brightness caps
- **Entry**: GREEN slow blink while waiting for MIDI clock (P3 changes the 60 s restart to an indefinite wait)
- **Signal loss**: MIDI lost → SYS_FAIL (blinking red, auto-recovers); audio lost → degraded mode (STD patterns continue); both stop → MUSIC_STOP
- **Buttons**: Red short = MIDI/bar resync (keeps baseline), Red ≥ 3 s = hard reset (baseline cleared); Blue/Green unused (OI-1)

## Development Commands

```bash
pio run -e hardware                  # build
pio run -e hardware -t upload        # upload (COM3; -e hardware-com6 for COM6)
pio device monitor -e hardware       # serial monitor (115200)
pio run -e pattern_test -t upload    # pattern tester (PATTERN_TEST=N in platformio.ini)
```

PlatformIO: `~/.platformio/penv/Scripts/pio.exe` (or add `C:\Users\galtr\.platformio\penv\Scripts` to PATH).

### Build Environments
- **`[env:hardware]`** — party-only firmware, COM3, no library dependencies
- **`[env:hardware-com6]`** — same on COM6
- **`[env:pattern_test]`** — one pattern at a fixed 120 BPM, no MIDI/I2S; compiles only `hw.cpp`, `party_patterns.cpp`, `main_pattern_test.cpp`

## Visual Pattern Development

Patterns live in a **shared module** (`include/party_patterns.h` / `src/party_patterns.cpp`) used by both Party Mode and the pattern tester, so a pattern validated in the tester works identically in production.

### `pp_*` Public API

| Function | Description |
|----------|-------------|
| `pp_setContext(state, beatUs)` | Called before `pp_onBeat` each beat; sets brightness cap and crossfade timing |
| `pp_onBeat(bar, beat)` | Beat event driver (bar 1–N, beat 1–4) |
| `pp_onHalfBeat()` | Half-beat event |
| `pp_render()` | Call every loop tick — BREAK crossfades and DROP shimmers |
| `pp_setPattern(p)` | Pin a specific pattern (suppresses round-robin; used by tester) |
| `pp_selectForState(s)` | Round-robin pattern selection for a state (used by Party Mode) |
| `pp_reset()` | Clear all visual state and turn off all LEDs |
| `pp_activePattern()` / `pp_patternName(p)` / `pp_ctxName(s)` | Info |

### Pattern IDs (`include/party_patterns.h`)
`0` Groove Rotation, `1` Edge Oscillation Walk, `2` Diagonal Pairs (STD) · `3` Slow Drift Relay, `4` Breathing Anchor, `5` Dual Flow Weave (BRK) · `6` Impact Chase, `7` Alternating Burst Drive, `8` Expanding Impact Wave (DRP) · `9` Corner Chase, `10` Symmetrical Flutter, `11` Pulsing Cross (STD)

### Adding a New Pattern
1. Write the pattern function in `src/party_patterns.cpp` — **STD**: `setWing()` only (framework owns clear/commit and the half-beat dark gap); **BRK/DRP**: set state only, `pp_render()` drives the LEDs
2. Add the `PatternID` to the enum (keep `PAT_COUNT` last)
3. Add the name to `pp_patternName()`
4. Add an **explicit `case`** to `ctxForPattern()` in `src/main_pattern_test.cpp` (no range comparisons)
5. Add it to the family array (`stdPatterns[]` / `brkPatterns[]` / `drpPatterns[]`)
6. Test: set `PATTERN_TEST=N` in `platformio.ini`, `pio run -e pattern_test -t upload`
7. Production picks it up automatically

## Recent Changes & Implementation Notes

### Party-Only Build (December 2026, Branch: `party-only`)

Plan and status: `PARTY_ONLY_REQUIREMENTS.md §8`.

- **P1 — Shared hardware layer** (`b2b50b1`, merged from `game-only`/`hw/common`): `board.h` (pins + limits + system constants), `sys.cpp` (boot, mode menu, passive mode, uptime), `hw.*`. `sys_mode_select()` gained an optional per-button `available[]` (`a4547dd`, via `hw/common`).
- **P2 — Party firmware builds**: game code, stats, game diagnostic/stress, `mp3/`, `poc/` and game docs removed. Party Mode, pattern engine and pattern tester ported from `3d79383` (last unified commit — newer than `feat/party-mode-poc`); only change: removed the unused DFPlayer include and `USE_WOKWI` block. New `main.cpp` (auto-boot Party, menu with Red/Yellow not yet available, Green reserved). `platformio.ini`: no DFPlayer dependency, `pattern_test` env back (COM3). Build: flash 24.1%, RAM 7.4%.
- **Diagnostic Mode** (P4, done before P3 for board bring-up): buttons/ghost log + MIDI clock (BPM, ticks/s, START/STOP) + I2S (rms, peak, frames/s) status every 1 s; GREEN = beat flash, BLUE = level meter, RED blink = no signal. I2S config/decode identical to Party Mode. Bring-up checklist: `PARTY_ONLY_TEST_PLAN.md`.

**Pending:** P3 (indefinite MIDI wait), Stress Test, P5 board bring-up, P6 `mode_party.cpp` split, P7 doc trim. Open items OI-1 … OI-6 in `PARTY_ONLY_REQUIREMENTS.md §7`.

### History
The unified build (Game + Party + Diagnostic) is on `main` / `feat/party-mode-poc` / commit `3d79383`. Party Mode's development history (tempo guard, kMean 2D detection, pattern catalog, auto-recovery) is in `PARTY_MODE_REQUIREMENTS.md` and the git log.

## File Structure

- `include/board.h`: **Shared** (with `game-only`) — pins, hardware limits, debounce, system-health constants
- `include/hw.h` + `src/hw.cpp`: **Shared** HAL — Color enum, LED PWM + global cap, button debounce
- `include/sys.h` + `src/sys.cpp`: **Shared** system services — boot checks, mode menu, passive mode, uptime, ghost monitor
- `include/shimon.h`: Party-build settings (`SHIMON_VERSION`); includes `board.h`
- `src/main.cpp`: Mode list + dispatch (BLUE=Party, RED=Diagnostic)
- `src/mode_diagnostic.cpp` + `src/mode_diagnostic.h`: Diagnostic Mode — buttons, live MIDI clock + I2S monitor
- `src/mode_party.cpp` + `src/mode_party.h`: Party Mode — MIDI clock, I2S analysis, context state machine, failure handling, Red button
- `include/party_patterns.h` + `src/party_patterns.cpp`: Visual pattern engine (12 patterns)
- `src/main_pattern_test.cpp`: Pattern tester (`pattern_test` env only, `#ifdef PATTERN_TEST`)
- `platformio.ini`: `hardware` (COM3), `hardware-com6`, `pattern_test`
- `PARTY_ONLY_TEST_PLAN.md`: Party-board bring-up / hardware test checklists
