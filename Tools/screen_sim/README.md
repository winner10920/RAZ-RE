# Source-Driven TFT Screen Simulator (`Tools/screen_sim/`)

Pixel-accurate **`128 × 160` RGB565 NV3029** screen simulator for the **`XD0011`** custom firmware.

Rather than re-implementing screens by hand in Python, `simulate_screens.py` **compiles and executes the actual bare-metal C firmware sources** (`main.c`, `settings.c`, `oscilloscope.c`, `fft_analyzer.c`, `tdr.c`, `gallery.c`, `serial_rpc.c`, `serial_boot.c`, and `nv3029.c`) directly on your host via `gcc -shared` + `ctypes` against a lightweight N32G031 HAL mock and virtual NV3029 framebuffer (`sim_c/`).

Any edit to firmware C code—font glyphs (`font5x8`), RGB565 colors, coordinates, strings, settings rows, Q15 FFT math/scaling, terminal layout, or progress bars—is automatically detected (SHA-256 cache), rebuilt in `< 0.5 s`, and reflected pixel-for-pixel in the rendered PNGs.

---

## Requirements

* `gcc` + `libc6-dev` (C11 host compiler: `sudo apt-get install -y gcc libc6-dev`)
* Python 3 with `Pillow` and `numpy` via the shared repository `venv`:
  ```bash
  python3 -m venv .venv && source .venv/bin/activate
  pip install -r Tools/requirements.txt
  ```

---

## Quick Usage

```bash
# Generate the 6 primary mode PNGs + 3x2 overview grid into Firmware/images/sim/
python3 Tools/screen_sim/simulate_screens.py --out-dir Firmware/images/sim --scale 3 --bezel

# Render every supported screen mode (13 individual screens + overview grid)
python3 Tools/screen_sim/simulate_screens.py --modes all --out-dir /tmp/raz_screens --scale 3 --bezel

# Preview a specific edit to settings.c or main.c quickly at native 128x160 or 4x scale
python3 Tools/screen_sim/simulate_screens.py --modes dashboard settings --scale 4 --out-dir /tmp/preview

# Test custom FFT spans, synthetic tones, input pins, or PGA mode (compile-time flags)
python3 Tools/screen_sim/simulate_screens.py --modes fft --fft-range 5 \
  --fft-tones "12000:0.8,31500:0.35" --out-dir /tmp/fft_50k

python3 Tools/screen_sim/simulate_screens.py --modes fft --fft-pga --fft-pin PA1 \
  --out-dir /tmp/fft_pga

# Use a specific 4 MB SPI Flash dump for Gallery Mode
python3 Tools/screen_sim/simulate_screens.py --modes gallery gallery_boost \
  --flash-bin Variants/XD0011/Flavors/frozen_dragonfruit_lemon/raz_spiflash_856016_4096KB.bin
```

---

## Supported Screen Modes (`--modes`)

| Mode | Firmware Source | Description |
| :--- | :--- | :--- |
| `home` | `homescreen.c` | Phone-style Home Screen with top status bar, SPI Flash wallpaper, title pill, 2×4 app grid, and footer |
| `home_dark` | `homescreen.c` | Home Screen with `HOME BG = OFF` dark background, charging indicator, and live `1.0 s` hold progress bar |
| `dashboard` | `main.c` | Diagnostics live telemetry app (`BAT`, `VDD`, `PA0`, `TV1`/`TV2`, `TMP`, `LCD ID`, `BTN`, `SWD`, `ACT`, `CLK`, RTC, `MIC`, sleep countdown) |
| `dashboard_charging` | `main.c` | Diagnostics screen while charging (green `CHRG` and green `--` countdown) |
| `low_batt` | `main.c` | Tier 2 critical battery cutoff warning (`LOW BATT! / PLUG IN USB`) |
| `uart_mode` | `main.c` | 7-second hold `UART MODE` transition banner |
| `settings` | `settings.c` | Settings Page 1 (`SETTINGS 1/2`, custom `∞` glyph, `TV1 AUTO`, `PAGE 2 >`) |
| `settings_p2` | `settings.c` | Settings Page 2 (`SETTINGS 2/2`, `HOME BG`, `PAD GPIO`, `< PAGE 1`, `SAVE&EXIT`) |
| `snake` | `snake.c` | Active Snake gameplay (`15×16` grid, header `SC`/`HI`, wall border, 8×8 directional head/scaly body/tapered tail + apple sprites) |
| `snake_gameover` | `snake.c` | Snake Game Over screen with persistent Top-5 High Scores & abbreviated RTC date/time |
| `scope` | `oscilloscope.c` | Triggered `1.00 kHz` sine waveform on `PA0` (`800us/div`, `TRG` badge, `Vpp`/`Freq`, graticule) |
| `scope_hold` | `oscilloscope.c` | Frozen oscilloscope trace (`HOLD` yellow badge) |
| `fft` | `fft_analyzer.c` | Live 256-point Q15 fixed-point FFT spectrum analyzer (`1 kHz` square wave odd harmonics, `P1`/`P2`, yellow caret, G/Y/R bars, peak-hold caps) |
| `fft_pin` | `fft_analyzer.c` | Runtime `2x` pin-cycled FFT view (`PA1 1x`) |
| `tdr` | `tdr.c` | 48 MHz ETS TDR open-cable reflection (`OPEN 42.5m 139ft`, `COIL .66 Z`, cyan `t0` tick, 50% line, yellow fault marker) |
| `tdr_shrt` | `tdr.c` | 2× zoom TDR shorted-cable reflection (`SHRT 18.2m 60ft`, red fault marker, orange trace) |
| `tdr_mtch` | `tdr.c` | Terminated matched-load TDR trace (`MATCHED / NO FLT`) |
| `tdr_fast` | `tdr.c` | `FAST` push-pull (`PA4` → `PA0`) TDR trace |
| `gallery` | `gallery.c` | SPI Flash Gallery Mode (`NORMAL Mode` still streamed via `LCD_StreamFromFlash`) |
| `gallery_boost` | `gallery.c` | SPI Flash Gallery Mode (`BOOST Mode` still) |
| `serial_terminal` | `serial_rpc.c` | 21×20 auto-scrolling TFT terminal + `!COLOR` / `!RECT` / `!TXT` RPC demo |
| `serial_boot` | `serial_boot.c` | SPI-staged Serial Self-Updater actively staging CRC16 frames (`65%` progress bar) |
| `serial_boot_wait` | `serial_boot.c` | Serial Flash Mode waiting for host with `AUTO-RESET IN 60s` countdown |
| `overview` | *(composite)* | Labeled 4×2 showcase grid of all 8 primary firmware modes |

---

## Automated Verification Suite

```bash
python3 Tools/screen_sim/test_simulator.py
```

The test suite verifies pixel-level RGB565 accuracy across all modes, validates Q15 FFT bin & caret placement on a pure calibrated sine wave, tests compile-time flag overrides (`FFT_USE_PGA=1`, `FFT_INPUT_PIN_SELECT`), checks `!` RPC responses, and runs an end-to-end **live source-modification test** (modifying a color in a temporary copy of `settings.c` and confirming the rendered header bar updates accordingly).
