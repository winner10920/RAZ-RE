# Q15 Fixed-Point FFT Spectrum Analyzer (`XD0011` / N32G031K8)

Standalone, CMSIS-DSP-free real-time **256-point real-packed Q15 fixed-point FFT Spectrum Analyzer** for the **`XD0011`** PCB (`N32G031K8` 48 MHz Cortex-M0, 64 KB Flash, 8 KB SRAM, `128 × 160` NV3029/ST7735S TFT).

Source files:
- Configuration & hardware audit table: [fft_analyzer.h](keil-mdk/inc/fft_analyzer.h)
- Q15 FFT engine, `TIM1`-paced ADC capture & incremental TFT renderer: [fft_analyzer.c](keil-mdk/src/fft_analyzer.c)
- Controls, entry gesture & battery-safety integration: [main.c](keil-mdk/src/main.c)

---

## 1. Q15 Fixed-Point FFT Design & Performance

<p align="center">
  <img src="images/sim/screen_fft.png" alt="Q15 FFT Spectrum Analyzer Simulation" width="240" />
  <br />
  <sub><em>Simulated 20 kHz span rendered directly by the Q15 FFT engine in <code>fft_analyzer.c</code> (<code>P1:3.20k</code>, <code>P2:9.60k</code>, yellow peak caret, green/yellow/red bar zones, and decaying white peak-hold caps).</em></sub>
</p>

| Parameter | Specification |
| :--- | :--- |
| **Algorithm** | 256-point real-packed Radix-2 DIT FFT via an in-place 128-point complex FFT + real-unpack stage (zero CMSIS-DSP, zero floating point) |
| **Output Resolution** | **128 positive bins** (`k = 0..127`), mapped **1:1 across all 128 horizontal pixels** of the TFT |
| **DC Removal** | Exact block mean (`(sum + 128) >> 8`) subtracted prior to windowing; bin `0` suppressed so mid-rail bias never swamps bins `0–1` |
| **Dynamic Precision** | Block-floating-point pre-shift (`<< 3` .. `<< 7`) maximizes Q15 headroom on small (10–50 mVpp) signals, then re-normalizes after unpack so silence stays quiet and full-scale never clips |
| **Windowing** | Symmetric **Q15 Hann window** (128-entry half-table in `const` Flash, 256 B) |
| **Overflow Protection** | Per-stage right shift (`>> 1` across all 7 butterfly stages + unpack = `1/256` total scaling) guarantees zero `int16_t` overflow |
| **Magnitude & Display Scale** | Exact integer Euclidean magnitude (`isqrt32(re^2 + im^2)`) mapped via fast Q4 `log2` across an **~66 dB dynamic range** (`-66 dBFS` to `0 dBFS` over 112 vertical pixels, ~1.7 px/dB) |
| **Peak Detection** | Dominant peak (`P1`) + well-separated secondary local maximum (`P2`, `>= 5` bins away) with **3-point parabolic sub-bin frequency interpolation** and a top caret marker |
| **Display Rendering** | Flicker-free differential column updates over 24 MHz polled 8-bit `SPI1` (green/yellow/red bar zones + decaying white peak-hold caps) |
| **Compute Time @ 48 MHz** | **< 0.7 ms** total (mean + Hann + 448 Q15 butterflies + real unpack + 128× `isqrt32` + log scale); differential TFT pass takes **~1.5–2.5 ms** |

### Flash, SRAM & Stack Footprint

The FFT module reuses the existing 4-byte-aligned 1,024-byte global `buffer[BUFFER_SIZE]` (which is otherwise idle whenever SPI Flash streaming / Gallery mode is inactive):

| Slice inside `buffer[1024]` | Type | Size | Purpose |
| :--- | :--- | :---: | :--- |
| `buffer[0 .. 511]` | `int16_t[256]` | 512 B | Raw 12-bit ADC capture → DC-removed & windowed → in-place 128-pt complex FFT |
| `buffer[512 .. 767]` | `uint16_t[128]` | 256 B | Unpacked 256-point real FFT magnitudes (`mag[0..127]`) |
| `buffer[768 .. 895]` | `uint8_t[128]` | 128 B | Previous frame bar heights (`prev_bar[]`) for differential redraw |
| `buffer[896 .. 1023]` | `uint8_t[128]` | 128 B | Decaying peak-hold bar heights (`peak_bar[]`) |

All lookup tables live strictly in **`const` Flash** (`k_fft_hann_half[128]` = 256 B, `k_fft_sin256[256]` = 512 B, `k_fft_bitrev128[128]` = 128 B; 896 B total):

