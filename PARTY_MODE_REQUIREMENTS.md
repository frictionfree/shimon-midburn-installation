# Shimon – Party Mode Requirements

**Status:** Validated (Audio/Timing/State Machine), In Development (Visual System)
**Scope:** Party Mode specific requirements

This document defines requirements specific to Party Mode operation. System-level requirements (mode selection, boot sequence, failure handling) are defined in `SYSTEM_REQUIREMENTS.md`. Hardware constraints are defined in `hardware-baseline.md`.

> **`party-only` branch (Dec 2026):** build-level behavior (auto-boot to Party Mode, mode menu, Yellow 3 s exit, Passive Mode, diagnostic, stress test, waiting-state change) is defined in `PARTY_ONLY_REQUIREMENTS.md`, which takes precedence over this document and `SYSTEM_REQUIREMENTS.md` where they differ. Party Mode code is ported from commit `3d79383`.

---

## 1. Purpose of Party Mode

Party Mode introduces a second operating mode for Shimon, alongside Game Mode, with the goal of using the installation in live music and party environments.

In Party Mode, Shimon's LED infrastructure presents **predefined, beat-synchronous visual patterns** that respond to the structure and energy of the music being played by a DJ.

### Core Philosophy

The focus is **musical relevance**, not free-form audio reactivity:
- Visual patterns align with meaningful musical moments (breaks, drops, phrase transitions)
- Patterns feel intentional and synchronized rather than arbitrary or overly sensitive
- No per-track profiles or real-time adjustments required

### Design Bias: Robustness Over Tuning

The system is intentionally biased toward detecting only **clear and musically obvious events**, even at the cost of missing marginal cases.

| Priority | Approach |
|----------|----------|
| **False positives** | Unacceptable (especially incorrect DROP detection) |
| **Missed detections** | Acceptable within reason |
| **Uncertainty** | Safe fallback to STANDARD state |

### Safe Fallback

When musical context cannot be determined with sufficient confidence:
- System reverts to `STANDARD` state
- Neutral, beat-synchronous visuals continue
- Visual confidence never exceeds musical confidence

---

## 2. Signal Architecture

### Two Signal Domains

Party Mode relies on two distinct signal sources:

| Domain | Source | Role |
|--------|--------|------|
| **Musical Time** | MIDI Clock | Beat/bar/phrase timing (authoritative) |
| **Musical Meaning** | I2S Audio | Context detection (BREAK/DROP) |

### Role Separation (Architectural Invariant)

This separation is **frozen** and must be maintained:

**MIDI Clock Responsibilities:**
- Beat counting (24 PPQN)
- Bar counting (4 beats per bar)
- Phrase counting
- Deterministic timing reference for visuals and state transitions

**I2S Audio Responsibilities:**
- Detect BREAK and DROP conditions
- Provide evidence of structural changes
- Validate musical context

**Key Rule:** MIDI defines **when** events are evaluated. I2S provides **what** is happening musically.

### Timing Model

- Bar-level aggregates finalized at bar start
- State transitions (STANDARD, CAND, BREAK) occur at bar boundaries
- DROP may be declared mid-bar via Return-Impact detection
- Visual transitions may align to next beat or occur immediately (DROP)

---

## 3. MIDI Clock Handling

### Validated Semantics

| Parameter | Value |
|-----------|-------|
| Beat | 24 MIDI ticks |
| Bar | 4 beats |
| Detection | Explicit bar-start detection |
| Finalization | Bar-level metrics finalized at bar start |

### Real-World Behavior

Some mixers emit continuous clock without reliable START/STOP messages.

**Policy:**
- Continuous clock presence is treated as timing authority
- START/STOP messages are advisory only
- Clock presence detection and timeout handling required

### Hardware Reference

Pin and baud constants: `MIDI_PIN_RX = 34`, `MIDI_BAUD_RATE = 31250` in `board.h` (shared).
See `hardware-baseline.md` Section 10 for optocoupler circuit details.

---

### 3.1 Tempo Integrity Guard (CLOCK_HOLD)

**Observed Field Behavior:**
Certain mixers (e.g., DJM-900NXS2) may emit a temporarily erratic MIDI clock tempo when their BPM engine loses grid reference during a BREAK section (missing kick / FX channel reassignment / Pro Link source transition). Jumps of 30+ BPM have been observed while the musical tempo remained constant. The error self-corrects once the kick returns at the DROP.

**Policy by State:**

| State | Behavior on Sharp BPM Jump |
|-------|---------------------------|
| **STANDARD / CAND** | Evaluated normally; adopted if stable |
| **BREAK_CONFIRMED** | Jumps > `CLOCK_HOLD_JUMP_BPM` are rejected; system enters **CLOCK_HOLD** |
| **CLOCK_HOLD active** | `lastBeatIntervalUs` frozen; all timing uses held reference |
| **STD recovery** | After `CLOCK_HOLD_RESUME_BEATS` stable beats, hold releases |

