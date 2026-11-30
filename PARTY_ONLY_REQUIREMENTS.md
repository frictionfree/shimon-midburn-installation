# Shimon – Party-Only Build Requirements

**Branch:** `party-only`
**Sibling build:** `game-only` (Variant G board) — shares the hardware layer, see `SYSTEM_REQUIREMENTS.md §14`
**Status:** In progress (Dec 2026) — P1–P2 done; see §8
**Scope:** Party-only build for the Variant P board (SPDIF→I2S + DIN MIDI, no DFPlayer). Game Mode removed. Infrastructure (boot, mode menu, passive mode, exit gesture, debounce) taken from the game-only build; Party Mode taken from the unified build.

This document covers requirements specific to the party-only build. For musical detection, the state machine and the pattern catalog see `PARTY_MODE_REQUIREMENTS.md`. For electrical constraints and the Variant P board see `hardware-baseline.md` (§1.1, §9, §10).

---

## 1. Branch Scope

### Sources

| Part | Taken from | Notes |
|------|------------|-------|
| Party Mode (`mode_party.*`, `party_patterns.*`, `main_pattern_test.cpp`) | Commit `3d79383` — last unified commit before Party Mode was removed | **Not** `feat/party-mode-poc`, which is 25 commits older (no STD-04..06, no BPM spike guards, no auto-recovery / degraded audio) |
| Shared hardware layer (`board.h`, `hw.*`, `sys.*`, `hardware-baseline.md`) | `game-only` via `hw/common` | Identical on both branches (`SYSTEM_REQUIREMENTS.md §14`) |
| Boot / mode menu / passive mode / 3 s exit / debounce | `game-only` (through `sys.cpp`) | Same behavior as the game-only build |
| Diagnostic, Stress Test | New for this build | Patterned on the game-only modes, no audio output (§4, §5) |

### What Changed vs the Unified Build (`3d79383`)

| Area | Unified build | Party-only build |
|------|---------------|------------------|
| Modes | Game + Party + Diagnostic | **Party + Diagnostic + Stress Test** (Green slot reserved — §7 OI-2) |
| Game Mode / DFPlayer | Present | **Removed** (no DFPlayer on the board, no `DFRobotDFPlayerMini` dependency) |
| Boot | Mode selection required | **Auto-boot to Party Mode; Yellow held at boot → Mode Selection** |
| Failure handling | Party-internal only (FAIL overlay) | Party-internal + **Passive Mode** for stuck button at boot |
| Yellow exit hold | 5 s | **3 s** |
| Button debounce | Fast ghost hold 0 ms | **15 / 20 ms** (shared `hw.cpp`) |
| No-MIDI timeout | 60 s → restart to Mode Selection | **Stay in waiting state** (§2.4) |
| Diagnostic | 5 phases incl. DFPlayer (Phase E) | **Interactive button/LED tester + live MIDI/I2S monitor** (§4) |
| Stress test | LED rotation + passive log | **Click simulation + signal-dropout logging** (§5) |

---

## 2. System Behavior

### 2.1 Mode Architecture

- **Party Mode** (default) — beat-synced patterns driven by MIDI clock + I2S analysis
- **Diagnostic Mode** — buttons, LEDs, MIDI clock and I2S level check
- **Stress Test Mode** — long-run hardware and signal-path endurance test

### 2.2 Boot Behavior

Same as the game-only build (`sys.cpp`), with Party Mode as the default:

| Reset type | Behavior |
|------------|----------|
| Cold start / brownout / any restart | Stuck-button check → auto-boot to Party Mode |
| Yellow held at boot | Mode Selection |

Serial: `=== Shimon Party v<SHIMON_VERSION> ===`, `[BOOT] Reset reason=N ...`, `[BOOT] Auto-start: Party Mode.`, `[PARTY] Entered Party Mode.` … `[BOOT] Ready.`

### 2.3 Mode Selection

