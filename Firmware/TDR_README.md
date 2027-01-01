# Equivalent-Time Sampling Time Domain Reflectometer (`XD0011` / N32G031K8)

Standalone, zero-floating-point **48 MHz Equivalent-Time Sampling (ETS) Time Domain Reflectometer (TDR)** for the **`XD0011`** PCB (`N32G031K8` 48 MHz Cortex-M0, 64 KB Flash, 8 KB SRAM, `128 × 160` NV3029/ST7735S TFT).

Source files:
- Hardware TX/RX configuration & ETS parameters: [tdr.h](keil-mdk/inc/tdr.h)
- Zero-jitter `TIM1`-to-ADC ETS engine, fault analyzer & differential TFT renderer: [tdr.c](keil-mdk/src/tdr.c)
- Entry via phone-style Home Screen (`TDR`), controls & battery-safety integration: [main.c](keil-mdk/src/main.c)

---

## 1. Simulated `128 × 160` TFT Screen Previews

| Open Cable Fault (`42.5 m` / `139 ft`, `COIL` Mode, `ZERO` Calibrated) | Shorted Cable Fault (`18.2 m` / `60 ft`, `2x` Zoom) |
| :---: | :---: |
| <img src="images/sim/screen_tdr.png" alt="TDR Open Cable Simulation" width="230" /> | <img src="images/sim/screen_tdr_shrt.png" alt="TDR Shorted Cable Simulation" width="230" /> |

<sub><em>Pixel-accurate screens rendered directly from <code>tdr.c</code> via <a href="../Tools/screen_sim/README.md"><code>Tools/screen_sim/simulate_screens.py</code></a>. Shows the cyan <code>t0</code> launch tick, 50% matched-impedance reference line, yellow/red fault caret + dashed vertical marker, and live meters/feet readout.</em></sub>

---

## 2. 48 MHz Equivalent-Time Sampling (ETS) Architecture

Instead of needing a 50+ MSPS real-time ADC, TDR fires a low-duty repetitive step pulse and shifts the hardware ADC trigger by **1 timer clock (`20.833 ns` @ 48 MHz)** across each horizontal bin (`x = 0..127`), averaging `8` pulses per bin (`TDR_AVG_PULSES = 8`):

| Parameter | Specification |
| :--- | :--- |
| **Timebase Clock** | `TIM1` @ `48 MHz` (`PSC = 0` → **`20.833 ns / tick`**) |
| **Pulse Repetition Rate** | `10.0 kHz` (`ARR = 4799` → `100.0 µs` period) |
| **Pulse Width & Thermal Safety** | `640` ticks = `13.33 µs` (**`13.3%` duty cycle**, strictly `<= 15%`; pulses stop between frames) |
| **ADC Trigger & Aperture** | Hardware `ADC_EXT_TRIGCONV_T1_CC1` (`TIM1_CH1` internal `OC1REF` PWM2 rising edge) at **`16 MHz` `ADCCLK`** (`RCC_ADCHCLK_DIV3`) and **`6.5`-cycle** sampling (`ADC_SAMP_TIME_6CYCLES5`, shortest valid N32G031 setting = `406 ns` S/H aperture) |
| **Spatial Step Resolution** | **`~2.06 m / step`** (`~6.76 ft`) @ `VF = 0.66` (`1 tick/step`), refined via Q4 (`1/16`-bin) 50% crossing interpolation |
| **Minimum Detectable Distance** | **~10–15 m** (4-bin launch dead-zone + 406 ns S/H aperture); dead shorts or calibrated opens right at `0 m` are also detected |
| **Distance Math** | 100% 32-bit integer arithmetic (`0` float/double): `dist_dm = (dt_ticks_q4 * vf_pct * 1499 + 38400) / 76800`, `dist_ft = (dist_dm * 3281 + 5000) / 10000` (within `<= 0.1 m` / `1 ft` of exact `0.5 * c * VF * dt` across 1 km) |
| **Frame Rate** | **~8.5 FPS** (`128` pts × `8` avg @ `10 kHz`) / **~15 FPS** (`2x` zoom, `64` pts), flicker-free differential column redraw |

### Selectable Distance / Time Ranges (`1x` short click)