**CLOCK_HOLD Mechanics:**
- `bpmHoldIntervalUs` is captured at BREAK_CONFIRMED entry from `lastBeatIntervalUs` (the last stable tempo)
- While in BREAK without an active hold: `bpmHoldIntervalUs` slides with small stable variations (< `CLOCK_HOLD_JUMP_BPM`) so the reference always represents the last stable value immediately before any jump
- While CLOCK_HOLD is active: `lastBeatIntervalUs` is frozen — all timing consumers (`halfBeatUs`, `breakFadeDurUs`, BPM log fields) use the held reference
- Beat and bar counting continues from raw MIDI ticks regardless of hold state; only tempo-derived timing is affected

**Exit Condition:**
After `CLOCK_HOLD_RESUME_BEATS` (8) consecutive beats whose IIR-candidate BPM is within `CLOCK_HOLD_RESUME_BPM` (4 BPM) of the held reference, while in **STANDARD or DROP** state, CLOCK_HOLD releases and timing authority returns to direct MIDI clock following. BREAK and CAND remain fully frozen regardless of clock stability — the hold counter resets on every beat in those states. The stability gate is the real guard; no additional state restriction beyond excluding BREAK/CAND is needed.

**Log Events:**
- `EVENT CLOCK_HOLD_ENTER pos=X.Y holdBpm=Z candBpm=W delta=D` — hold activated, shows delta magnitude
- `EVENT CLOCK_HOLD_RELEASE pos=X.Y resumedBpm=Z` — hold released after stable recovery
- Bar log lines append `CLKHOLD(Z)` (held BPM) while hold is active

---

## 4. Audio Analysis

### Hardware Reference

Pin constants: `I2S_PIN_BCLK = 33`, `I2S_PIN_LRCK = 25`, `I2S_PIN_DATA = 32`, `I2S_SAMPLE_RATE = 48000` in `board.h` (shared).
See `hardware-baseline.md` Section 9 for converter wiring and signal format:
- 48 kHz sample rate
- 24-bit right-justified in 32-bit words
- Critical decode: `int32_t sample = raw >> 8; float x = sample / 8388608.0f;`

### Audio Metrics

| Metric | Description |
|--------|-------------|
| **RMS** | Average signal energy (overall loudness) |
| **TR** | Transient Response - high-pass filtered magnitude (percussive sharpness) |
| **kVar** | Kick Variance Proxy - variance of low-pass envelope (kick impulsiveness) |
| **kMean** | Kick Mean Proxy - mean of low-pass envelope per bar (kick energy presence) |

### Signal Ratios

**Baseline Ratios (vs STANDARD baseline):**
- `rR = barRms / baseRms` → Energy level
- `tR = barTr / baseTr` → Transient density
- `kR = barKVar / baseKVar` → Kick impulsiveness (sensitive to character changes)
- `kMeanR = barKMean / baseKMean` → Kick band energy presence (robust to character changes)

**Diagnostic (log only, not used in decisions):**
- `kCV = barKVar / barKMean` → Kick coefficient of variation (impulsiveness relative to energy)

**Break-Floor Ratios (vs BREAK floor):**
- `bfR = barRms / breakRms`
- `bfT = barTr / breakTr`
- `bfK = barKVar / breakKVar`

**Window Ratios (75ms windows):**
- `w_rR`, `w_tR`, `w_kR` (vs baseline)
- `w_bfR`, `w_bfT`, `w_bfK` (vs break floor)

---

## 5. Musical Context State Machine

### States

| State | Purpose | Visual Behavior |
|-------|---------|-----------------|
| **STANDARD** | Stable full-groove | Groove-oriented, beat-aligned, CAP=0.7 |
| **CAND** | Kick-absent tension | STANDARD dimmed (~55%) |
| **BREAK** | Confirmed breakdown | Low-energy patterns, CAP=0.5 |
| **DROP** | High-impact return | Maximum intensity, CAP=1.0, 8 bars |

### State Lifecycle

```
STANDARD → CAND (kick disappears)
         → BREAK (deep sustained collapse)
         → DROP (groove restored with impact)
         → STANDARD
```

### Baseline Behavior

**Purpose:** Baseline represents stable STANDARD groove reference.

**Readiness Gate:**
- Must accumulate `BASELINE_MIN_QUALIFIED_BARS` (16) qualified bars
- Until ready: forced to STANDARD, all transitions suppressed

**Tracked values:** `baseRms`, `baseTr`, `baseKVar`, `baseKMean` — all updated via EMA (α=0.10) on qualified STANDARD bars.