| Button | Mode |
|--------|------|
| Blue | Party Mode |
| Red | Diagnostic Mode (§4) |
| Green | *Reserved* — no action until OI-2 is decided (logs `[MODE] Green: not available yet`, menu stays open) |
| Yellow | Stress Test Mode |

Menu rotation, confirm animation and Yellow 3 s behavior are the shared `sys_mode_select()` (`SYSTEM_REQUIREMENTS.md §14.3`). A mode not implemented yet is passed as not available: pressing it logs `[MODE] <name>: not available yet` and the menu stays open.

### 2.4 Party Mode Entry and Signal Loss

Behavior from `3d79383` is kept (`PARTY_MODE_REQUIREMENTS.md §7–8`), with one change caused by auto-boot:

| Situation | Behavior |
|-----------|----------|
| MIDI present on entry | Starts immediately |
| No MIDI on entry | GREEN slow blink (500/500 ms) — **waits indefinitely** (was: restart after 60 s; with auto-boot the restart would land back in Party Mode anyway) |
| MIDI lost mid-set | SYS_FAIL (blinking red), auto-recovers when MIDI returns |
| Audio lost, MIDI present | Degraded mode: STD patterns continue on the beat, analysis frozen, baseline re-learned when audio returns |
| Both stop together | MUSIC_STOP → back to the waiting state (GREEN blink), **waits indefinitely** (was: 60 s grace then restart) |

A `[PARTY] Waiting for MIDI clock (Ns)` log line prints every 60 s while waiting.

### 2.5 Buttons in Party Mode

Unchanged from the unified build:
- **Red short press** (≥ 20 ms): MIDI/bar resync, keeps the baseline; clears a FAIL state
- **Red long press** (≥ 3 s): hard reset, baseline cleared
- **Yellow held 3 s**: universal exit (stop Party Mode → restart; keep holding for Mode Selection)
- Blue, Green: no action (see OI-1)

Red long press and Yellow exit are both 3 s but on different buttons — no conflict.

---

## 3. Passive Mode

Shared `sys.cpp` implementation (RED breathing, auto-restart every 5 min, max 3, Yellow 3 s exit).

| Condition | Trigger |
|-----------|---------|
| Button stuck at boot | Any button held > `STUCK_BUTTON_MS` (2 s) during boot |
| Ghost storm | Available in `sys.cpp`; disabled, as on game-only |

Missing MIDI or audio is **not** a Passive Mode trigger — Party Mode handles it itself (§2.4), so the box recovers as soon as the DJ starts playing.

---

## 4. Diagnostic Mode (Implemented — Dec 2026)

**Purpose:** Field check of the whole Variant P board without a laptop where possible; serial gives the detail.

**Enter:** Hold Yellow at power-on → Mode Selection → press **Red**.

**Entry:** Blue LED blinks 2×; serial `=== DIAGNOSTIC MODE ===` with usage. MIDI UART1 (GPIO34, 31250) and I2S are started with **the same configuration and decode as Party Mode** (slave RX, stereo 32-bit words, `>> 8` 24-bit right-justified decode, L+R averaged), so a pass here means Party Mode sees the same signal. An I2S driver install failure is logged and the button/MIDI test continues. Debounce uses the fast (20 ms) ghost hold.

**Buttons / LEDs (same as game-only diagnostic, without audio):**
- Press → that wing on at duty 200 (all signal indicators off while any button is held), `[DIAG] PRESS: <color>`; release → `[DIAG] RELEASE: <color>`
- Ghost monitoring: `[DIAG] GHOST: <color> dur=<N>ms`
- Yellow 3 s exits (shared)

**Signal indicators (when no button is held):**

| Wing | Meaning |
|------|---------|
| GREEN | 80 ms flash on every MIDI beat (every 24 clock ticks) while clock is present |
| BLUE | Level meter: 50 ms RMS; off below 0.004, otherwise `PWM_MIN_EFFECTIVE_DUTY` (70) → 255 at RMS 0.25 (MOSFET rule) |
| RED | 1 s on / 1 s off when neither clock nor audio was seen in the last 1.5 s |

Combined duty stays under `HW_GLOBAL_DUTY_CAP` (writes go through `hw_led_all_set()`).

