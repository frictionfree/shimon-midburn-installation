# Shimon – As‑Built Hardware & Wiring Baseline (Frozen)

**Status:** VERIFIED, PHYSICALLY IMPLEMENTED, AND TESTED
**Purpose:** This document captures the exact as‑built hardware, wiring, passive components, and electrical topology of the Shimon installation.

This baseline is considered **frozen**. Future work must be additive and must not modify this document unless physical wiring or components change.

**Shared document:** this file is identical on the `game-only` and `party-only` branches (it is one of the shared hardware files — see `SYSTEM_REQUIREMENTS.md §14`). Sections are marked **[Common]**, **[Variant G]** or **[Variant P]**; see §1.1.

---

## 1. System Overview

Shimon is an ESP32‑based interactive light‑and‑sound installation consisting of four physical wings (Blue, Red, Green, Yellow). Each wing includes:
- A 12 V LED strip (low‑side PWM switched)
- A 60 mm illuminated arcade button

Audio feedback for interactive/game mode is provided by a DFPlayer Mini MP3 module and an external stereo amplifier. The system is designed for silent operation, electrical robustness, and unattended runtime.

### 1.1 Board Variants (Dec 2026)

Since the build was split into single-purpose firmware, two controller-board variants exist. Both keep the **same ESP32 pin map** (no GPIO is ever reassigned between variants), the same LED strips, MOSFET module, arcade buttons and button-LED wiring.

| | **Variant G — Game board** | **Variant P — Party board** |
|---|---|---|
| Firmware branch | `game-only` | `party-only` |
| Audio out | DFPlayer Mini + TRS → amplifier (§6) | — (not fitted) |
| Audio in | — (not fitted) | SPDIF (coax) → I2S converter (§9) |
| Timing in | — (not fitted) | DIN MIDI IN via 6N138 optocoupler (§10) |
| Status | As built, field-validated Oct 2026 | **In build** — I2S/MIDI path re-validated on this board during bring-up |

| Section | Applies to |
|---|---|
| §1–§5, §7, §8, §11.1–§11.3, §12 | **[Common]** |
| §6 DFPlayer, §11.4 amplifier noise | **[Variant G]** |
| §9 SPDIF → I2S, §10 MIDI clock input | **[Variant P]** |

Pins of parts not fitted on a variant stay reserved and are left unconnected (DFPlayer GPIO16/17 on Variant P; I2S GPIO33/25/32 and MIDI GPIO34 on Variant G).

---

## 2. Core Controller

- **Controller:** ESP32‑DevKitC‑32E (ESP32‑WROOM‑32E)
- Powered from 5 V (buck converter via the 5 V header pin; USB for development)
- 3.3 V rail used for logic and button sensing

### 2.1 USB‑C Board Revision — Power Path (Field Finding, Oct 2026)

The controller was replaced with a USB‑C variant (Guchia ESP32‑WROOM‑32E, CH340K USB‑serial). Its power input differs from the previous USB‑B (micro‑USB) board:

- **Schematic:** USB VBUS → diode **D1** → internal 5 V net; **5 V header pin → diode D2** → internal 5 V net (diode‑OR). An unpopulated 0402 pad marked **"IN‑OUT"** sits across D2.
- **Consequence 1 — USB does not power the 5 V rail.** On USB alone the 5 V header pin measures < 1 V (3.3 V rail is fine). The DFPlayer, fed from the system 5 V rail, is unpowered → firmware reports `DFPlayer init failed` → Passive Mode (red breathing). The old board passed USB 5 V out to the header pin.
- **Consequence 2 — USB + system 5 V together is safe.** Neither source can back‑feed the other, so the old rule "disconnect system 5 V while USB is plugged in" is **no longer needed** with this board.
- **Variant P:** there is no DFPlayer, but the same rule holds for anything fed from system 5 V (MOSFET module logic, SPDIF→I2S converter if 5 V‑powered) — USB alone does not power it.
- **Power‑up order (Variant G):** the ESP32 must boot with the system 5 V already on, otherwise DFPlayer init fails at boot and the box stays in Passive Mode (auto‑retry after 5 min). Turn on system power **first**, then plug in USB — or press **EN** after power‑on. Opening the serial monitor or uploading also resets the board.
- **Do not bridge the "IN‑OUT" pad** — it would bypass D2, connect USB VBUS straight to the 5 V rail and reintroduce the back‑feed risk.
- **Serial port:** CH340 driver; the COM port number may differ from the old board's.