**Update Policy:**
- Updates only on qualified STANDARD bars
- Frozen during CAND, BREAK, DROP
- **Qualification criteria (after initialized):**
  1. `barRms ≥ BASELINE_MIN_RMS` (absolute floor)
  2. `BASELINE_UPDATE_KR_MIN ≤ kR ≤ BASELINE_UPDATE_KR_MAX` (mandatory)
  3. AND at least one of:
     - `BASELINE_UPDATE_RR_MIN ≤ rR ≤ BASELINE_UPDATE_RR_MAX`
     - `BASELINE_UPDATE_TR_MIN ≤ tR ≤ BASELINE_UPDATE_TR_MAX`
- **Representative bands (0.90 to 1.10):** Prevents baseline drift from outlier bars

**Persistence:**
- Persists across MIDI stop/start, automatic resync
- Resets only on system reset or manual resync

---

### 5.1 STANDARD

**Entry from CAND (Recovery):**
- 1 finalized bar meeting:
  - `kR ≥ 0.82`
  - AND (`rR ≥ 0.75` OR `tR ≥ 0.75`)

**Entry from BREAK (Recovery):**
- 1 finalized bar meeting:
  - `kR ≥ 0.80`
  - AND (`rR ≥ 0.75` OR `tR ≥ 0.75`)
- Suppressed while `returnActive = true`

---

### 5.2 BREAK_CANDIDATE (CAND)

**Entry from STANDARD (2D gate):**
- `kR < KICK_GONE_KR_MAX` (0.60) — kick impulsiveness low
- AND `kMeanR < CAND_KMEANR_MAX` (1.05) — kick band energy not at baseline level
- Plus 4 consecutive low-kick windows (~300ms)

Rationale: prevents CAND when filtered/processed kicks are still clearly present (kMeanR elevated).
Bass-heavy breaks still enter CAND since bass-only kMeanR (~0.65–0.75) is below the 1.05 cap.

**CAND → BREAK (Deep Confirmation):**
- After `CAND_MIN_BARS` (0) — deep eval begins on the CAND entry bar itself
- Two consecutive bars with:
  - `kR < 0.40`
  - AND (`rR < 0.80` OR `tR < 0.55`)
  - AND `kMeanR < 0.70` — kick band energy must genuinely collapse (not just character change)

**CAND → STANDARD (Recovery — AND logic for kick presence):**
- 1 bar with:
  - `kR ≥ 0.82 AND kMeanR ≥ 0.90` — both kick signals must confirm recovery
  - AND `rR ≥ 0.75 AND tR ≥ 0.75`
- Minimum 1 bar in CAND before recovery is evaluated (prevents same-bar entry+recovery)

Symmetry: AND for both entry (absence) and recovery (presence). Prevents oscillation on
sub-bass-heavy tracks where kMeanR stays near baseline while kR remains low.

---

### 5.3 BREAK_CONFIRMED (BREAK)

**Entry:** Only from CAND after deep confirmation.

**Break Floor:**
- Initialized on BREAK entry
- Updates only while in BREAK
- Frozen during DROP and while `returnActive = true`

**BREAK → STANDARD (Recovery):**
- 1 bar with:
  - `kR ≥ 0.80`
  - AND (`rR ≥ 0.75` OR `tR ≥ 0.75`)
- Suppressed while `returnActive = true`

---

### 5.4 DROP (Return-Impact Model)

**Entry:** Only from BREAK via Return-Impact detection.

**Phase A — Return Start:**
- `w_bfK ≥ 1.60` for 3 consecutive windows (~225ms)
- Sets `returnActive = true`, freezes break floor

**Phase B — Impact Qualification:**
- Within evaluation window (12 windows, ~900ms):
  - `peak_bfK ≥ 2.50` (mandatory)
  - AND (`peak_bfR ≥ 1.55` OR `peak_bfT ≥ 1.60`)

**Short-Burst Protection:**
- If `w_bfK < 1.60` for 4 consecutive windows → cancel return tracking
- If evaluation window expires without qualification → remain in BREAK

**Duration:**
- Fixed at `DROP_BARS` (8 bars)
- Then → STANDARD at bar boundary

---

## 6. Threshold Summary (v8)

### Baseline Learning

| Parameter | Value |
|-----------|-------|
| `BASELINE_MIN_QUALIFIED_BARS` | 16 |
| `BASELINE_MIN_RMS` | 0.020 |
| `KICK_PRESENT_KVAR_ABS_MIN` | 0.0010 |
| `KICK_PRESENT_KR_MIN` | 0.90 |

### Baseline Update Bands (prevents drift)

| Parameter | Value |
|-----------|-------|
| `BASELINE_UPDATE_KR_MIN` | 0.90 |
| `BASELINE_UPDATE_KR_MAX` | 1.10 |
| `BASELINE_UPDATE_RR_MIN` | 0.90 |
| `BASELINE_UPDATE_RR_MAX` | 1.10 |
| `BASELINE_UPDATE_TR_MIN` | 0.90 |
| `BASELINE_UPDATE_TR_MAX` | 1.10 |

