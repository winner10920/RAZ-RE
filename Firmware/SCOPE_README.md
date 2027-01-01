# Single-Channel Digital Storage Oscilloscope (`XD0011` / N32G031K8)

Standalone, zero-floating-point **Single-Channel Digital Storage Oscilloscope** for the **`XD0011`** PCB (`N32G031K8` 48 MHz Cortex-M0, 64 KB Flash, 8 KB SRAM, `128 × 160` NV3029/ST7735S TFT).

Source files:
- Configuration & public API: [oscilloscope.h](keil-mdk/inc/oscilloscope.h)
- `TIM1`-paced ADC capture, trigger/measurement engine & differential TFT renderer: [oscilloscope.c](keil-mdk/src/oscilloscope.c)
- Entry gesture (`2×` 2-second holds), controls & battery-safety integration: [main.c](keil-mdk/src/main.c)

---

## 1. Simulated `128 × 160` TFT Screen Preview

<p align="center">
  <img src="images/sim/screen_scope.png" alt="Oscilloscope Mode Simulation" width="240" />
  <br />
  <sub><em>Simulated triggered <code>1.00 kHz</code>, <code>2.40 Vpp</code> sine wave on <code>PA0</code> (<code>800 us/div</code>, <code>3.2 ms</code> full span) rendered directly from <code>oscilloscope.c</code> via <a href="../Tools/screen_sim/README.md"><code>Tools/screen_sim/simulate_screens.py</code></a>.</em></sub>
</p>

---

## 2. Architecture & Calibrated Timebases (`48 MHz` `TIM1`)

The oscilloscope captures a **256-sample block** (`2×` screen width) using exact integer divisors of `48 MHz` on idle `TIM1` (while `TV1`/`TV2` MOSFETs are forced OFF), locks an auto-midpoint rising or falling edge trigger inside `samples[0..127]`, and renders the aligned 128-point trace with connected vertical line segments and differential column erase/graticule restoration.

| Range | Header (`/div`) | Full Span (4 div) | Sample Rate (`Fs`) | `TIM1` `PSC` / `ARR` | `fADC` | Sample Time |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| 0 | `80us` | `320 µs` | `400,000 Hz` | `0` / `119` | `16 MHz` | `6.5` cyc |
| 1 | `160us` | `640 µs` | `200,000 Hz` | `0` / `239` | `16 MHz` | `14.5` cyc |
| 2 | `320us` | `1.28 ms` | `100,000 Hz` | `0` / `479` | `16 MHz` | `29.5` cyc |
| 3 *(default)* | **`800us`** | **`3.20 ms`** | **`40,000 Hz`** | `0` / `1199` | `12 MHz` | `42.5` cyc |
| 4 | `1.6ms` | `6.40 ms` | `20,000 Hz` | `0` / `2399` | `12 MHz` | `56.5` cyc |
| 5 | `3.2ms` | `12.8 ms` | `10,000 Hz` | `0` / `4799` | `8 MHz` | `88.5` cyc |
| 6 | `6.4ms` | `25.6 ms` | `5,000 Hz` | `0` / `9599` | `8 MHz` | `120.5` cyc |
| 7 | `16ms` | `64.0 ms` | `2,000 Hz` | `0` / `23999` | `8 MHz` | `120.5` cyc |

### Measurements & Input Pins
- **Live Readouts (`y = 11`):** Peak-to-peak amplitude `Vpp` (automatically scaled `2×` on onboard 1:1 divider pins `PA1`, `PA2`, `PB2` using live `VDD`) and sub-sample-interpolated frequency `F` (`Hz`/`kHz`), plus trigger edge symbol (`^` rising / `v` falling).
- **Trigger Status (`TRG` / `AUTO` / `HOLD`):** Auto-midpoint threshold with 12.5% hysteresis band and a yellow left-edge level marker (`x = 0..2`).
- **Runtime Pin Cycling (`2x` click):** Safely cycles **`PA0` → `PA1` → `PA2` → `PA3` → `PA4` → `PB2`**, automatically masking/restoring `EXTI3` (`PA3`), following Errata 4.1 (`PA4` driven LOW before `ANALOG` and restored to `OUTPUT_PP LOW`), and keeping `PA12` HIGH on `PB2`.
- **Signal Conditioning:** N32G031 ADC pins accept unipolar `0 V` to `VDDA` (`~3.0 V`; `~6.0 V` on 1:1 divider pads `PA1`/`PA2`). AC-couple and bias bipolar signals to `VDD/2` (`~1.5 V`) as shown in [FFT_README.md](FFT_README.md).

---

## 3. On-Device Controls

- **Enter Oscilloscope Mode:** **`2×` consecutive 2-second holds** (`2–7 s` each) from the Main Dashboard, then release and wait `2.5 s` (`2:OSC (3:FFT 4:TDR)` prompt; `3×` = FFT, `4×` = TDR).
- **`1x` short click:** Cycle Timebase (`80 us/div` .. `16 ms/div`).
- **`2x` short click:** Cycle Analog Input Pin (`PA0` → `PA1` → `PA2` → `PA3` → `PA4` → `PB2`).
- **`3x` short click:** Exit Oscilloscope cleanly back to Main Dashboard.
- **`4x` short click:** Toggle Trigger Slope (`^` Rising ↔ `v` Falling).
- **Long press (`0.5–5 s`):** Toggle **`HOLD`** (freeze / unfreeze waveform).
- **Hold 7 seconds:** Cleanly exits Oscilloscope and toggles SWD ↔ USART1 Terminal.

---

## 4. Memory Footprint & Verification Tests

Reuses the existing 1,024-byte global `buffer[]` (`samples[256]` = 512 B, `prev_y0[128]` = 128 B, `prev_y1[128]` = 128 B):
- **`oscilloscope.o` footprint:** `4,004 B` Code + `425 B` RO-data + **`11 B` static SRAM** (`2 B` RW + `9 B` ZI)
- **Full firmware totals (AC6 / MicroLIB):** `56,252 B` (`54.93 KB / 64 KB`) Flash, `5,520 B` (`5.39 KB / 8 KB`) SRAM (incl. 3 KB stack), **`1,208 B`** max stack depth.

Run the host oscilloscope trigger/Vpp/frequency math tests and pixel-accurate screen-layout assertions:

```bash
# Requires host gcc + shared Python venv (see Firmware/README.md)
source .venv/bin/activate
python3 Tools/flash_tools/test_scope_math.py
python3 Tools/screen_sim/test_simulator.py
```