- **`fft_analyzer.o` footprint:** `4,116 B` Code + `1,206 B` RO-data + **`12 B` static SRAM** (`2 B` RW + `10 B` ZI)
- **Full firmware totals (AC6 / MicroLIB):**
  - **Flash (`Code + RO + RW`):** `43,784 B` (`42.76 KB / 64 KB`, > 21 KB free)
  - **SRAM (`RW + ZI`, incl. 3 KB stack):** `5,232 B` (`5.11 KB / 8 KB`, +16 B over baseline)
  - **Max stack depth (`ReFlasher.htm`):** `1,208 B` (`FFTAnalyzer_Update` max depth is `496 B`)

---

## 2. `XD0011` Analog Input Pins & N32G031 OPAMP/PGA Findings

Verified directly against `n32g031_opamp.h`, `n32g031_adc.h`, `EN_UM_N32G031 Series User Manual V2.2.0` (Ch. 22, pp. 536–543), `EN_DS_N32G031 Series Datasheet V1.3.0` (Table 3-1 & Table 4-36), and SDK example `OpaAdByTim/src/main.c`.

### Critical N32G031 OPAMP / `PA6` Hardware Finding

On the N32G031K8, the internal `OPAMP` supports non-inverting PGA gains of **`2×`, `4×`, `8×`, `16×`, and `32×`** (`OPAMP_CS.MOD = 2'b10`, `GBW = 2.5 MHz`: BW = `1 MHz @ 2×`, `500 kHz @ 4×`, `125 kHz @ 16×`, `62.5 kHz @ 32×`).

However, **`OPAMP_VOUT` is hardwired simultaneously to BOTH internal `ADC_CH_6` AND physical pin `PA6`**, and register `OPAMP_CS` (`0x40002000`) has **no output-disconnect / internal-only switch bit**. On an unmodified `XD0011` PCB, **`PA6` drives `LCD_BACKLIGHT` (`TIM3_CH1`, `AF2`, 20 kHz active-LOW PWM)**:
- Enabling `OPAMP` while `PA6` runs `TIM3_CH1` creates pin contention and injects 20 kHz rail-to-rail PWM directly onto `ADC_CH_6`.
- Switching `PA6` to `GPIO_MODE_ANALOG` kills backlight PWM control and loads `OPAMP_VOUT` (`0.5 mA` max drive, `R_LOAD >= 10 kΩ` spec) with the backlight driver circuit.

Because of this silicon limitation, **`FFT_USE_PGA` defaults to `0`** (direct ADC sampling on `PA0`, zero backlight conflict). Full `OPAMP` PGA code is built-in and compile-verified (`n32g031_opamp.c` is included in `ReFlasher.cproject.yml` and stripped to 0 B when `FFT_USE_PGA == 0`): if you hardware-modify a board to isolate/reroute the LCD backlight off `PA6`, simply set `#define FFT_USE_PGA 1` in [fft_analyzer.h](keil-mdk/inc/fft_analyzer.h) with `PA0`, `PA1`, or `PA4`.

### Selectable `XD0011` Analog Input Pin Options (`FFT_INPUT_PIN_SELECT`)

| Macro | Pin / ADC Ch | N32G031 OPAMP Mapping | Hardware Caveats & Usage Notes |
| :--- | :--- | :--- | :--- |
| **`FFT_INPUT_PA0`** *(default)* | `PA0` (`ADC_CH_0`) | `OPAMP_CS_VPSEL_PA0` (`001`) *(PA6 conflict if PGA=1)* | Spare analog input (QFN32 pin 6, already `ANALOG` at boot). Direct `0..3.0 V` unattenuated input. |
| **`FFT_INPUT_PA1`** | `PA1` (`ADC_CH_1`) | `OPAMP_CS_VPSEL_PA1` (`010`) *(PA6 conflict if PGA=1)* | `TV1_SENSE` (Coil 1 pad): easy solder access, onboard **1:1 resistor divider** (`0.5×` attenuation, up to ~6.0 V peak). `TV1` MOSFET (`PA5`) is forced OFF in FFT mode. |
| **`FFT_INPUT_PA2`** | `PA2` (`ADC_CH_2`) | `OPAMP_CS_VMSEL_PA2` (`00`) — **VM only** (no PGA VP) | `TV2_SENSE` (Coil 2 pad): easy solder access, onboard **1:1 resistor divider** (`0.5×` attenuation). `TV2` MOSFET (`PB8`) is forced OFF in FFT mode. |
| **`FFT_INPUT_PA3`** | `PA3` (`ADC_CH_3`) | None (`COMP_INP` only) | `MIC` directional pressure switch (digital, **not** an audio mic). **Desolder the capsule** to reclaim a convenient 3-pad `VDD / GND / PA3` analog header (`0..3.0 V`). `EXTI3` is automatically masked on entry and restored on exit. |
| **`FFT_INPUT_PA4`** | `PA4` (`ADC_CH_4`) | `OPAMP_CS_VPSEL_PA4` (`011`) *(PA6 conflict if PGA=1)* | Spare/NC QFN32 pin 10 (`GPIO_PA4`). Driven LOW before switching to `ANALOG` (N32G031 Errata 4.1) and restored to `OUTPUT_PP LOW` on exit. |
| **`FFT_INPUT_PB2`** | `PB2` (`ADC_CH_10`) | `OPAMP_CS_VMSEL_PB2` (`11`) — **VM only** (no PGA VP) | `BATT_V_DIV` (1:1 battery divider, gated by `PA12` `BATT_DIV_EN`). Zero-solder way to view battery/charger ripple. |