**Serial status (every 1 s):**
```
[DIAG] MIDI: bpm=124.0 ticks/s=49.6 start=1 stop=0 cont=0 | I2S: audio rms=0.1420 peak=0.710 frames/s=48000
[DIAG] MIDI: none | I2S: silent rms=0.0001 peak=0.001 frames/s=48000
[DIAG] MIDI: no clock (3 other bytes) | I2S: no frames (no clock from converter?)
```
- `bpm` from the interval between beats (24 ticks); `ticks/s` ≈ BPM × 0.4
- `start/stop/cont` are counts since entry; `[DIAG] MIDI START` / `STOP` / `CONTINUE` also logged as they arrive (START resets the beat counter)
- `no clock (N other bytes)`: bytes arrive but no `0xF8` — e.g. Active Sensing only, clock output disabled on the source
- `frames/s` should be ~48000 with a working converter; `no frames` means no BCLK/LRCK from the converter
- One-time `[DIAG] MIDI clock detected.` / `[DIAG] Audio detected.` lines on first signal

**Code basis:** game-only `mode_diagnostic.cpp` (buttons/ghosts) + MIDI handling from `3d79383` Phase C+D, with I2S taken from Party Mode's `i2sInit()`/`processAudio()` (the old Phase C+D used master mode and a 32-bit decode, which does not match the baseline). Phases and pass/fail scoring are dropped.

**Bring-up checklist:** `PARTY_ONLY_TEST_PLAN.md`.

---

## 5. Stress Test Mode

**Purpose:** Hours-long run with music playing, to catch hardware faults (ghost clicks, stuck buttons, power/thermal) and signal-path dropouts (MIDI gaps, I2S loss, BPM jumps) on the Variant P board.

**Click simulation:** as on game-only — 1 s on / 2 s gap, B→R→G→Y, one log line per click, `UNEXPECTED GHOST/PRESS` and `STUCK` inline. No audio.

**Signal monitoring (concurrent):**

| Event | Condition | Log |
|-------|-----------|-----|
| Clock gap | No MIDI tick for > 1.5 s (`CLOCK_LOSS_US`) | `[STRESS] MIDI GAP <ms>` |
| Clock back | Ticks resume | `[STRESS] MIDI BACK after <ms>` |
| BPM jump | Beat-to-beat change > `CLOCK_HOLD_JUMP_BPM` (8 BPM) | `[STRESS] BPM JUMP a→b` |
| Audio loss | RMS < `AUDIO_PRESENT_MIN_RMS` (0.004) for > 1.5 s (`AUDIO_LOSS_US`) | `[STRESS] I2S SILENT` / `I2S BACK` |

**Status:** `[STRESS ===]` every 10 min — clicks, ghosts, MIDI gaps, BPM jumps, audio losses, current BPM, uptime.

---

## 6. Build Configuration

### Source Layout

```
include/board.h, hw.h, sys.h     shared (hw/common)
include/shimon.h                 SHIMON_VERSION + party tuning, #include "board.h"
include/party_patterns.h         from 3d79383
src/hw.cpp, sys.cpp              shared (hw/common)
src/main.cpp                     party-only: mode list, dispatch
src/mode_party.cpp/.h            from 3d79383 (split later — §8 P6)
src/party_patterns.cpp           from 3d79383
src/main_pattern_test.cpp        from 3d79383 (pattern_test env only)
src/mode_diagnostic.cpp/.h       new (§4)
src/mode_stress.cpp/.h           new (§5)
```

**Removed:** `mode_game.*`, `stats.*`, `mode_stats.*`, `mp3/`, `poc/`, `GAME_MODE_REQUIREMENTS.md`, `GAME_ONLY_REQUIREMENTS.md`, `game_over_messages.md`, `add_difficulty_levels.md`, `multiple_audio_feedbacks.md`, `PARTY_MODE_POC_DESIGN.md`.

### PlatformIO Environments