### CAND Entry (2D gate)

| Parameter | Value | Role |
|-----------|-------|------|
| `KICK_GONE_KR_MAX` | 0.60 | Kick impulsiveness threshold |
| `CAND_KMEANR_MAX` | 1.05 | Kick band energy cap (blocks if groove clearly on) |
| `KICK_GONE_CONFIRM_WINDOWS` | 4 (~300ms) | Window persistence |
| `CAND_MIN_BARS` | 0 | Minimum bars in CAND before BREAK eval (entry bar counts as first deep bar) |

### BREAK Confirmation

| Parameter | Value | Role |
|-----------|-------|------|
| `DEEP_BREAK_KR_MAX` | 0.40 | Kick impulsiveness floor |
| `DEEP_BREAK_RMS_MAX` | 0.80 | Energy floor |
| `DEEP_BREAK_TR_MAX` | 0.55 | Transient floor |
| `BREAK_KMEANR_MAX` | 0.75 | Kick band energy must genuinely collapse |

### Recovery

| Parameter | Value | Role |
|-----------|-------|------|
| `RECOVERY_RR_MIN` | 0.75 | Energy recovery floor |
| `RECOVERY_TR_MIN` | 0.75 | Transient recovery floor |
| `RECOVERY_KR_MIN` | 0.80 | BREAK→STD kick impulsiveness recovery |
| `CAND_RECOVERY_KR_MIN` | 0.82 | CAND→STD kick impulsiveness recovery (AND) |
| `RECOVERY_KMEANR_MIN` | 0.90 | CAND→STD kick band energy recovery (AND) |

### Tempo Integrity Guard

| Parameter | Value | Role |
|-----------|-------|------|
| `CLOCK_HOLD_JUMP_BPM` | 8.0 | BPM jump threshold to enter CLOCK_HOLD (in BREAK) |
| `CLOCK_HOLD_RESUME_BPM` | 4.0 | BPM stability tolerance toward release |
| `CLOCK_HOLD_RESUME_BEATS` | 8 (~2 bars) | Consecutive stable beats required to release |

### Return-Impact DROP

| Parameter | Value |
|-----------|-------|
| `MONITOR_WIN_MS` | 75 |
| `KICK_RETURN_BF_MIN` | 1.60 |
| `KICK_RETURN_CONFIRM_WINDOWS` | 3 (~225ms) |
| `KICK_RETURN_CANCEL_WINDOWS` | 4 (~300ms) |
| `RETURN_EVAL_WINDOWS` | 12 (~900ms) |
| `DROP_BF_KV_MIN` | 2.50 |
| `DROP_BF_RMS_MIN` | 1.55 |
| `DROP_BF_TR_MIN` | 1.60 |
| `DROP_BARS` | 8 |

---

## 7. Party Mode Entry Behavior

### MIDI Present on Entry
Party mode starts immediately: `processMidi()` begins counting ticks, baseline learning starts, and the state machine activates on the first beat. No special handling needed.

### No MIDI on Entry (Waiting State)
If no MIDI clock is detected after mode selection:
- **Visual:** GREEN LED flashes slowly (500ms on / 500ms off) as a waiting indicator
- **Timeout:** If MIDI does not arrive within **60 seconds**, party mode calls `party_stop()` and returns to mode selection via `ESP.restart()` *(unified build; on `party-only` the box waits indefinitely — `PARTY_ONLY_REQUIREMENTS.md §2.4`)*
- **On MIDI arrival:** `processMidi()` sets `seenAnyClock = true` on the first received tick. The next `party_tick()` exits the waiting state and flows into normal processing — no re-init required

**Implementation:** `processMidi()` always runs first in `party_tick()`. If `!seenAnyClock`, all downstream processing is skipped and the waiting visual + timeout are handled instead. Once `seenAnyClock` is set, the gate opens and normal party mode operation begins.

---

## 8. Signal Presence & Failure Handling

| Condition | Classification | Action |
|-----------|----------------|--------|
| Clock lost (> `CLOCK_LOSS_US` = 1.5 s), audio continues | FAILURE (`SYS_FAIL`) | Suspend state machine, blinking-red fail indicator; auto-recovers when clock returns (`AUTO_RESYNC`) |
| Audio lost (> `AUDIO_LOSS_US` = 1.5 s), clock continues | DEGRADED (not a failure) | STD patterns continue on the beat, audio analysis frozen; baseline reset for fast re-learning on recovery (`AUDIO_DEGRADED` / `AUDIO_RECOVERED`) |
| Both cease within ~1s | MUSIC_STOP | Clean stop, back to the waiting state; 60 s to resume (unified build) |

**MUSIC_STOP** is not a failure - it represents coordinated stop of timing and audio. Audio loss alone never triggers `SYS_FAIL` (since `3d79383`; `CLOCK_LOSS_US` raised 600 → 1500 ms because the DJM-900NXS2 briefly drops MIDI during track transitions). Validated against a 90-minute DJM field log.

