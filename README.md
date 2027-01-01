# RAZ-RE — Nations N32G031K8 Disposable Vape Reverse Engineering & Custom Firmware

Reverse-engineering documentation, custom bare-metal C firmware, wireless SWD/UART programmer, and asset tools for **RAZ / KRAZE** LCD disposable vape PCBs built around the **Nations Tech N32G031K8** ARM Cortex-M0 microcontroller—primarily targeting the **`XD0011` (`128×160` TFT + 4 MB SPI Flash)** hardware platform, while retaining upstream research for legacy **`XD0007`** and related variants.

> Credit to the upstream `RAZ-RE` project and [`ginbot86/ColorLCDVape-RE`](https://github.com/ginbot86/ColorLCDVape-RE) for the initial `XD0007` hardware analysis and flash maps.

---

## Safety Disclaimers

* **Unprotected Li-Ion Cells:** Disposable vapes generally use bare Li-ion cells without protection circuitry. Shorting battery terminals or driving faulty MOSFET outputs can cause fire or injury.
* **Board Revision Incompatibilities:** Pinouts differ across PCB revisions (`XD0007`, `XD0011`, `XD0022`, `BD0027`, etc.). **Flashing firmware built for one revision onto another can permanently damage hardware or fire a coil unintentionally.** Always verify PCB silkscreen and pinout before flashing.
* **Nicotine Residue:** E-liquid contains high-concentration nicotine that absorbs through skin. Wear gloves until the PCB is thoroughly cleaned.

---

## Hardware Platform (N32G031K8 MCU + RAZ Board)

| Subsystem | `XD0011` (Primary Custom FW Target) | `XD0007` (Legacy Upstream) |
| :--- | :--- | :--- |
| **MCU** | Nations Tech **N32G031K8** (48 MHz Cortex-M0, 64 KB Flash, 8 KB SRAM, QFN32) | Same (`N32G031K8Q7-1`) |
| **Display** | **128 × 160** RGB565 IPS TFT (NV3029 / ST7735S-compatible) on `SPI1` (`PB3`/`PB5`, `PA15` CS, `PB6` RST, `PB7` DC) | 0.96" **80 × 160** ST7735 TFT |
| **External Flash** | **4 MB (32 Mbit)** SPI NOR Flash on `SPI2` (`PA8` CS, `PA9` SCK, `PA10` MISO, `PA11` MOSI) | **1 MB (8 Mbit)** `GT25Q80A` SPI NOR Flash |
| **Backlight** | Active-LOW 20 kHz PWM on `PA6` (`TIM3_CH1`) | Active-LOW backlight |
| **Power Outputs** | Dual high-side MOSFETs on `PA5` (`TV1`, `TIM8_CH1`) & `PB8` (`TV2`, `TIM1_CH3`) with 1:1 sense dividers (`PA1`, `PA2`) | Single/coil MOSFET drive |
| **Power / Charger** | 3.0 V LDO, LP4086/LP4068 Li-ion charger (`PB0` `ISET`, `PB1` `CHRG`), switched LCD+Flash rail (`PB4`), battery divider enable (`PA12`) + ADC (`PB2`) | LP4068 (~550 mA), LDO |
| **Airflow Sensor** | Directional differential-pressure switch on `PA3` (`MIC`, active-HIGH, `EXTI3`) | Electret/DP airflow sensor |
| **Host Interface** | USB-C `CC1`/`CC2` wired to **`PA13` (`SWDIO`/`USART1_RX`)** & **`PA14` (`SWCLK`/`USART1_TX`)** with 5.1 kΩ pulldowns | Exposed SWD pads |

For the complete verified `XD0011` pinout, peripheral allocation, and N32G031 register tables, see [Firmware/README.md](Firmware/README.md) and [Firmware/flash_registers.md](Firmware/flash_registers.md).

---

## Custom Firmware (`Firmware/`)

The custom bare-metal C firmware (`Firmware/keil-mdk/`) turns an **`XD0011`** PCB into a standalone battery-powered device with a **phone-style Home Screen app launcher**, Diagnostics telemetry monitor, RTC clock, **3-instrument bench suite (Oscilloscope, Q15 FFT Spectrum Analyzer, and 48 MHz ETS TDR)**, SPI Flash media gallery, serial terminal/RPC node (`!GPIO`, `!FFT`, `!HOME`), dual-channel MOSFET PWM controller, and **Snake game with 8×8 sprites & persistent Top-5 high scores** (`55.04 KB / 64 KB` Flash `-Oz`, `5.51 KB / 8 KB` SRAM, `1,240 B` max stack):

<p align="center">
  <img src="Firmware/images/sim/screen_overview.png" alt="Simulated XD0011 Firmware Mode Screens" width="840" />
  <br />
  <sub><em>Pixel-accurate 128×160 TFT mode screens rendered directly from the firmware C source via <a href="Tools/screen_sim/README.md"><code>Tools/screen_sim/simulate_screens.py</code></a>.</em></sub>
</p>

| Home Screen (Default Boot) | Oscilloscope (`OSC`) | Q15 FFT Analyzer (`FFT`) | TDR Reflectometer (`TDR`) | Snake (`SNK`) |
| :---: | :---: | :---: | :---: | :---: |
| <img src="Firmware/images/sim/screen_home.png" alt="Home Screen" width="160" /> | <img src="Firmware/images/sim/screen_scope.png" alt="Oscilloscope Mode" width="160" /> | <img src="Firmware/images/sim/screen_fft.png" alt="FFT Spectrum Analyzer" width="160" /> | <img src="Firmware/images/sim/screen_tdr.png" alt="TDR Mode" width="160" /> | <img src="Firmware/images/sim/screen_snake.png" alt="Snake Game" width="160" /> |
| [Firmware/README.md](Firmware/README.md) | [Firmware/SCOPE_README.md](Firmware/SCOPE_README.md) | [Firmware/FFT_README.md](Firmware/FFT_README.md) | [Firmware/TDR_README.md](Firmware/TDR_README.md) | [Firmware/README.md](Firmware/README.md) |

* **Phone-Style Home Screen Launcher ([Firmware/README.md](Firmware/README.md)):** Default boot and wake screen with a live top status bar (`SWD`/`2W`/`1W`/`A13`/`A14` + `AU` indicator, RTC `HH:MM`, color-coded battery `%` + charging icon), optional SPI Flash wallpaper (`HOME BG`), selected-app title pill, and a 2×4 icon grid (**Diagnostics, Gallery, FFT, Oscilloscope, TDR, UART, Settings, Snake**). Navigate with `1x` Next / instant `2x` Previous (`250 ms` window, `max=2`) and launch with a `1.0 s` hold (with live bottom progress bar); a global `7 s` hold from any screen jumps straight to UART Mode (`1x` short press exits UART back to SWD/Diagnostics).
* **Single-Channel Oscilloscope ([Firmware/SCOPE_README.md](Firmware/SCOPE_README.md)):** Launch from Home Screen (`1x` timebase `80 µs/div`–`16 ms/div` up to `400 kSPS`, `2x` pin `PA0`–`PB2`, `3x` exit to Home, `4x` trigger edge `^`/`v`, `Long` `HOLD`). Auto-midpoint trigger with live `Vpp` and frequency readouts, reusing the shared 1 KB `buffer[]`.
* **Q15 Fixed-Point FFT Spectrum Analyzer ([Firmware/FFT_README.md](Firmware/FFT_README.md)):** Launch from Home Screen (`1x` span `1 kHz`–`200 kHz`, `2x` runtime input pin `PA0`–`PB2` or PGA gain, `3x` exit to Home) or query remotely via Serial RPC **`!FFT [pin] [range]`**. CMSIS-DSP-free 256-point real-packed Q15 FFT (128 bins = 1 px/bin) with Hann-weighted DC removal, EMA + adaptive noise-floor gating, parabolic `P1`/`P2` peak readouts, and differential bar + peak-hold rendering.
* **48 MHz Equivalent-Time Sampling TDR ([Firmware/TDR_README.md](Firmware/TDR_README.md)):** Launch from Home Screen (`1x` distance range `115 m`–`989 m` @ `VF=0.66`, `2x` `VF` `0.66`–`0.85`, `3x` exit to Home, `4x` `COIL` `TV2→TV1` ↔ `FAST` `PA4→PA0`, `Long` `ZERO` calibration). Hardware `TIM1_CH3` + `TIM1_CH1→ADC` zero-jitter `20.83 ns` ETS stepping (`13.3%` safety-capped duty), instant button-interruptible sweeps, live cyan scan-progress bar + header spinner, and `OPEN`/`SHRT`/`MTCH` fault localization in meters & feet.
* **Snake Game & Persistent Top-5 High Scores (`snake.c`):** Launch from Home Screen (`1x` turn Left, instant `2x` turn Right via `max=2` + `180 ms` window + 2-deep FIFO turn queue for rapid 1-cell U-turns, `350→215 ms/step` pace, `3 s` hold exit to Home). Features 8×8 directional head (eyes + flickering red tongue), scaly body, tapered tail, and red apple (stem + leaf + highlight) sprites, reuses `buffer[]` for zero extra grid SRAM, and persists Top-5 high scores with abbreviated RTC date/time (`0x3FF800` `"SNK1"`, preserved alongside `SET1`).
* **Diagnostics Telemetry & Hardware RTC:** Launch from Home Screen (`5x` returns to Home, `10x` opens Settings). Smoothed ratiometric `VDD`, `VBAT`, `%`, `PA0`, `TV1`/`TV2` sense, and die temperature readings (`18`-sample trimmed mean against internal `1.20 V` `VREFINT`), plus an LSI-clocked hardware RTC that keeps time across `STOP` sleep and syncs live over SWD (`"RTCSYNC!"` SRAM mailbox) or Serial (`!TIME`).
* **Two-Page Persistent Settings (`0x3FF000`):** Page 1 (12 settings + `PAGE 2 >`) controls brightness, unified `MAIN` / `GAL` / `SER` sleep timers (`10–60 s` or **`∞` Never**), 1-Wire/2-Wire serial boot options, `TV1`/`TV2` **`OFF` / `AUTO` (MIC-triggered) / `ON!`** modes, PWM duty/frequency, `PA4`, and charger pause; Page 2 controls **`HOME BG`** (SPI Flash wallpaper) and **`PAD GPIO`** (`PC14`/`PC15` Serial RPC `!GPIO` enable).
* **SPI Flash Gallery Mode:** Streams custom RGB565 stills and animations from external 4 MB SPI Flash (`GRAZ` TOC at `0x3FE000`, with stock fallback) over 3-channel DMA.
* **2-Wire & 1-Wire Serial Terminal / `!` RPC:** DMA-backed `USART1` on USB-C `CC1`/`CC2` (`PA13`/`PA14`) supporting plain-text TFT terminal output plus `!PING`, `!STAT`, `!TIME`, `!BL`, `!PWM`, `!IMG`, `!TXT`, `!RECT`, `!HOME`, `!MAIN`, `!GALLERY`, `!GPIO`, `!FFT`, `!BOOT`, and `!SWD`.
* **SPI-Staged Serial Self-Updater:** Reflash the internal 64 KB MCU Flash over any 3.3 V USB-TTL adapter (`57600 8N1`, 512 B CRC16 frames, full SPI CRC32 + vector verification, and a build-audited 344 B SRAM copier) without needing an SWD probe.
* **Unified Sleep Policy & Battery Protection:** `MAIN SLP` applies to Home Screen and all apps except Gallery (`GAL SLP`) and UART (`SER SLP`), while zero-backfeed `STOP` sleep cuts `PB4`/`PA12` and enforces Tier 1 (`≤ 5%` low-battery saver) and Tier 2 (`< 3.10 V` critical cutoff) protection across every screen.

### Quick Start: Fresh Ubuntu/Debian Build Environment

Verified from scratch on **`x86_64` Ubuntu 22.04/24.04 & Debian 12+**:

```bash
# 1. System packages (cmake + host gcc for math/simulator tests + Python venv)
sudo apt-get update && sudo apt-get install -y \
  git curl ca-certificates unzip xz-utils tar cmake gcc libc6-dev \
  python3 python3-venv python3-pip

# 2. Install CMSIS-Toolbox, Arm Compiler 6, and Ninja from vcpkg-configuration.json
. <(curl -sSL https://aka.ms/vcpkg-init.sh)
. ~/.vcpkg/vcpkg-init
vcpkg-shell activate

# 3. Activate free non-commercial Keil MDK Community license (one-time)
armlm activate -product KEMDK-COM0 -server https://mdk-preview.keil.arm.com

# 4. Build firmware (auto-downloads NSING::N32G031_DFP@1.0.5 & audits SRAM copier)
bash Firmware/build.sh

# 5. Create host Python venv for flashing, math tests, and screen simulation
python3 -m venv .venv && source .venv/bin/activate
pip install -r Tools/requirements.txt

# 6. Flash over 3.3 V USB-TTL Serial (enter Serial Flash Mode via Settings 10x click or !BOOT)
python3 Tools/flash_tools/serial_flash.py /dev/ttyACM0 \
  Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/ReFlasher.bin --baud 57600
```

See [Firmware/README.md](Firmware/README.md#development-environment-setup-fresh-ubuntu--debian) for full setup details and troubleshooting, [Tools/README.md](Tools/README.md) for host tool dependencies, and [Tools/esp32/README.md](Tools/esp32/README.md) for ESPHome / OpenOCD setup.

---

## ESP32-C6 Wi-Fi SWD Programmer (`Tools/esp32/`)

A companion **ESPHome** firmware for a **Seeed Studio XIAO ESP32-C6** (wired via two `100 Ω` series resistors to USB-C `CC1`/`CC2`) that acts as an all-in-one wireless debugger, SPI Flash programmer, UART bridge, and Home Assistant node:

* **Web Interfaces (Port `8080`, unified 4-page top nav bar across `/`, `/studio`, `/optics`, `/settings`):**
  * **`/`** — Internal 64 KB MCU flash/dump, 8 KB SRAM dump, safe **Legacy GPIO SWD + Legacy 156B SRAM loader** defaults with live runtime toggles for experimental **Dedicated GPIO SWD** (`500 kHz`–`8 MHz`) and **Fast Ping-Pong v2 SRAM loader** (48 MHz PLL + 12 MHz `SPI2` + safe `0xD8` 64 KB block erase), plus `Probe SWD` (`/api/swd_probe`) ACK/parity diagnostics.
  * **`/studio`** — Visual asset browser, PNG exporter, direct-slot RMW patcher, and custom `GRAZ` Gallery playlist builder with native MP4/WebM FPS detection, FPS-driven frame/delay calculation, and cached RGB565 live video preview.
  * **`/optics`** — SLM Optics & Hologram Lab (Gerchberg-Saxton CGH + diffraction gratings with live far-field simulation and ~1.5 s direct flash).
  * **`/settings`** — Bridge mode switcher (`SWD` / `Normal Serial` / `1-Wire CC1` / `1-Wire CC2`), `0x3FF000` `SET1` editor, one-click RTC sync, and local serial console.
* **Debug & Automation Interfaces:** OpenOCD `remote_bitbang` on TCP **`3335`**, high-speed binary SWD RPC on TCP **`3336`** (`myFlasherC6.py`), REST JSON APIs, and Home Assistant `Bridge Mode` / `send_serial` / `esphome.raz_serial_rx` integration.

See [Tools/esp32/README.md](Tools/esp32/README.md) for wiring, ESPHome setup, API reference, and SRAM loader disassembly.

---

## Host Tools & Repository Map

| Directory | Contents | Documentation |
| :--- | :--- | :--- |
| **`Firmware/`** | Custom `XD0011` bare-metal C firmware (`keil-mdk/`), portable `build.sh`, OpenOCD configs, N32G031 vendor SDK & datasheets (`Libraries/`), register map | [Firmware/README.md](Firmware/README.md), [SCOPE_README.md](Firmware/SCOPE_README.md), [FFT_README.md](Firmware/FFT_README.md), [TDR_README.md](Firmware/TDR_README.md), [flash_registers.md](Firmware/flash_registers.md) |
| **`Tools/esp32/`** | ESP32-C6 ESPHome Wi-Fi SWD bridge, embedded Web UIs (`/`, `/studio`, `/optics`, `/settings`), OpenOCD Wi-Fi config | [Tools/esp32/README.md](Tools/esp32/README.md) |
| **`Tools/`** | Host-side Python/JS/shell utilities: `screen_sim/` (source-driven TFT screen simulator & layout tests), `flash_tools/` (`serial_flash.py`, `verify_sram_copier.py`, `test_scope_math.py`, `test_fft_math.py`, `test_tdr_math.py`, `myFlasherC6.py`), `gemini_image_tool/` (`flash_asset_tool.py`, `make_hologram.py`), `image_tools/`, `image_extraction/`, `FFT/`, `bfv.parser/`, `jlink_cmds/`, `gdb/`, `hex/` | [Tools/README.md](Tools/README.md), [screen_sim/README.md](Tools/screen_sim/README.md) |
| **`Variants/`** | Stock MCU/SRAM/SPI Flash dumps, PCB photos, LCD init tables, and RE notes for `XD0011` (10+ flavors), `XD0007`, `XD0022`, `BD0027`, `BD0053`, and `XL947` | [Variants/README.md](Variants/README.md), [Variants/XD0011/README.md](Variants/XD0011/README.md) |
| **`Flash/`** | Legacy `XD0007` 1 MB SPI Flash dumps, extracted BMPs, and original `XD0007` `reflasher.py` utility | [Flash/README.md](Flash/README.md) |
