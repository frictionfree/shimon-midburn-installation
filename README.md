# 🦋 Shimon – An Interactive Butterfly

**An immersive light, sound, and memory game installation by [Gal Triffon](#credits)**  
Inspired by the classic *Simon* game, reimagined as a large, responsive butterfly for the [Midburn Festival](https://midburn.org).

---

## 🎛️ Party-Only Build (branch `party-only`)

This branch is the **party** firmware for the Shimon butterfly: during DJ sets the four wings play beat-synchronous light patterns that follow the music.
The Simon Says game lives on the sibling branch **`game-only`**; both share one hardware layer (`SYSTEM_REQUIREMENTS.md §14`).

- **Timing:** MIDI clock from the Focusrite Scarlett 16i16 or the Pioneer DJM-900NXS2 (DIN MIDI IN)
- **Musical context:** S/PDIF from the mixer / sound card → I2S → ESP32 audio analysis (STANDARD / BREAK / DROP)
- **Visuals:** 12 patterns (6 standard, 3 break, 3 drop), switched every 8 bars, power-capped across the four wings

---

## ⚙️ Technical Overview

| Subsystem | Description |
|------------|--------------|
| **Controller** | ESP32-WROOM-32E DevKitC (USB-C, Arduino framework) |
| **Audio in** | SPDIF (coax) → I2S converter, ESP32 I2S slave (48 kHz, 24-bit) |
| **Timing in** | DIN MIDI IN via 6N138 optocoupler → UART1 (31250 bps) |
| **Lighting** | Four 12 V COB LED strips, IRF540N MOSFET module, 12.5 kHz PWM |
| **Input** | Four illuminated arcade buttons (LEDs mirror the strips in hardware) |
| **Framework** | [PlatformIO](https://platformio.org/) + Arduino core for ESP32 (`board = esp32dev`) |

Full hardware truth: `hardware-baseline.md` (Variant P board).

---

## 🧠 Firmware Architecture

- **Boot:** auto-start Party Mode; hold Yellow at power-on for the mode menu; hold Yellow 3 s to exit any mode
- **Party Mode:** MIDI clock drives beats → context state machine (from I2S features) → pattern engine
- **Signal loss:** no MIDI → waiting / fail indicator with auto-recovery; no audio → degraded beat-only patterns
- **Buttons:** Red short = resync, Red long (3 s) = hard reset

Requirements: `PARTY_ONLY_REQUIREMENTS.md` (build) and `PARTY_MODE_REQUIREMENTS.md` (detection + patterns).

---

## 🧰 Hardware Pin Mapping (`include/board.h`)

| Function | GPIO | Notes |
|-----------|------|-------|
| **LED – Blue / Red / Green / Yellow** | 23 / 19 / 18 / 5 | MOSFET gates, PWM |
| **Button – Blue / Red / Green / Yellow** | 26 / 13 / 14 / 27 | INPUT_PULLUP + RC filter |
| **I2S BCLK / LRCK / DATA** | 33 / 25 / 32 | SPDIF→I2S converter (slave) |
| **MIDI RX** | 34 | UART1, external 10 kΩ pull-up |
| **Service LED** | 2 | Onboard |

---

## 🛠️ Development

```bash
pio run -e hardware -t upload      # COM3
pio run -e hardware-com6 -t upload # COM6
pio device monitor -e hardware
pio run -e pattern_test -t upload  # single pattern at 120 BPM (PATTERN_TEST=N in platformio.ini)
```

---

## 🧾 Bill of Materials (Highlights)

- ESP32-DevKitC-V4 (Digi-Key # 1965-ESP32-DEVKITC-32E-ND)  
- SPDIF → I2S converter  
- DIN MIDI input + 6N138 optocoupler  
- DORMIDI USB MIDI host box (DJM-900NXS2 USB MIDI → DIN)  
- 12 V / 100 W LED PSU + 12 V → 5 V buck converter  
- 4-channel IRF540N MOSFET module  
- 12 V COB LED strips (2 m per wing)  
- 4 × Illuminated arcade buttons  
- WAGO connectors / IDEC terminal blocks  
- PTC fuses and Schottky diodes  

(Full BOM available in [`docs/Shimon.pdf`](docs/Shimon.pdf).)

---

## 🧱 Physical Design

- **Wings:** 3.6 m span × 2.6 m height  
- **Wing colors:**  
  - Green – top-left  
  - Yellow – top-right  
  - Red – bottom-left  
  - Blue – bottom-right  
- **Electronics:** Rear-mounted IP65 enclosure, 1.2 m above base  

---

## 💡 License

This project is released under the **MIT License**.  
See the [`LICENSE`](LICENSE) file for details.

---

## 👤 Credits

- **Artist & Concept:** Gal Triffon  
- **Firmware Development:** Yossi Attas  
- **Sound Design:** TBD  
- **Mechanical Design:** TBD  
- **Built for:** [Midburn Festival 2025](https://midburn.org)