### FAIL State Behavior

When `SYS_FAIL` is active:
- **Beat callbacks suppressed**: `onMidiBeat()` returns immediately after bar/beat position maintenance and DROP timeout handling — no audio analysis (`finalizeBarNow`), no pattern updates (`pp_onBeat`), no logging.
- **Half-beat callbacks suppressed**: `onMidiHalfBeat()` is a no-op — no `pp_onHalfBeat()` call, no LED output.
- **Watchdog short-circuits**: `processFailureWatchdog()` returns immediately, clearing any stale latches. This prevents the re-latch spam loop that would occur if `clearStopLatches()` ran after a no-op `enterFailure()`.
- **Visual render suppressed**: `visualsRender()` skips `pp_render()` and emits a periodic serial heartbeat instead.
- **Recovery**: Automatic on `AUTO_RESYNC_BOTH_PRESENT`; manual via RED button press.

---

## 8. Visual System

### 8.1 Purpose

The visual layer produces music-synchronized visual behavior suitable for live DJ environments.

**Design goals:**
- React to musical structure, not raw audio
- Align visuals with beat- and phrase-level context
- Clearly communicate BREAK and DROP states
- Operate safely within validated power envelope

**Key principle:** The visual system **consumes** musical state, not audio directly.

**Implementation:** All visual patterns are implemented in the **shared pattern engine** (`include/party_patterns.h` / `src/party_patterns.cpp`). This module is used by both `mode_party.cpp` (production) and the standalone pattern tester (`main_pattern_test.cpp`). See `CLAUDE.md § Visual Pattern Development` for the full API reference and workflow for adding new patterns.

### 8.2 State-to-Visual Mapping

| State | Visual Character | Brightness Cap |
|-------|------------------|----------------|
| **STANDARD** | Groove-oriented, beat-aligned, moderate | 0.7 |
| **CAND** | STANDARD dimmed | 0.7 × DIM_FACTOR |
| **BREAK** | Reduced motion, low-energy | 0.5 |
| **DROP** | High-impact, maximum intensity | 1.0 |

### 8.3 Transition Alignment

- STANDARD ↔ BREAK transitions: Next bar boundary (Beat 1)
- DROP entry: May begin mid-bar (preempts scheduled transitions)
- DROP exit: Bar boundary after 8 bars

---

## 9. Pattern Model

### 9.1 Pattern Definition

A pattern is a predefined, beat-synchronized visual behavior with:
- Active LED strips
- Motion/animation logic
- Internal beat/bar structure
- Expected peak power scenario
- Allowed musical state
- Brightness request (normalized 0..1)

### 9.2 Execution Window

| Parameter | Value |
|-----------|-------|
| `PATTERN_LEN_BARS` | 8 |
| Window start | Bar 1 Beat 1 |
| Window end | Beat 4 of Bar 8 |
| Reset | On state entry |

### 9.3 Internal Phases

Patterns may define internal phases:
- Phase boundaries align to bar boundaries
- Phase durations sum to 8 bars
- Example: Bars 1-4 Phase A, Bars 5-8 Phase B

### 9.4 Temporal Quantization

**Allowed step resolutions:**
- 0.5 beat (DROP only)
- 1 beat
- 2 beats

No free-running time-based animation permitted.

---

## 10. Pattern Switching

### 10.1 Switch Rules

**STANDARD and BREAK:**
- Patterns run for full 8-bar window
- If state remains active, Pattern Switch at Beat 1 of next bar
- Switch mode: **HARD CUT** (no crossfade)

**DROP:**
- One pattern selected on entry (round-robin)
- No switch during DROP window
- May begin mid-bar

### 10.2 State Entry Behavior

| Transition | Timing | Pattern Reset |
|------------|--------|---------------|
| STANDARD ↔ BREAK | Next bar boundary | Yes, to Bar 1.1 |
| → DROP | Immediate | Yes, bar count from entry |

### 10.3 No Pattern Persistence

On every state entry:
- Pattern window restarts from Bar 1
- Internal pattern state resets
- No history preserved across states

### 10.4 Selection Policy (Round-Robin)

Each state maintains independent:
- Pattern catalog
- Index pointer (persists while powered)

On each switch:
1. Select pattern at current index
2. Increment index (wrap at end)

On boot: All indices initialize to first catalog entry.

---

## 11. Power Budgeting

### 11.1 Hardware Constants

| Parameter | Value |
|-----------|-------|
| `PSU_V` | 12V |
| `PSU_W` | 100W |
| `PSU_MAX_A` | ~8.33A |
| `HEADROOM_FACTOR` | 0.8 |
| `I_BUDGET_A` | ~6.66A |
| `STRIP_W_PER_M` | 11.52 W/m |
| `I_PER_M` | ~0.96 A/m |
| `I_WING_FULL` (2m) | ~1.92A |