| Range | Mode | Step (`ns`) | Full Window | Post-`t0` Max @ `VF=0.66` | Post-`t0` Max @ `VF=0.85` |
| :---: | :--- | :---: | :---: | :---: | :---: |
| 0 | **`2x` Zoom** (`64` pts × `2 px`) | `20.83 ns` (`1 tick`) | `1.33 µs` | **`115 m`** (`377 ft`) | **`149 m`** (`489 ft`) |
| 1 *(default)* | **`1 tick/px`** (`128` pts) | `20.83 ns` (`1 tick`) | `2.67 µs` | **`247 m`** (`810 ft`) | **`319 m`** (`1047 ft`) |
| 2 | **`2 ticks/px`** (`128` pts) | `41.67 ns` (`2 ticks`) | `5.33 µs` | **`495 m`** (`1624 ft`) | **`637 m`** (`2090 ft`) |
| 3 | **`4 ticks/px`** (`128` pts) | `83.33 ns` (`4 ticks`) | `10.67 µs` | **`989 m`** (`3245 ft`) | **`1274 m`** (`4180 ft`) |

---

## 3. Dual TX/RX Hardware Modes & Wiring Diagrams

Toggle between **`COIL`** and **`FAST`** at runtime with **`4x` short click** (indicated in the top-right header in green `COIL` or yellow `PA4`).

### Mode 1: `COIL` *(Default — `TV2` TX → `TV1`/`PA1` RX, Zero-Jitter Hardware Trigger)*

Uses the board's existing `TV2` high-side MOSFET (`PB8` / `TIM1_CH3` `AF5`) to launch pulses and `TV1_SENSE` (`PA1` / `ADC_CH_1`, onboard 1:1 divider) to sample the cable junction while `TV1` (`PA5` / `TIM8`) is forced OFF (Hi-Z):

```text
  XD0011 Board                                     Cable Under Test (Z0)
 ┌───────────────────────────┐
 │  TV2 Pad (PB8 / TIM1_CH3) ├───[ R_s: 50–100 Ω ]───┬───────► Center / (+)
 │                           │                       │
 │  TV1 Pad (PA1 / 1:1 Div)  ├───────────────────────┘
 │  (PA5 TV1 MOSFET = OFF)   │                       │
 │                           │                  [ R_bleed ]
 │                           │                  [ 2.2–10kΩ]
 │  GND                      ├───────────────────────┴───────► Shield / (-)
 └───────────────────────────┘
```

- **Why `R_s` (`50–100 Ω`)?** Matches source impedance to cable $Z_0$ (`50 Ω` coax / `75 Ω` RG-6 / `100 Ω` Cat5e twisted pair) so the incident launch step sits cleanly near **50% `V_high`** and secondary bounce echoes are damped. Also limits short-circuit current safely (`~40–60 mA` peak × `13.3%` duty = `< 25 mW` average).
- **Why `R_bleed` (`2.2–10 kΩ`)?** Because `TV2` is a high-side MOSFET (actively pulls HIGH, passive pull-down), `R_bleed` cleanly discharges cable capacitance back to `0 V` between 10 kHz pulses.

### Mode 2: `FAST` *(`PA4` Push-Pull TX → `PA0` RX, Active Pull-Down)*

Uses spare `PA4` (`GPIO_MODE_OUTPUT_PP`, `GPIO_SPEED_HIGH`) to drive a crisp 3.0 V push-pull step directly into `PA0` (`ADC_CH_0`, unattenuated `0..3.0 V`) with deterministic `TIM1_CC1` hardware ADC triggering inside a `< 15 µs` IRQ-masked window (`< 10%` duty cycle; `TV1` & `TV2` both forced OFF):

```text
  XD0011 Board                                     Cable Under Test (Z0)
 ┌───────────────────────────┐
 │  PA4 (OUTPUT_PP HIGH)     ├───[ R_s: 50–100 Ω ]───┬───────► Center / (+)
 │                           │                       │
 │  PA0 (ADC_CH_0, 0..3.0 V) ├───────────────────────┘
 │                           │
 │  GND                      ├───────────────────────────────► Shield / (-)
 └───────────────────────────┘
```

- **Advantages of `FAST` mode:** Actively drives both HIGH and LOW (no bleed resistor needed) and produces a faster launch edge than the power MOSFET, ideal for bench coax/Cat5e testing with a 50–100 Ω resistor.
- **Safety:** `PA4` is dropped LOW immediately after every microsecond sample and always restored to `OUTPUT_PP LOW` on mode switch or exit.

---

## 4. Velocity Factor (`VF`) Presets (`2x` short click)

| Preset | `VF` | Typical Cable Types | Wave Speed ($v = c \cdot \text{VF}$) |
| :---: | :---: | :--- | :---: |
| 1 *(default)* | **`0.66`** | RG-58 / RG-174 solid PE coax, Cat5e UTP | `19.79 cm/ns` (`0.65 ft/ns`) |
| 2 | **`0.70`** | Cat6 / Cat6a twisted pair, THHN building wire | `20.99 cm/ns` (`0.69 ft/ns`) |
| 3 | **`0.78`** | Foam-dielectric coax (RG-6 / RG-8X / LMR-240) | `23.38 cm/ns` (`0.77 ft/ns`) |
| 4 | **`0.85`** | Romex NM-B, 300 Ω twin-lead, low-loss foam coax | `25.48 cm/ns` (`0.84 ft/ns`) |