**Unavailable ADC pins on `XD0011`:** `PA5` (`TV1` MOSFET), `PA6` (`LCD_BACKLIGHT` / `OPAMP_VOUT`), `PA7` (`BUTTON`), `PB0` (`LP4086_ISET`), `PB1` (`LP4086_CHRG`), plus `PB10` / `PF0` / `PB14` (not bonded on QFN32 4×4).

---

## 3. External Signal Conditioning (Bipolar AC & Protection)

The N32G031 ADC accepts **unipolar `0 V` to `VDDA` (~`3.0 V`)** only. Driving a pin below `-0.3 V` injects negative substrate current and degrades ADC accuracy across channels (Datasheet Table 4-34, Note 1).

To feed audio or bipolar AC signals (line-level audio, electret mic preamp, function generator) into `PA0`, `PA3` (desoldered), or `PA4`:

```text
                    VDD (~3.0 V)
                        │
                       10 kΩ
                        │
AC In ──┤├──── 1 kΩ ────┼───────► ADC Pin (PA0 / PA3 / PA4)
       1–10 µF          │          (Biased at VDD/2 ≈ 1.50 V)
                       10 kΩ
                        │
                       GND
```

- **AC-coupling corner frequency:** `10 µF` into `5 kΩ` parallel bias gives `f_c ≈ 3.2 Hz` (passes full audio cleanly).
- **Input protection:** Add a `1 kΩ` series resistor and low-Vf Schottky clamp diodes (e.g., BAT54S) to `GND` and `VDD` if probing unknown/high-voltage circuits.
- **High-frequency ranges (`100 kHz` / `200 kHz`):** Keep source impedance `<= 1–2 kΩ` (or buffer with an external op-amp) so the internal `15 pF` S/H capacitor settles within `6.5–14.5` ADC cycles.
- **Using `PA1` / `PA2` coil pads:** Remember the onboard 1:1 divider attenuates by `0.5×` (mid-rail is `~3.0 V` at the coil pad, `~1.5 V` at the MCU pin).

---

## 4. Calibrated Frequency Ranges (`48 MHz` `TIM1`-Paced ADC)

All 8 ranges divide `48,000,000 Hz` with **zero integer remainder (0.000% timer error)** using idle `TIM1` (while `PB8` MOSFET is clamped LOW and `MOEN = 0`), leaving `TIM3`, `TIM6`, `LPTIM`, and `DMA_CH1–CH5` completely untouched:

