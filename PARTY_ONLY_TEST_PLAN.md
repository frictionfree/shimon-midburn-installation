# Shimon – Party-Only Hardware Test Plans

Hardware checklists for the `party-only` branch on the Variant P board (SPDIF→I2S + DIN MIDI). Tick each box; note anything unexpected with the serial excerpt.

---

## B1 — Board Bring-Up: Boot, Diagnostic, Party Mode (Dec 2026)

**Covers:** P2 (party firmware on the shared layer) and Diagnostic Mode (`PARTY_ONLY_REQUIREMENTS.md §4`). Party Mode is the unchanged `3d79383` code — it still restarts after 60 s without MIDI until P3.

### Setup

```bash
git switch party-only
git pull
pio run -e hardware -t upload      # COM3; use -e hardware-com6 for COM6
pio device monitor -e hardware
```

Power order (USB-C board): system power **on first**, then USB — or press **EN** (`hardware-baseline.md §2.1`).

### B1.1 — Boot (no MIDI, no S/PDIF connected)

- [ ] Serial:
  ```
  === Shimon Party v1.0 ===
  [BOOT] Cold start — passive retry counter cleared.
  [BOOT] Reset reason=1  passiveRetries=0
  [BOOT] Auto-start: Party Mode.
  [PARTY] Entered Party Mode.
  [PARTY] MIDI: listening on pin 34 at 31250 bps
  [PARTY] I2S: initialized.
  [PARTY] Visual patterns: 12 loaded.
  [PARTY] Waiting for MIDI clock...
  [BOOT] Ready.
  ```
- [ ] 2× all-wing splash, then GREEN slow blink (500 ms on / off)
- [ ] After 60 s: `[PARTY] No MIDI detected for 60s — returning to mode selection.` → restarts → back into Party Mode (expected until P3)

### B1.2 — Mode Selection

Hold Yellow until the LEDs go off, keep holding through the restart, then release.

- [ ] Menu:
  ```
  === MODE SELECTION ===
    BLUE   -> Party Mode
    RED    -> Diagnostic Mode  (buttons + MIDI/I2S monitor)
    GREEN  -> Green  (reserved)
    YELLOW -> Stress Test Mode  (not available yet)
  ```
- [ ] Green press → `[MODE] Green: not available yet`, menu stays open; same for Yellow (short press)
- [ ] Red → `[MODE] Diagnostic Mode selected.` + confirm animation

### B1.3 — Diagnostic: buttons

- [ ] Blue blinks 2× on entry; `=== DIAGNOSTIC MODE ===`, `MIDI: listening on GPIO34 ...`, `I2S: slave RX, BCLK=33 LRCK=25 DATA=32, 48000 Hz.`, `[DIAG] Ready.`
- [ ] With nothing connected: RED blinks 1 s on / 1 s off; status `[DIAG] MIDI: none | I2S: no frames (...)` (or `silent ...` if the converter outputs clocks without input)
- [ ] Each button: its wing lights while held (button LED too), `[DIAG] PRESS` / `RELEASE`; other indicators go dark while held
- [ ] No `[DIAG] GHOST` lines during a minute of idle (occasional 0–2 ms is OK)

### B1.4 — Diagnostic: MIDI clock — Scarlett 16i16 (Ableton)

Scarlett MIDI OUT → board DIN MIDI IN. Ableton: enable clock out to the Scarlett MIDI port, press Play.

- [ ] `[DIAG] MIDI START` on Play, `[DIAG] MIDI clock detected.`
- [ ] Status `bpm=` matches Ableton (±0.5), `ticks/s` ≈ BPM × 0.4
- [ ] GREEN flashes on every beat; RED blink stops
- [ ] Stop in Ableton → `[DIAG] MIDI STOP`; change tempo → `bpm` follows
- [ ] If the status shows `no clock (N other bytes)`: bytes arrive but no clock — check Ableton's clock-sync setting for that port

### B1.5 — Diagnostic: MIDI clock — DJM-900NXS2 (DORMIDI)

Mixer USB → DORMIDI host box → board DIN MIDI IN (only one MIDI source connected).

- [ ] `bpm` matches the mixer BPM display; GREEN beat flash
- [ ] Note what the mixer sends on its MIDI START/STOP button (`START` / `STOP` / `CONTINUE` lines) — open item OI-4
- [ ] Note any `bpm` jumps during breaks (expected on DJM — the Party Mode tempo guard handles them)

### B1.6 — Diagnostic: I2S audio — both sources

S/PDIF coax → converter. Play music.

- [ ] `frames/s` ≈ 48000 (if `no frames`: converter not clocking — check power, coax, BCLK/LRCK wiring to GPIO33/25)
- [ ] Music playing → `I2S: audio rms=...`, `[DIAG] Audio detected.`; BLUE wing level meter follows the music
- [ ] Music paused → `silent rms≈0.000x`, BLUE off
- [ ] Repeat with the other source (Scarlett S/PDIF out, DJM digital out). Typical music `rms` for each: ______ / ______
- [ ] If `frames/s` ≈ 48000 but `rms` stays ~0 with music: check DATA wiring (GPIO32) and that the source's digital output is enabled / at 48 kHz

### B1.7 — Party Mode with music

Hold Yellow 3 s → menu → Blue (or power-cycle). Clock + S/PDIF from the same source, music playing.

- [ ] Green blink stops on the first clock tick; bar logs appear with non-zero RMS/TR/kVar
- [ ] Patterns follow the beat; STANDARD patterns rotate every 8 bars
- [ ] A break in the music → `STATE STD->CAND` then `STATE CAND->BREAK` lines; the drop → `STATE BREAK->DROP`
- [ ] Red short press → `BTN RED_SHORT ... MIDI_RESYNC`; Red held 3 s → `BTN RED_LONG ... HARD_RESET`
- [ ] Unplug S/PDIF with clock running → `EVENT AUDIO_DEGRADED`, beat patterns continue; plug back → `EVENT AUDIO_RECOVERED`
- [ ] Stop the clock with audio still playing → `FAIL_ACTIVE` heartbeat + blinking red; restart clock → `EVENT AUTO_RESYNC`
- [ ] Repeat a short run with the other source

### B1.8 — Stuck button and uptime

- [ ] Hold Red while powering on (> 2 s) → `[PASSIVE] Entering at ...: Stuck button: RED`, Red breathing; Yellow 3 s → menu
- [ ] After 5 min in any mode: `[SYS] Uptime: 0h05m00s  mode=party` (or `mode=diag`)

### Result

| Test | Pass / Fail | Notes |
|------|-------------|-------|
| B1.1 Boot | | |
| B1.2 Mode Selection | | |
| B1.3 Buttons | | |
| B1.4 MIDI — Scarlett | | |
| B1.5 MIDI — DJM | | |
| B1.6 I2S — both sources | | |
| B1.7 Party Mode | | |
| B1.8 Stuck button / uptime | | |

Record results (and the measured `rms` levels / DJM START-STOP behavior) in `PARTY_ONLY_REQUIREMENTS.md §8 (P5)` and `§7` (OI-4, OI-5), and in `hardware-baseline.md §9/§10` (via `hw/common`) once the board is validated.