### 11.2 Budgeting Model

At any visual update:
```
I_EST_A = Σ ( I_WING_FULL × duty )
```

**Rule:** `I_EST_A ≤ I_BUDGET_A`

### 11.3 Pattern Power Declaration

Each pattern declares peak overlap scenario.

```
patternPowerScale = min(1.0, I_BUDGET_A / I_PATTERN_PEAK_A)
effectiveDuty = requestedDuty × patternPowerScale × CAP_STATE
```

### 11.4 Runtime Clamp (Safety Backstop)

If `I_EST_A > I_BUDGET_A`: proportionally scale all duties.

Guarantees: No PSU overload, no brownouts.

**Implementation:** The runtime clamp is enforced by `hw_led_all_set(duties[4])` in the shared HAL (`hw.cpp`). Any write of all four channels in party mode must go through this function. The cap constant is `HW_GLOBAL_DUTY_CAP = 320` (defined in the shared `board.h`); if the sum of all four duties exceeds 320, all are scaled proportionally before writing to LEDC. Single-channel writes via `hw_led_duty()` are uncapped by design — callers that write one wing at a time are safe by construction.

---

## 12. Creative Philosophy

### 12.1 BREAK — Smooth / Sparse / Organic

| Aspect | Behavior |
|--------|----------|
| **Goal** | Represent structural collapse and tension |
| **Motion** | Slow, fluid, less directional |
| **Timing** | 1-beat and 2-beat transitions |
| **Overlap** | Heavy, 2-wing overlaps common |
| **Rules** | No immediate same-wing repeat, emphasize decay |

### 12.2 STANDARD — Beat / Direction / Groove

| Aspect | Behavior |
|--------|----------|
| **Goal** | Stable long-running groove engine |
| **Motion** | Predictable, structured, recognizable in 1-2 bars |
| **Timing** | Strictly 1-beat transitions |
| **Overlap** | Minimal |
| **Rules** | Directional consistency, may reverse mid-window |

### 12.3 DROP — Intense / Sharp / Impactful

| Aspect | Behavior |
|--------|----------|
| **Goal** | Clear, unmistakable structural return |
| **Motion** | High energy, fast, punchy |
| **Timing** | Half-beats allowed, higher density |
| **Overlap** | Allowed, may approach power limits |
| **Rules** | Must feel distinct from STANDARD |

---

## 13. Pattern Catalog (PoC Phase 1)

### 13.1 STANDARD Patterns

All STANDARD patterns: 8-bar window, 1-beat resolution, deterministic, minimal overlap.

**Physical Wing Mapping (validated):**

| Index | Color | Position |
|-------|-------|----------|
| W0 | BLUE | Top Left |
| W1 | RED | Top Right |
| W2 | GREEN | Bottom Right |
| W3 | YELLOW | Bottom Left |

**STD Beat Activation Model:**
- Pattern functions declare only which wings are active via `setWing()` — no LED writes inside pattern functions
- Framework calls `clearRequests()` before and `commitRequests()` after every beat callback
- At the half-beat: `hw_led_all_off()` — hard cut dark gap between every beat
- Result: each beat is a hard-cut flash (on for half-beat, dark for half-beat)
- To change transition style (e.g. add fade-out): only `pp_onHalfBeat()` and `pp_render()` need updating — pattern functions unchanged

#### STD-01 — Groove Rotation

**Identity:** Classic directional motion with mid-window reversal.

| Phase | Bars | Motion |
|-------|------|--------|
| A | 1-4 | Clockwise: BLUE → RED → GREEN → YELLOW |
| B | 5-8 | Counter-clockwise: BLUE → YELLOW → GREEN → RED |

Both phases start from BLUE on beat 1.

#### STD-02 — Edge Oscillation Walk

**Identity:** Oscillating pair that walks through all four wings across bars.

Each bar oscillates between two adjacent wings; the pair shifts by one step each bar, cycling every 4 bars:

| Bar (mod 4) | Beat 1 | Beat 2 | Beat 3 | Beat 4 |
|-------------|--------|--------|--------|--------|
| 1           | RED    | BLUE   | RED    | BLUE   |
| 2           | GREEN  | RED    | GREEN  | RED    |
| 3           | YELLOW | GREEN  | YELLOW | GREEN  |
| 4           | BLUE   | YELLOW | BLUE   | YELLOW |

#### STD-03 — Diagonal Pairs

**Identity:** Fixed diagonal pair alternation — BLUE/GREEN axis vs RED/YELLOW axis, beat-parity driven.

- Odd bars: BLUE on beats 1 & 3, GREEN on beats 2 & 4
- Even bars: RED on beats 1 & 3, YELLOW on beats 2 & 4
- Pattern repeats identically across all 8 bars (no phase A/B distinction)

#### STD-04 — Corner Chase