| # | Display Span | Nyquist (`Fmax`) | Sample Rate (`Fs`) | Resolution (`Δf = Fs/256`) | `TIM1` `PSC` / `ARR` | Capture Time | `fADC` (`ADCHCLK`) | Sample Time (`Ts`) | Total `t_conv` |
| :-: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| 1 | `1kHz` | `1.0 kHz` | `2,000 Hz` | `7.81 Hz` | `0` / `23999` | `128.0 ms` | `8 MHz` (`/6`) | `120.5` cyc | `16.6 µs` |
| 2 | `2.5k` | `2.5 kHz` | `5,000 Hz` | `19.53 Hz` | `0` / `9599` | `51.2 ms` | `8 MHz` (`/6`) | `120.5` cyc | `16.6 µs` |
| 3 | `5kHz` | `5.0 kHz` | `10,000 Hz` | `39.06 Hz` | `0` / `4799` | `25.6 ms` | `8 MHz` (`/6`) | `88.5` cyc | `12.6 µs` |
| 4 | `10kHz` | `10.0 kHz` | `20,000 Hz` | `78.13 Hz` | `0` / `2399` | `12.8 ms` | `12 MHz` (`/4`) | `56.5` cyc | `5.71 µs` |
| 5 | **`20kHz`** *(default)* | **`20.0 kHz`** | **`40,000 Hz`** | **`156.25 Hz`** | `0` / `1199` | `6.40 ms` | `12 MHz` (`/4`) | `42.5` cyc | `4.54 µs` |
| 6 | `50kHz` | `50.0 kHz` | `100,000 Hz` | `390.63 Hz` | `0` / `479` | `2.56 ms` | `16 MHz` (`/3`) | `29.5` cyc | `2.59 µs` |
| 7 | `100k` | `100.0 kHz` | `200,000 Hz` | `781.25 Hz` | `0` / `239` | `1.28 ms` | `16 MHz` (`/3`) | `14.5` cyc | `1.66 µs` |
| 8 | `200k` | `200.0 kHz` | `400,000 Hz` | `1,562.5 Hz` | `0` / `119` | `0.64 ms` | `16 MHz` (`/3`) | `6.5` cyc | `1.16 µs` |

---

## 5. On-Device Controls & Safety Behavior

| Entry Gesture (`FFT 2/3*` on Main Dashboard) | Freeze / Hold Active (`2x` Click: `PA0 HOLD`) |
| :---: | :---: |
| <img src="images/sim/screen_dashboard_fft_hold.png" alt="FFT Hold Gesture Prompt" width="220" /> | <img src="images/sim/screen_fft_hold.png" alt="FFT Hold Mode Active" width="220" /> |

### Entering FFT Mode (from Main Dashboard)
- Perform **`3×` consecutive 2-second holds** on `PA7` (`BUTTON`), each held **`>= 2.0 s` and `< 7.0 s`** (avoiding the 7-second SWD/UART toggle), with **`<= 3.0 s`** between release and the next press.
- Visual feedback on the Main Dashboard status line (`y = 60`):
  - While crossing 2.0 s: `FFT 1/3*` / `FFT 2/3*` / `FFT 3/3*` (cyan)
  - After releasing the 1st and 2nd holds: `FFT 1/3` / `FFT 2/3` (yellow)
  - Releasing the 3rd qualifying hold enters FFT Spectrum Analyzer mode immediately.
- Any short click, timeout (`> 3 s`), mode switch, or 7-second UART/SWD toggle resets the hold counter cleanly.

### Controls Inside FFT Mode

| Button Action | Behavior (`FFT_USE_PGA == 0`, default) | Behavior (`FFT_USE_PGA == 1`, PA6-mod) |
| :--- | :--- | :--- |
| **1 short click (`1x`)** | Cycle frequency span (`1kHz` → `200kHz` wrap) | Cycle frequency span (`1kHz` → `200kHz` wrap) |
| **2 short clicks (`2x`)** | Toggle **Freeze / Hold** (`HOLD` ↔ live) | Cycle PGA gain (`1x` / `2x` / `4x` / `8x` / `16x` / `32x`) |
| **3 short clicks (`3x`)** | Exit FFT mode cleanly back to Main Dashboard | Exit FFT mode cleanly back to Main Dashboard |
| **Hold 7 seconds** | Cleanly exits FFT mode and toggles SWD ↔ UART | Cleanly exits FFT mode and toggles SWD ↔ UART |

### Power, Sleep & Hardware Safety
- **Outputs forced OFF:** `Settings_ApplyOutputsOff()` runs on entry and `Settings_ServiceMicAuto()` is paused while FFT mode is active, so `TV1`/`TV2` MOSFETs never fire during sampling.
- **Clean restoration on exit:** Stops `TIM1`, calls `MosfetPWM_Init()`, disables `OPAMP` & restores `PA6` 20 kHz backlight PWM (if `FFT_USE_PGA == 1`), restores `ADC` clock to `8 MHz` (`DIV6`), and restores `PA3`/`EXTI3` or `PA4` to their boot configurations.
- **Watchdog & Battery Protection:** Feeds `IWDG` (if enabled), respects the configured `SleepWake` inactivity timeout (including `∞` Never), and runs `VoltageMonitor_UpdateReadings()` every `1.5 s` between frames (restoring `8 MHz` ADC clock during the reading) so **Tier 1 (`<= 5%`)** and **Tier 2 (`< 3.10 V`)** Li-ion protection remain active.