---

## 3. Power Architecture (As Built)

### 3.1 Power Sources

- **12 V LED PSU:** 12 V / 100 W (prototype)
- **Audio Amplifier PSU:** Separate 12 V / 5 A PSU (temporary noise‑mitigation solution)
- **Buck Converter:** 12 V → 5 V (up to 5 A)

### 3.2 Distribution Strategy

- **+12 V** distributed via WAGO‑style terminals to:
  - LED strips (via MOSFET module)
  - Button LED anodes
  - Buck converter input
- **+5 V** distributed from ESP32 5 V rail via WAGO to:
  - DFPlayer Mini *(Variant G)*
  - SPDIF → I2S converter *(Variant P — confirm module supply voltage at bring-up)*
  - MOSFET module logic input
- **Common Ground:**
  - ESP32, DFPlayer, MOSFET logic, button logic, and LED PSU grounds are tied together
  - Audio amplifier ground is isolated by separate PSU

*No fuses are installed in the prototype at this stage.*

---

## 4. LED Strips & Switching

### 4.1 LED Strips

- 12 V COB LED strips
- 2 m per wing (prototype)
- Single‑color per wing (Blue / Red / Green / Yellow)

### 4.2 MOSFET Switch Module

- 4‑channel IRF540N MOSFET module (low‑side switching)
- Each channel switches LED strip negative

### 4.3 PWM Control Pins (Locked)

| Wing   | GPIO |
|--------|------|
| Blue   | 23   |
| Red    | 19   |
| Green  | 18   |
| Yellow | 5    |

PWM generation and fade behavior are handled in firmware; hardware provides low‑side switching only.

---

## 5. Arcade Buttons

### 5.1 Button Inputs

- 60 mm illuminated arcade buttons (12 V LED)
- Button contacts wired to ESP32 GPIOs using **INPUT_PULLUP** logic

**GPIO Assignments** (Blue: GPIO 21 → GPIO 32 Feb 2026; GPIO 32 → GPIO 26 Mar 2026):

| Wing   | GPIO |
|--------|------|
| Blue   | 26   |
| Red    | 13   |
| Green  | 14   |
| Yellow | 27   |

### 5.2 Button Conditioning (Implemented)

Each button input includes:
- **10 kΩ pull‑up to 3.3 V**
- **100 nF ceramic capacitor to GND**
- **1 µF electrolytic capacitor to GND** (added Feb 2026, in parallel with 100 nF — broader low-frequency filtering)

This RC network eliminates noise and ghost presses caused by long cable runs and EMI. The 1 µF cap provides additional filtering of lower-frequency transients that the 100 nF alone cannot suppress.

### 5.2.1 Microswitch Wear (Field Finding, Oct 2026)

The RC network cannot mask a failing switch. In Oct 2026 the BLUE button produced repeated 2–19 ms contact bounces (ghost clicks) that the other three buttons did not. A BLUE↔YELLOW GPIO swap at the button box showed the bounce followed the physical button, not the GPIO/wiring. Replacing the BLUE arcade button's microswitch resolved it.

**Maintenance:** If one channel shows repeated ghosts in Diagnostic Mode (`[DIAG] GHOST:`), suspect the microswitch first — swap-test, then replace. Keep spare microswitches on site.

### 5.3 Button LED Integration (Final, Implemented Design)

- Button LEDs are **12 V devices**
- Button LED **anodes** connect directly to +12 V
- Button LED **cathodes** are connected to the **same MOSFET channel** as the corresponding LED strip

**Result:**
- Button LEDs mirror LED strip PWM exactly
- No ESP32 GPIOs are used to drive button LEDs
- Previously assigned "button LED GPIOs" are **unused / reserved**