---

## 5. `ZERO` Calibration & Interpreting Traces

### How to Run `ZERO` Calibration
1. Connect your test leads (`R_s` + alligator clips / BNC pigtail) **with the far end of the test leads open** (no cable attached).
2. Select your desired Range (`1x`) and TX/RX mode (`4x`).
3. **Long press (`>= 500 ms`, `< 5000 ms`)** on `PA7`.
4. The firmware captures the open-lead trace into `baseline[128]`, locks the exact hardware + test-lead launch edge `t0` (`s_zero_t0_q4`), calibrates the 50% matched reference line to `V_open / 2`, displays `ZEROED! (t0 LOCKED)` for 1.2 s, and adds a cyan **`Z`** badge to the top-right header.

### Fault Classification Summary

| Readout | Color | Reflection Behavior ($\Gamma$) | Cause |
| :--- | :--- | :--- | :--- |
| **`OPEN XX.Xm XXXft`** | Yellow | Step **UP** from ~50% plateau toward ~100% (`+1`) | Open circuit, cut wire, unconnected cable end |
| **`SHRT XX.Xm XXXft`** | Red | Step **DOWN** from ~50% plateau toward ~0% (`-1`) | Shorted pair, crushed/pinched coax shield |
| **`MATCHED / NO FLT`** | Cyan | Flat plateau near ~50% reference line (`0`) | Cable properly terminated in $Z_0$, or longer than active span |

---

## 6. On-Device Controls & Safety

- **Enter TDR Mode:** Highlight **`TDR`** on the **Home Screen** (`1x`) and **hold `1.5 s`**.
- **Instant Button-Interruptible Sweeps & Live Scan Indicator:** `tdr_capture_trace()` polls `Button_Update()` on every bin and immediately aborts the active sweep + stops `TIM1`/`PA4` pulses as soon as button input is detected, keeping `1x`/`2x`/`3x`/`4x`/`Long` controls crisp and responsive. A pulsing yellow spinner in the header (`| / - \`) and a slim 2 px cyan horizontal scan-progress bar (`y = 19..20`) sweep left-to-right across each capture so active sampling is always visible.
- **`1x` short click:** Cycle Distance/Time Range (`2x` Zoom → `1t/px` → `2t/px` → `4t/px`).
- **`2x` short click:** Cycle Velocity Factor (`0.66` → `0.70` → `0.78` → `0.85`).
- **`3x` short click:** Exit TDR Mode cleanly back to **Home Screen** (disables `TIM1`, forces `TV1`/`TV2` OFF, restores `PA4` LOW and software-triggered `8 MHz` ADC).
- **`4x` short click:** Toggle TX/RX Hardware Mode (`COIL: TV2→TV1` ↔ `FAST: PA4→PA0`).
- **Long press (`0.5–5 s`):** Run `ZERO` Calibration.
- **Hold 7 seconds:** Cleanly exits TDR and jumps to USART1 Terminal (`1x` exits UART back to SWD/Diagnostics).
- **Battery & Watchdog Safety:** Periodically pauses pulses (`TDR_PrepareForTelemetry()`) every 1.5 s to run `VoltageMonitor_UpdateReadings()` so Tier 1 (`<= 5%`) and Tier 2 (`< 3.10 V`) Li-ion protection stay active, feeds `IWDG` if enabled, and honors `SleepWake` timeouts.

---

## 7. Memory Footprint & Verification Tests

Reuses the existing 1,024-byte global `buffer[]` (`trace[128]` = 256 B, `baseline[128]` = 256 B, `prev_y0[128]` = 128 B, `prev_y1[128]` = 128 B):
- **`tdr.o` footprint:** `6,082 B` Code + `108 B` RO-data + **`23 B` static SRAM** (`10 B` RW + `13 B` ZI)
- **Full firmware totals (AC6 `-Oz` / MicroLIB):** `55,476 B` (`54.18 KB / 64 KB`) Flash, `5,640 B` (`5.51 KB / 8 KB`) SRAM (incl. 3 KB stack), **`1,240 B`** max stack depth.

Run the host TDR math, noisy-waveform fault detection, ETS safety audit, and pixel-accurate screen-layout test suites:

```bash
# Requires host gcc + shared Python venv (see Firmware/README.md)
source .venv/bin/activate
python3 Tools/flash_tools/test_tdr_math.py
python3 Tools/screen_sim/test_simulator.py
```
