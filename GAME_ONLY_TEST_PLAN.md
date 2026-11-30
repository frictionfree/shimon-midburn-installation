# Shimon – Game-Only Hardware Test Plans

Hardware test checklists for changes on the `game-only` branch that were build-verified but still need a run on the game board (Variant G). Tick each box; note anything unexpected with the serial excerpt.

---

## P1 — Shared Hardware Layer Refactor (`b2b50b1`, Dec 2026)

**What changed:** pins/constants moved to `include/board.h`; boot checks, mode menu, passive mode and uptime log moved from `main.cpp` to `src/sys.cpp` (`GAME_ONLY_REQUIREMENTS.md §6.10`). **Expected behavior: identical to the October build.** The only text difference is "restarting to **default** mode" (was "game mode") in two log lines.

**If anything fails:** the fix belongs in the shared files → make it on `hw/common`, then merge into `game-only` and `party-only` (`SYSTEM_REQUIREMENTS.md §14.4`).

### Setup

```bash
git switch game-only
git pull
pio run -e hardware -t upload      # COM3; use -e hardware-com6 for COM6
pio device monitor -e hardware
```

Power order (USB-C board): system power **on first**, then USB — or press **EN** after plugging in (`hardware-baseline.md §2.1`).

### T1 — Cold boot to Game Mode

Power-cycle the whole box (system power off → on).

- [ ] Serial shows, in order:
  ```
  === Shimon v1.0 ===
  [BOOT] Cold start — passive retry counter cleared.
  [BOOT] Reset reason=1  passiveRetries=0
  [BOOT] Auto-start: Game Mode.
  [AUDIO] DFPlayer initialized.
  ...
  [STATS] Games played: N | Hi-scores: ...
  [BOOT] Ready.
  ```
- [ ] Rainbow-wave boot splash plays (~3 s)
- [ ] First invite plays right after the splash; ambient idle effects run

### T2 — Full game round

- [ ] Press a button → instructions → difficulty rotation → pick a difficulty → difficulty instructions → ready pulse
- [ ] Start, play a few levels correctly, then fail on purpose
- [ ] `[STATS] Game #N start ...` and `[STATS] Game #N end ...` logged; games-played count went up by 1
- [ ] Wrong sound → personalized game over → general game over → post-game invite → idle

### T3 — Mode Selection and every mode

Hold Yellow until the LEDs go off, keep holding through the restart, then release.

- [ ] `[SYS] Yellow held: restarting to mode selection.` then after reboot `[BOOT] Yellow held: entering mode selection.`
- [ ] Menu printed:
  ```
  === MODE SELECTION ===
    BLUE   -> Game Mode
    RED    -> Diagnostic Mode
    GREEN  -> Stats Mode  (Wi-Fi "Shimon-Stats", http://192.168.4.1)
    YELLOW -> Stress Test Mode  (hold 3s = restart to game mode)
  ```
- [ ] Menu LEDs rotate Blue → Red → Green → Yellow, one per second

For each mode: enter from the menu, check, then exit with Yellow 3 s (keep holding to come back to the menu).

- [ ] **Blue → Game:** `[MODE] Game Mode selected.` + confirm animation, game boot splash, idle
- [ ] **Red → Diagnostic:** Blue blinks 2×; each press lights its wing + says its color; `[DIAG] PRESS/RELEASE` logged
- [ ] **Green → Stats:** Green wing breathes; phone joins `Shimon-Stats` (password `shimon2026`); `http://192.168.4.1` shows games played (matches T2) + high scores
- [ ] **Yellow → Stress:** click simulation B→R→G→Y, one log line per click
- [ ] **Yellow 3 s inside the menu:** `[SYS] Yellow 3s in mode selection: restarting to default mode.` → release → boots straight to Game Mode

### T4 — Passive Mode: stuck button at boot

Hold **Red** (not Yellow) while powering on / pressing EN, and keep holding > 2 s.

- [ ] `[PASSIVE] Entering at 0h00m0Xs: Stuck button: RED`
- [ ] `[PASSIVE] Retry budget: 0/3 (auto-restart in 300 s)`
- [ ] Red wing breathes slowly; release Red — still passive
- [ ] Hold Yellow 3 s → `[PASSIVE] Yellow held: restarting to mode selection.` → menu appears (keep holding through reboot)

### T5 — Passive Mode: DFPlayer init failed (+ auto-restart)

Easiest way: system power **off**, ESP32 on USB only (DFPlayer unpowered), press EN.

- [ ] `[AUDIO] DFPlayer initialization failed! ...` then `[PASSIVE] Entering at ...: DFPlayer init failed`
- [ ] Red breathing; `[PASSIVE] DFPlayer init failed — auto-restart in N s (attempt 1/3)` every 60 s
- [ ] *(optional, 5 min)* `[PASSIVE] Auto-restart attempt 1/3 — restarting to default mode.` → reboots, `passiveRetries=1` in the boot line
- [ ] Turn system power on, press EN → normal boot (T1 lines; EN normally reports as a power-on reset, so `passiveRetries=0` again — note the reset reason you see)

### T6 — Uptime log

Leave the box in Game Mode idle for 5+ minutes.

- [ ] `[SYS] Uptime: 0h05m00s  mode=game` (and every 5 min after)

### Result

| Test | Pass / Fail | Notes |
|------|-------------|-------|
| T1 Cold boot | | |
| T2 Game round | | |
| T3 Mode Selection + modes | | |
| T4 Stuck button | | |
| T5 DFPlayer fail | | |
| T6 Uptime | | |

When all pass: mark P1 hardware test done in `GAME_ONLY_REQUIREMENTS.md §6.10 / §8`, `CLAUDE.md` Pending, and `PARTY_ONLY_REQUIREMENTS.md §8` (on `party-only`).