This behavior has been implemented and tested in hardware.

---

## 6. DFPlayer Mini Audio Subsystem [Variant G]

### 6.1 Power & Decoupling

- Powered from regulated 5 V
- Decoupling at DFPlayer VCC/GND:
  - 100 nF ceramic capacitor
  - 470 µF electrolytic capacitor

### 6.2 UART Connection

- ESP32 TX2 (GPIO17) → DFPlayer RX via **1 kΩ resistor**
- ESP32 RX2 (GPIO16) ← DFPlayer TX

### 6.3 Audio Signal Conditioning (As Built)

- DFPlayer DAC_R output → amplifier TRS ring via **1 kΩ series resistor**
- Additional analog conditioning network present (AC coupling / pop suppression), implemented during tuning

*(Exact analog topology to be preserved as‑built; not modified in this baseline.)*

### 6.4 DFPlayer Mini – Operational Constraints (Baseline)

**SD Card Structure (Locked)**
- All audio files must reside in the `/mp3` directory
- Files must be named using **three-digit numeric format** (e.g., `061.mp3`)

**Track Mapping (Interactive Mode)**

| Wing   | File       |
|--------|------------|
| Blue   | 061.mp3    |
| Red    | 062.mp3    |
| Green  | 063.mp3    |
| Yellow | 064.mp3    |

**Playback Method (Locked)**
- Playback function: `dfp.playMp3Folder(trackNumber)`
- Playback must be guarded to prevent re-entrant commands
- Stopping previous playback before starting a new one improves stability

---

## 7. ESP32 Decoupling

- 470 µF electrolytic capacitor between ESP32 5 V and GND
- 100 nF ceramic capacitor between ESP32 3.3 V and GND

---

## 8. Wiring & Interconnects

- WAGO‑style terminals used for:
  - 12 V distribution
  - 5 V distribution
  - Common ground star points
- USB‑C cable for upload / serial monitor during development (system 5 V stays on — see §2.1); in operation the ESP32 is powered from the buck converter

---

## 9. Audio Input: SPDIF → I2S [Variant P]

### Primary Musical Analysis Source

Party Mode relies on digital audio analysis via I2S as the primary source for detecting musical context.

### Hardware Path (Validated & In Use)

Source: either the Focusrite Scarlett 16i16 S/PDIF coax output or the Pioneer DJM-900NXS2 digital (coax) output — one connected at a time.

```
Mixer / sound card SPDIF (coax) output
    ↓
SPDIF → I2S converter
    ↓
ESP32 I2S peripheral (RX, slave mode)
```

### Assumed Audio Format (Frozen)

| Parameter    | Value                          |
|--------------|--------------------------------|
| Sample rate  | 48 kHz                         |
| Sample width | 24-bit                         |
| Packing      | Right-justified in 32-bit words |

All analysis code assumes this format. Any change requires full re-validation.

### ESP32 I2S Pin Mapping

The ESP32 is configured as an I2S slave receiver with the following GPIO mapping:

| Signal       | GPIO | Note |
|--------------|------|------|
| BCLK (Bit Clock) | 33 | moved from GPIO 26 Mar 2026 |
| LRCK / WS (Word Select) | 25 | |
| DATA IN      | 32   | moved from GPIO 22 Mar 2026 |
| MCLK         | Not used | |

**Rationale (Mar 2026):** BTN_BLUE moved from GPIO 32 → GPIO 26 for convenience, freeing GPIO 32 for I2S DATA. I2S BCLK moved from GPIO 26 → GPIO 33 (previously unused/reserved). Re-validate I2S clocking and signal integrity after rewiring.

### Critical: Correct 24-bit Right-Justified Decode

The SPDIF-to-I2S converter outputs 24-bit right-justified samples packed into 32-bit words.

**Correct decoding is mandatory.** Any sketch that does not implement this decode path is invalid by default.

```cpp
int32_t sample = raw >> 8;
float x = sample / 8388608.0f;
```