| Env | Purpose |
|-----|---------|
| `hardware` | Party-only firmware, COM3, no library dependencies |
| `hardware-com6` | Same on COM6 |
| `pattern_test` | Single pattern at 120 BPM, no MIDI/I2S: `build_src_filter = +<hw.cpp> +<party_patterns.cpp> +<main_pattern_test.cpp>` (pattern selected with `-D PATTERN_TEST=N`) |

---

## 7. Open Items

| ID | Item | Notes |
|----|------|-------|
| OI-1 | **More Party Mode button functions** | Ideas: manual DROP trigger, force pattern change, manual BREAK. Red behavior stays as is. Blue/Green free; Yellow taps possible but Yellow is the exit button. |
| OI-2 | **Stats Mode for the party build** (Green slot) | Tendency: enable it, using the game-only Wi-Fi pattern (`Shimon-Stats` AP, `http://192.168.4.1`, Wi-Fi only in that mode). To define: which stats — e.g. sessions/uptime, hours with clock present, drops/breaks detected, BPM range, signal-loss counts, last-session summary — persisted in NVS like the game counter. Alternative for this slot: in-firmware pattern browser. |
| OI-3 | Pattern tester form | Keep the `pattern_test` env (reflash per pattern), or replace with an in-firmware browser (see OI-2 alternative). |
| OI-4 | DJM-900NXS2 clock start/stop | Validate START/STOP/CONTINUE behavior through the DORMIDI host box vs Ableton via the Scarlett. |
| OI-5 | Tempo Integrity Guard on Scarlett/Ableton clock | Guard was field-validated only against the DJM. |
| OI-6 | Detection tuning (carried over) | `PARTY_MODE_REQUIREMENTS.md §15` open issues: long buildups, sparse breaks, DROP sensitivity. |

---

## 8. Implementation Plan

| Step | Where | Work | Status |
|------|-------|------|--------|
| P1 | `game-only` | Shared layer refactor (`GAME_ONLY_REQUIREMENTS.md §6.10`), hardware-tested on the game board; create `hw/common`; merge `game-only` into `party-only` | Done (`b2b50b1`, Dec 2026) — game-board hardware test pending |
| P2 | `party-only` | Remove game code/docs/`mp3/`; port party files from `3d79383` unchanged; `platformio.ini` envs (§6); `main.cpp` (auto-boot to Party, mode menu §2.3 with Red/Yellow not available yet, Yellow exit, Passive Mode); `CLAUDE.md` + `README.md` rewritten for the party build; builds | Done (Dec 2026) — flash 24.1%, RAM 7.4%; `pattern_test` builds |
| P3 | `party-only` | Party Mode waiting-state change (§2.4): wait indefinitely for MIDI (no 60 s restart), `[PARTY] Waiting for MIDI clock` log every 60 s; same after MUSIC_STOP | Pending (after Diagnostic) |
| P4 | `party-only` | Diagnostic (§4) — **done before P3** for board bring-up; Stress Test (§5) | Diagnostic done (Dec 2026, flash 24.4%, RAM 8.1%); Stress Test pending |
| P5 | Variant P board | Bring-up: buttons/LEDs, MIDI from Scarlett and DJM, I2S from both, full party session, stress run | Pending |
| P6 | `party-only` | Split `mode_party.cpp` → `party_midi.cpp` / `party_audio.cpp` / `party_context.cpp`; move tunables into `shimon.h`. No behavior change | Pending |
| P7 | `party-only` | Docs: trim `SYSTEM_REQUIREMENTS.md` to party-relevant content (`CLAUDE.md` rewrite moved into P2) | Pending |

---

## 9. References

| Document | Content |
|----------|---------|
| `PARTY_MODE_REQUIREMENTS.md` | Detection, state machine, patterns, power budgeting |
| `SYSTEM_REQUIREMENTS.md` | Shared behaviors; §14 branch structure and shared hardware layer |
| `hardware-baseline.md` | Variant P board (§1.1), SPDIF→I2S (§9), MIDI input and sources (§10) |
| `CLAUDE.md` | Developer guide for the party build |