**Identity:** High-speed diagonal axis alternation — switches between the two diagonal pairs on every beat.

- Odd beats (1, 3): BLUE + GREEN (W0 + W2, top-left + bottom-right)
- Even beats (2, 4): RED + YELLOW (W1 + W3, top-right + bottom-left)
- Same across all 8 bars (no phase distinction)
- Combined with half-beat dark gap: creates a fast strobe feel on the diagonal axes

#### STD-05 — Symmetrical Flutter

**Identity:** Simulates biological wing movement using vertical and horizontal symmetry across two phases.

| Phase | Bars | Beats 1 & 3 | Beats 2 & 4 |
|-------|------|-------------|-------------|
| A | 1-4 | BLUE + RED (top) | GREEN + YELLOW (bottom) |
| B | 5-8 | BLUE + YELLOW (left) | RED + GREEN (right) |

Phase switch is bar-aligned — 4 complete bars of vertical flap, then 4 complete bars of horizontal flap.

#### STD-06 — Pulsing Cross

**Identity:** Perimeter sweep combined with diagonal axis flip and a mandatory all-off reset every 2 bars.

| Bar Parity | Beat | Wings |
|------------|------|-------|
| Odd | 1 | BLUE + RED (top edge) |
| Odd | 2 | RED + GREEN (right edge) |
| Odd | 3 | GREEN + YELLOW (bottom edge) |
| Odd | 4 | YELLOW + BLUE (left edge) |
| Even | 1 | BLUE + GREEN (diagonal A) |
| Even | 2 | RED + YELLOW (diagonal B) |
| Even | 3 | ALL ON (impact beat) |
| Even | 4 | ALL OFF (mandatory visual reset) |

The 2-bar unit (odd + even) repeats 4 times in the 8-bar window.

---

### 13.2 BREAK Patterns

All BREAK patterns: 8-bar window, beat-triggered transitions, smooth eased fades, visible overlap.

#### BRK-01 — Slow Drift Relay

**Identity:** Calm, random wing-to-wing relay with soft crossfade overlap.

- Transition triggered on beats 1 and 3 (every 2 beats)
- Old wing fades out, new wing fades in simultaneously (crossfade, both overlap during transition)
- Next wing chosen randomly — guaranteed different from current wing (no immediate repeat)

#### BRK-02 — Breathing Anchor

**Identity:** Single-wing breath pulse per bar, sequential clockwise order, no crossfade between bars.

- Each bar selects the next wing clockwise (BLUE → RED → GREEN → YELLOW → …)
- On beat 1: wing eases up to full brightness by beat 3, then eases back to dark by beat 4 (full-bar breath)
- Each bar is independent — no crossfade between1 bars, one wing active at a time

#### BRK-03 — Dual Flow Weave

**Identity:** Identical crossfade mechanics to BRK-01 but deterministic — sequential clockwise walk instead of random.

- Transition triggered on beats 1 and 3 (every 2 beats)
- Old wing fades out, new wing fades in simultaneously (crossfade, both overlap during transition)
- Next wing is always the next one clockwise (BLUE → RED → GREEN → YELLOW → BLUE → …)

---

### 13.3 DROP Patterns

All DROP patterns: 8-bar window, immediate start, half-beat resolution, fast transitions.

#### DRP-01 — Impact Chase

**Identity:** Half-beat rotational sweep with direction reversal at bar 5.

| Phase | Bars | Motion |
|-------|------|--------|
| A | 1-4 | Clockwise rotation at half-beat speed |
| B | 5-8 | Counter-clockwise rotation at half-beat speed |

Each step holds on one wing then crossfades briefly into the next. Beat 1 resets the step counter; no special brightness emphasis on beat 1.

#### DRP-02 — Alternating Burst Drive

**Identity:** Two-axis alternation every 2 bars with continuous half-beat cross-pulse.

| Bars | Primary Axis |
|------|--------------|
| 1-2  | BLUE + GREEN |
| 3-4  | RED + YELLOW |
| 5-6  | BLUE + GREEN |
| 7-8  | RED + YELLOW |

On every beat: primary axis fires at full brightness. On every half-beat: the opposite axis pulses dimly (40–60%). Both brightness levels pulse slightly within each half-beat interval, creating a continuous double-axis flicker.

#### DRP-03 — Expanding Impact Wave

**Identity:** Spatial expansion and contraction that reverses direction every bar.

**Implementation:** 8-step half-beat cycle per bar. Direction alternates each bar:

| Bar | Half-beat sequence (8 steps) |
|-----|------------------------------|
| Odd (1,3,5,7) | B → BR → BRG → BRGY → BRGY → BRG → BR → B |
| Even (2,4,6,8) | Y → YG → YGR → YGRB → YGRB → YGR → YG → Y |

Each step is a hard cut (LEDs not in the new set are immediately off). Step brightness pulses gently between half-beats via continuous render.