**Incorrect decoding causes:**
- False silence
- Broken RMS calculations
- Invalid state transitions

DSP behavior, beat detection, musical timing, or audio-synchronized visuals are explicitly out of scope for this baseline and are documented separately in post-baseline materials.

---

## 10. MIDI Clock Input [Variant P]

### Timing Authority

**MIDI clock is the authoritative timing source in Party Mode.**

### MIDI Transport Paths

**Validated (Development & Testing)**
- USB-MIDI from Ableton (full START / STOP / CONTINUE / CLOCK semantics)
- DIN MIDI via optocoupler (see below)

**Defined but Not Yet Fully Validated (Field Path)**
- Mixer USB-MIDI output
- External USB MIDI Host
- ESP32 UART RX (GPIO 34)

### MIDI Clock Sources (Variant P)

The party board has a **single DIN MIDI IN**. Either source is plugged into it — never both at once:

| Source | Path to the DIN input | Status |
|---|---|---|
| Focusrite Scarlett 16i16 (Ableton clock) | Scarlett MIDI OUT (DIN) → DIN MIDI IN | Validated on the previous board |
| Pioneer DJM-900NXS2 mixer | Mixer USB MIDI → DORMIDI USB MIDI host box → DIN MIDI IN | Tempo Integrity Guard field-validated vs. DJM; re-validate on new board |

No firmware setting selects the source; the Tempo Integrity Guard (`PARTY_MODE_REQUIREMENTS.md §3.1`) handles the DJM's clock irregularities during breaks.

### ESP32 MIDI Input (Recommended & Reserved)

| Parameter | Value |
|-----------|-------|
| UART RX pin | GPIO 34 |
| Baud rate | 31,250 bps (standard MIDI) |

GPIO 34 is RX-only and has no internal pull-up.

Two mutually exclusive electrical input options exist:
1. **DIN MIDI via optocoupler** (preferred, field-safe)
2. **USB-UART input** for development only

**Rule:** DIN MIDI IN and USB-UART MIDI input must never be connected at the same time.

### DIN MIDI IN — Optocoupler Interface

**Validated & Rebuild-Critical**

This interface is not generic. The wiring and pull-up configuration documented here are required for reliable operation with the ESP32 and must be preserved for any future rebuild.

**Input (DIN Connector)**
- Left MIDI pin (viewed from back of connector) → 220 Ω → 6N138 pin 2
- Right MIDI pin → 6N138 pin 3

**Optocoupler: 6N138**

| Pin | Connection |
|-----|------------|
| 8   | 3.3 V |
| 8   | 100 nF capacitor → Pin 5 |
| 5   | GND |
| 7   | GND via 4.7 kΩ |
| 6   | ESP32 GPIO 34 (UART RX) |
| 6   | 10 kΩ pull-up to 3.3 V (required; GPIO34 has no internal pull-up) |

**Validation**
- Tested using Ableton MIDI output
- Source: Focusrite Scarlett 16i16 MIDI OUT
- Stable MIDI clock ingestion confirmed

### USB-UART MIDI Clock Ingress (Development Harness Only)

- Not MIDI-spec, but acceptable for development
- Hairless forwards raw MIDI bytes
- Baud rate used successfully: 115,200
- MIDI bytes (e.g. 0xF8) forwarded verbatim

This path is intended for:
- Development
- Debug
- Early timing validation

**Not for final deployment.**

---

## 11. Validated Electrical & Control Findings (Baseline-Critical)

The following findings were discovered empirically during development and are **critical to correct operation** of the existing hardware. They are considered part of the frozen baseline.

### 11.1 MOSFET Minimum Effective Duty Limitation

- The IRF540N-based MOSFET switch module does **not conduct linearly at very low PWM duty** when driven at 3.3 V gate voltage.
- Below a minimum duty threshold, LED strips remain dark or respond inconsistently.

**Validated solution (locked):**
- On button press, firmware must **immediately jump PWM duty to a minimum visible value** (empirically ~70/255).
- After the initial jump, PWM may ramp linearly to full brightness.
- Fade-out to zero duty does **not** use a minimum clamp.