---

## 14. Visual Constants

### Timing

| Parameter | Value |
|-----------|-------|
| `PATTERN_LEN_BARS` | 8 |
| `BEATS_PER_BAR` | 4 |
| `SWITCH_MODE` | HARD_CUT |

### State Brightness Caps

| Parameter | Value |
|-----------|-------|
| `CAP_STANDARD` | 0.7 |
| `CAP_BREAK` | 0.5 |
| `CAP_DROP` | 1.0 |
| `CAND_DIM_FACTOR` | (tunable) |

---

## 15. Implementation Status

### Validated (POC Complete)

- ✅ SPDIF → I2S → ESP32 audio pipeline
- ✅ 24-bit right-justified decoding
- ✅ Musical context state machine (STANDARD, CAND, BREAK, DROP)
- ✅ MIDI clock integration (USB-MIDI and DIN-MIDI)
- ✅ Basic visual pattern per state (1 each)
- ✅ Power-aware PWM brightness control
- ✅ Full pattern catalog (12 patterns — 6 STD / 3 BRK / 3 DRP)
- ✅ Pattern switching logic (round-robin, 8-bar windows)
- ✅ Pattern execution framework (`party_patterns.h/cpp` shared module)
- ✅ Standalone pattern tester (`[env:pattern_test]`, 120 BPM, pattern-selectable via build flag)

### Open Issues

- Detection confidence during long buildups, sparse breaks
- DROP sensitivity tuning
- Automatic recovery validation
- Manual resync control

### Recently Completed

- ✅ Tempo Integrity Guard (CLOCK_HOLD) — req 3.1 / field-validated vs. DJM-900NXS2
- ✅ Pattern catalog implementation — all 9 patterns in `party_patterns.cpp`
- ✅ DRP-03 redesign — half-beat 16-step symmetrical cycle (field-tested)
- ✅ Standalone pattern tester — `[env:pattern_test]` with `ppPatternLocked` flag
- ✅ STD patterns expanded to 6 (added STD-04 Corner Chase, STD-05 Symmetrical Flutter, STD-06 Pulsing Cross)
- ✅ STD beat activation model refactored — pattern fns declare wings only (`setWing()`); framework owns clear/commit and half-beat dark gap
- ✅ DRP-02 refactored — pattern fns set state only; `pp_render()` owns all LED output (consistent with DRP-01/03)

---

## 16. Visual Pattern Development Workflow

### 16.1 Architecture

All 9 visual patterns are implemented in the **shared pattern engine** (`include/party_patterns.h` / `src/party_patterns.cpp`). Both `mode_party.cpp` (production) and the standalone pattern tester (`main_pattern_test.cpp`) use this module — new patterns developed in the tester work automatically in production.

### 16.2 Pattern Tester

The `[env:pattern_test]` PlatformIO environment runs a single pattern at a fixed 120 BPM software clock (no MIDI, no audio, no game logic required).

Edit `PATTERN_TEST=N` in `platformio.ini`, then upload:

```bash
pio run -e pattern_test -t upload
pio device monitor -e pattern_test
```

PatternID integers are defined in `include/party_patterns.h`.

### 16.3 Adding a New Pattern

1. **Write the pattern function** in `src/party_patterns.cpp`:
   - **STD**: call `setWing()` only — framework owns `clearRequests()`/`commitRequests()` and the half-beat dark gap
   - **BRK**: set crossfade state variables only — `pp_render()` drives all LED output
   - **DRP**: set step/timing state only — `pp_render()` drives all LED output

2. **Add the `PatternID`** to the enum in `include/party_patterns.h`. Increment `PAT_COUNT`.

3. **Add the pattern name** to `pp_patternName()` in `party_patterns.cpp`.

4. **Add context mapping** to `ctxForPattern()` in `src/main_pattern_test.cpp` using an explicit `case` (not range comparison — range breaks if IDs are ever added out of order).

5. **Add to the family array** in `party_patterns.cpp` (`stdPatterns[]`, `brkPatterns[]`, or `drpPatterns[]`).

6. **Test with pattern tester**: set `PATTERN_TEST=N` in `platformio.ini`, then:
   ```bash
   pio run -e pattern_test -t upload
   pio device monitor -e pattern_test
   ```

7. **Ship**: pattern is automatically available in production — `mode_party.cpp` uses the same family arrays.

For the full `pp_*` API reference, see `CLAUDE.md § Visual Pattern Development`.

---

## 17. References

| Document | Content |
|----------|---------|
| `hardware-baseline.md` | I2S config (Section 9), MIDI config (Section 10) |
| `SYSTEM_REQUIREMENTS.md` | Mode selection, boot sequence, failure handling |
| `GAME_MODE_REQUIREMENTS.md` | Game Mode specific requirements |
| `CLAUDE.md` | Full `pp_*` API, pattern tester usage, step-by-step pattern addition |