This behavior is required to guarantee instant visual feedback on short button presses.

### 11.2 PWM Configuration Constraints (ESP32)

- PWM method: `analogWrite()` / ESP32 LEDC backend
- Stable, silent operating envelope:
  - Frequency: ~12–12.5 kHz
  - Resolution: 8-bit (0–255)

Attempts at higher frequency + resolution combinations (e.g., 25 kHz @ 12-bit) were unstable or non-functional.

### 11.3 Power Budget & LED Usage Constraints

- LED PSU (prototype): **12 V / 100 W (~8.3 A max continuous)**

**Implications:**
- Sustained full-brightness operation of all four wings simultaneously is **not allowed**.
- Lighting patterns must:
  - Prefer one dominant wing at a time
  - Allow short overlaps of two wings
  - Reserve four-wing activation for brief, low-duty accents

Firmware patterns must respect a global brightness cap to avoid PSU overload.

### 11.4 Audio Noise Root Cause & Mitigation (Baseline) [Variant G]

- Background audio noise during LED activity was traced to **conducted supply/ground noise** caused by high LED current switching.
- The issue is **not** caused by PWM frequency, software timing, or DFPlayer logic.

**Validated mitigation:**
- Powering the audio amplifier from a **separate 12 V PSU** eliminates noise completely.

This solution is currently in use and is considered part of the baseline electrical topology.

---

## 12. Firmware Toolchain & Version Constraints

- Development environment: Arduino IDE
- ESP32 boards package: **Espressif ESP32 v3.3.5**

This version is required for:
- Correct `analogWrite()` behavior
- Stable LEDC PWM operation

### ESP32 LEDC API (Core 3.x – Locked Requirement)

With ESP32 boards package v3.x, the legacy LEDC API `ledcSetup()` / `ledcAttachPin()` is no longer available.

All PWM control **must** use:

```cpp
ledcAttach(pin, frequency, resolutionBits)
ledcWrite(pin, duty)
```

Use of deprecated LEDC functions will result in compilation failure.
This constraint applies to all baseline-compatible firmware.

---

## 13. Bill of Materials (As-Built)

### Core Electronics

- ESP32-DevKitC-32E (ESP32-WROOM-32E)
- ESP32 expansion / carrier board
- 4-channel IRF540N MOSFET switch module

### Audio Output [Variant G]

- DFPlayer Mini MP3 module
- Lepy LP-2020A amplifier
- Pyle PDWR30B speakers

### Audio Analysis [Variant P]

- SPDIF → I2S Converter
- MIDI DIN Input port
- 6N138 Optocoupler for MIDI signal
- DORMIDI USB MIDI Host Box – bridge between Mixer MIDI USB Output and system MIDI DIN Input

### Power

- 12 V / 100 W LED PSU
- 12 V → 5 V buck converter (5 A)
- Separate 12 V / 5 A PSU for amplifier *(Variant G)*

### Lighting & Inputs

- 12 V COB LED strips (2 m per wing)
- 60 mm 12 V illuminated arcade buttons (4 colors)

### Interconnects & Passives

- WAGO-style distribution terminals
- Assorted ceramic (100 nF) and electrolytic capacitors
- Resistors (1 kΩ, 10 kΩ, 4.7 kΩ, 220 Ω)

---

## 14. What Is Explicitly OUT OF SCOPE

The following are **not** part of this baseline and must not be assumed:
- Musical state machine logic
- Threshold values
- MIDI clock interpretation semantics
- Visual pattern behavior
- Party Mode firmware logic

All of the above will be introduced after this baseline.

---

## 15. Baseline Status

✅ Hardware wiring validated
✅ Button noise eliminated
✅ LED PWM switching stable and silent
✅ DFPlayer audio stable under PWM load (Variant G)
⏳ Variant P board: SPDIF→I2S and DIN MIDI path to be re-validated at bring-up (`PARTY_ONLY_REQUIREMENTS.md` on `party-only`)

**This document represents the authoritative ground truth for the Shimon installation prior to audio‑sync expansion.**
