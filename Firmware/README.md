# RAZ-RE Custom Firmware (`XD0011` Board Variant)

Custom bare-metal C firmware for repurposing the **`XD0011` / `XD0011V5`** disposable vape PCB as a compact, battery-powered display, telemetry monitor, RTC clock, media gallery, serial RPC terminal, and dual-MOSFET PWM controller—supporting both a **SPI-staged serial self-updater** (works with any 3.3 V USB-TTL adapter) and a wireless **ESP32-C6 Wi-Fi SWD Programmer & Web Studio**.

---

## Hardware Target (`XD0011` Variant)

| Subsystem | Specification |
| :--- | :--- |
| **MCU** | Nations Tech **N32G031K8** (ARM Cortex-M0 @ 48 MHz PLL from HSI, 64 KB Flash, 8 KB SRAM) |
| **External Flash** | **4 MB (32 Mbit)** SPI NOR Flash on `SPI2` (e.g., JEDEC `0xC46016` / `0x856016` / W25Q / GD25Q / Puya variants) |
| **Display** | **128 × 160** RGB565 IPS TFT (NV3029 / ST7735S-compatible; observed ID `333025-C00000`) on `SPI1` |
| **Backlight** | Active-LOW PWM on `PA6` (`TIM3_CH1`, 20 kHz, PWM Mode 2) |
| **Power Outputs** | Dual high-side MOSFETs on `PA5` (`TV1`) and `PB8` (`TV2`) (~25 mΩ $R_{DS(\text{on})}$) with 1:1 sense dividers (`PA1`, `PA2`) |
| **Power / Charging** | 3.0 V system LDO (`VDD`), LP4086/LP4068 Li-ion charger (`PB0` `ISET`, `PB1` `CHRG`), switched LCD+Flash rail (`PB4`), switched battery-sense divider enable (`PA12` `BATT_DIV_EN`) |
| **Airflow / Pressure** | Directional capacitive differential-pressure switch on `PA3` (`MIC`, active-HIGH, `EXTI3`) |
| **RTC** | Internal hardware RTC clocked from 30 kHz LSI (`99` / `299` prescalers = 1 Hz), stays running through `STOP` mode |
| **Host Interface** | Shared SWD (`AF0`) / `USART1` (`AF4`, 115200 8N1) on `PA13`/`PA14` (USB-C `CC1`/`CC2` with onboard 5.1 kΩ pulldowns) |

---

## Current Feature Status

| Home Screen (`homescreen.c`) | Diagnostics (`main.c`) | Oscilloscope (`oscilloscope.c`) | Q15 FFT (`fft_analyzer.c`) |
| :---: | :---: | :---: | :---: |
| <img src="images/sim/screen_home.png" alt="Phone-Style Home Screen" width="185" /> | <img src="images/sim/screen_dashboard.png" alt="Diagnostics Telemetry Screen" width="185" /> | <img src="images/sim/screen_scope.png" alt="Oscilloscope Mode Simulation" width="185" /> | <img src="images/sim/screen_fft.png" alt="Q15 FFT Analyzer Simulation" width="185" /> |

| TDR Reflectometer (`tdr.c`) | Settings Page 1 (`settings.c`) | Settings Page 2 (`settings.c`) | Snake (`snake.c`) |
| :---: | :---: | :---: | :---: |
| <img src="images/sim/screen_tdr.png" alt="TDR Mode Simulation" width="185" /> | <img src="images/sim/screen_settings.png" alt="Settings Page 1" width="185" /> | <img src="images/sim/screen_settings_p2.png" alt="Settings Page 2" width="185" /> | <img src="images/sim/screen_snake.png" alt="Snake Game" width="185" /> |

<sub><em>All UI screenshots are rendered directly from the C firmware source using <a href="../Tools/screen_sim/README.md"><code>Tools/screen_sim/simulate_screens.py</code></a>.</em></sub>

* **Phone-Style Home Screen Launcher (`homescreen.c`)**
  * Default boot and wake screen featuring a solid dark top status bar (`SWD`/`2W`/`1W`/`A13`/`A14` link badge + `AU` MIC-auto badge, RTC `HH:MM`, color-coded battery `%` + mini battery/charging icon refreshed at ~1 Hz), selected-app title pill, 2×4 monochrome-bitmap icon grid (**DIAG, GAL, FFT, OSC, TDR, UART, SET, SNK**), and bottom navigation bar (`1:Nxt 2:Prv 1s:Go`) with a live 2 px `1.0 s` hold-progress bar.
  * Configures `Button_SetMultiClickMax(2)` + a `250 ms` multi-click window while active so `2x` Previous fires instantaneously on the second release and `1x` Next feels snappy (restoring full `10x` / `500 ms` defaults on exit).
  * Supports SPI Flash wallpaper (`HOME BG` = `ON` default: streams first full-screen `GRAZ` TOC slot or stock background `0x000008`/`0x000000`, falling back cleanly to dark background if Flash is absent/erased) with incremental selection redraws (only old tile, new tile, and title pill redraw on `1x`/`2x` click).
* **Single-Channel Digital Storage Oscilloscope ([SCOPE_README.md](SCOPE_README.md), `oscilloscope.c`)**
  * Standalone triggered waveform viewer reusing the shared 1 KB `buffer[]` (`+11 B` static SRAM) with `TIM1`-paced exact integer divisors of 48 MHz across **8 calibrated timebases (`80 µs/div`–`16 ms/div`, up to `400 kSPS`)**, auto-midpoint rising/falling trigger (`TRG`/`AUTO`/`HOLD`), live `Vpp` (with automatic `2×` scaling on `PA1`/`PA2`/`PB2` dividers) & sub-sample frequency readouts, and runtime `2x` pin cycling (`PA0`–`PB2`). Launched from Home Screen (`OSC`); `3x` exits back to Home Screen. Host-verified via `Tools/flash_tools/test_scope_math.py`.
* **Q15 Fixed-Point FFT Spectrum Analyzer ([FFT_README.md](FFT_README.md), `fft_analyzer.c`)**
  * Standalone, CMSIS-DSP-free **256-point real-packed Q15 FFT** (128 bins = 1 px/bin across the `128×160` TFT) with Hann-weighted Q3 DC removal, block-floating-point pre-shift, periodic Q15 Hann window, lightweight EMA + adaptive lower-quartile noise reduction, parabolic sub-bin peak interpolation (`P1` + `P2`), and flicker-free differential column rendering + decaying peak-hold markers.
  * Reuses the existing 1 KB `buffer[]` workspace, uses pipelined `TIM1`-paced exact integer divisors of 48 MHz across **8 spans (`1 kHz`–`200 kHz` Nyquist)**, defaults to `PA0` direct ADC with **runtime `2x` pin cycling (`PA0`/`PA1`/`PA2`/`PA3`/`PA4`/`PB2`)**, and also exposes **`!FFT [pin] [range]`** one-shot capture over Serial RPC. Launched from Home Screen (`FFT`); `3x` exits back to Home Screen. Host-verified via `Tools/flash_tools/test_fft_math.py`.
* **48 MHz Equivalent-Time Sampling TDR ([TDR_README.md](TDR_README.md), `tdr.c`)**
  * Standalone cable fault locator reusing the shared 1 KB `buffer[]` (`trace[128]` + `baseline[128]`) with zero-jitter hardware `TIM1_CH3` (`PB8`/`TV2`) pulse launch + `TIM1_CH1` → `ADC_EXT_TRIGCONV_T1_CC1` triggering at exact `20.83 ns` (48 MHz) ETS steps (`13.3%` safety-capped duty cycle) plus selectable **`FAST` (`PA4` → `PA0`)** push-pull mode.
  * Features **instant button-interruptible sweeps** (polls `Button_Update()` every bin and immediately aborts & cuts pulses on input), a live **2 px cyan horizontal scan-progress bar + pulsing header spinner**, 4 distance/time ranges (`115 m`–`989 m` @ `VF=0.66`), 4 Velocity Factor presets (`0.66`/`0.70`/`0.78`/`0.85`), long-press `ZERO` calibration, and integer `OPEN`/`SHRT`/`MTCH` fault localization in meters & feet. Launched from Home Screen (`TDR`); `3x` exits back to Home Screen. Host-verified via `Tools/flash_tools/test_tdr_math.py`.
* **Snake Game & Persistent High Scores (`snake.c`)**
  * Classic `15×16` (`8×8` px cells) Snake game reusing `buffer[0..255]` for the snake ring buffer with **single-burst 8×8 pixel-art sprites** (directional 4-way head with eyes & flickering red tongue, rounded scaly body segments, tapered directional tail tip, and red apple with stem, leaf & highlight).
  * Uses `Button_SetMultiClickMax(2)` + `180 ms` click window (so `2x` Right fires instantaneously with zero timeout wait) plus a **2-deep FIFO turn queue** (pops at most 1 turn per movement tick) for effortless back-to-back 1-cell U-turns (`L+L`, `R+R`) and zigzags (`L+R`) without accidental 180° self-collisions, paired with a balanced `350 ms → 215 ms/step` pace (`-6 ms`/apple) and `3 s` hold exit to Home Screen.
  * Persists **Top-5 high scores with abbreviated RTC date/time** (`MM/DD HH:MM`) in `0x3FF800` (`"SNK1"`) via sector read-modify-write so `SET1` at `0x3FF000` is preserved.
* **Display, DMA Streaming & Gallery Mode (`nv3029.c`, `dma.c`, `gallery.c`)**
  * Fast polled 8-bit `SPI1` text rendering (`5×8` font) and non-overlapped **1 KB (`BUFFER_SIZE = 1024`)** chunked DMA streaming (`SPI2` Flash → SRAM → `SPI1` LCD).
  * SPI Flash **Gallery Mode** reads a custom Table of Contents (`GRAZ` TOC at `0x3FE000`) built by **RAZ Studio** or **SLM Optics Lab**, or falls back to stock 4 MB backgrounds and 42-frame animations.
* **Two-Page On-Device Settings & Persistence (`settings.c`)**
  * **Page 1** (rows 1–12 + `PAGE 2 >`) controls brightness, **`MAIN` / `GAL` / `SER` sleep timers** (`10–60 s` or **`∞` Never**), 1-Wire/2-Wire serial boot options, and 3-state **`OFF` / `AUTO` / `ON!`** MOSFET output control (`AUTO` persists across sleep/reboots and fires `TV1`/`TV2` while `PA3` `MIC` is HIGH).
  * **Page 2** controls **`HOME BG`** (`ON` default — SPI Flash wallpaper on Home Screen) and **`PAD GPIO`** (`OFF` default — enables `PC14` `FSLP` & `PC15` `VPSW` via Serial RPC `!GPIO` without affecting boot-time `PC15` LOW pause or `STOP` sleep low-leakage handling). Saved to `0x3FF000` (`SET1`, 18 B backward-compatible) via sector RMW preserving `0x3FF800` (`SNK1`).
* **SPI-Staged Serial Self-Updater (`serial_boot.c`, `serial_flash.py`, `verify_sram_copier.py`)**
  * Allows reflashing internal 64 KB MCU Flash over a standard 2-wire 3.3 V USB-TTL adapter—no SWD debugger required.
  * Stages images (15 KB – 64 KB) into SPI Flash (`0x3E0000 – 0x3EFFFF`) using 512 B CRC16 Request/ACK framing (`57600 8N1` default, 60 s auto-reset, `≥ 3.40 V` battery guard), verifies SPI readback **CRC32 + vector table**, then executes a build-audited **336-byte position-independent SRAM copier** (`sram_spi_to_flash_copier`) to flash `0x08000000` and reboot.
  * *SPI Flash layout note:* `0x3E0000–0x3EFFFF` leaves `0x3FE000` (`GRAZ` TOC) and `0x3FF000` (`SET1`) untouched, but overlaps the final 1–3 frames of stock `Boost_Puff_Anim` (up to `0x3FAA68` on `XD0011V5`) and stock `XD0011V9` theme icons (`0x3E4A68–0x3E5C68`).
* **Hardware RTC & Live Time Sync (`main.c`, `serial_rpc.c`)**
  * Displays live `YYYY-MM-DD HH:MM:SS` on the main dashboard and persists across soft resets and `STOP` sleep.
  * Uses `RTC_DelayCmd = DISABLE` (preventing `n32g031_rtc.c` from resetting `TIM6` or clashing with `LPTIM`) and enables shadow bypass after calendar writes so `STOP`-mode wakes never stall reads.
  * Settable via Serial (`!TIME`) or live over SWD via the 16-byte `"RTCSYNC!"` SRAM mailbox (`g_rtc_sync`) without halting or rebooting.
* **Smoothed Ratiometric Telemetry (`adc.c`, `voltage_monitor.c`)**
  * Uses N32G031 StdPeriph `ADC` (`0x40020800`) with hardware self-calibration, 239.5-cycle sampling, 2 channel-switch settling discards, and an **18-sample trimmed mean** (drops min/max, averages 16 samples across >10 cycles of the 20 kHz backlight PWM).
  * Measures `VDD` and `VBAT` ratiometrically against the internal `1.20 V` `VREFINT`, plus `PA0`, `TV1`/`TV2` sense taps, and internal die temperature.
* **Button Engine (`button.c`)**
  * Polled **`TIM6`** (1 ms timebase, no IRQ) + `EXTI7` (`PA7`) for debounced (`20 ms`) press duration, short/long/very-long holds, and multi-click sequences (1–10 clicks) with runtime `Button_SetMultiClickWindow()` and `Button_SetMultiClickMax()` (instant finalization on click #N for zero-latency `2x` taps in Home Screen & Snake) and zero `LPTIM`/`TIM1`/`TIM8` conflicts.
* **Independent Dual-MOSFET PWM (`mosfet_pwm.c`)**
  * `PA5` (`TIM8_CH1`, `AF3`) and `PB8` (`TIM1_CH3`, `AF5`) run at independent frequencies (`10 Hz–100 kHz`) and glitch-free `0–100%` duty cycles.
* **Multi-Mode Serial Terminal & `!` RPC Engine (`serial_rpc.c`)**
  * Dedicated `DMA_CH1` (circular RX) and `DMA_CH2` (TX) on `USART1` (`PA13`/`PA14`), isolated from LCD/Flash DMA (`DMA_CH3/4/5`).
  * Supports **2-Wire Normal Serial** (`PA13` RX / `PA14` TX) and **1-Wire Auto-Detect** on either USB-C CC line (`PA14` hardware `HDSEL` half-duplex or `PA13` DMA RX + cycle-accurate bit-bang TX).
  * Includes a boot-time SWD guard window (5 s for 2-Wire, 3 s for 1-Wire), `!SWD` release command, `!MAIN`/`!GALLERY`/`!BOOT` mode controls, and 7-second button toggle.
* **Zero-Backfeed Sleep, Battery Protection & Watchdog (`sleep_wake.c`, `iwdg.c`)**
  * Cuts the switched LCD+Flash rail (`PB4` HIGH/Hi-Z) and battery-sense divider (`PA12` LOW) and drives SPI/LCD/analog/spare pins LOW before entering **STOP mode** (or Headless SWD-Ready light sleep when SWD is connected).
  * When `MAIN SLP` or `GAL SLP` is set to **`∞` Never** (`0U`), `SleepWake_CheckTimeout()` stays disabled (dashboard displays cyan `--`), while battery safety overrides remain active:
  * **Tier 1 Low-Battery Saver (`≤ 5%`, exit `> 8%` or charging):** Disables manual & `AUTO` outputs, exits Gallery, dims backlight to `10%`, and overrides sleep timeout to `3 s`.
  * **Tier 2 Critical Cutoff (`< 3.10 V` unplugged):** Disables outputs, flashes `LOW BATT! / PLUG IN USB`, and forces `STOP` mode.
  * `LPTIM` (`EXTI23`) wakes every 10 s to feed the optional 20 s `IWDG` (with `DBG_CTRL.IWDGSTP` freeze during SWD halts; `ENABLE_IWDG` defaults to `0` in `main.c`).

---

## Program Flow

```text
Power-On / Reset
  │
  ▼
setup()
  ├─ Check PC15 (VPSW): if held LOW at boot, pause indefinitely for safe SWD recovery
  ├─ Enable LCD+Flash rail (PB4 LOW) & Batt Divider (PA12 HIGH); hold MOSFETs OFF
  ├─ VoltageMonitor_Init()  ──► ADC clocks, calibration, VREFINT, Temp sensor
  ├─ dma_init() / LCD_flash_dma_init() / sFLASH_Init() / LCD_init()
  ├─ PWM_Init(20 kHz, 50%) & MosfetPWM_Init() (TIM8 PA5 & TIM1 PB8 at 0%)
  ├─ Button_Init() (TIM6 1 ms polled tick) & SleepWake_Init(10 s)
  ├─ Settings_Init()        ──► Load SET1 from SPI Flash 0x3FF000 (brightness, timeouts, serial & TV AUTO flags)
  └─ rtcSetup()             ──► Start 30 kHz LSI RTC (99/299) if cold boot; enable shadow bypass
  │
  ▼
main()
  ├─ Verify SPI2 Flash JEDEC ID (up to 3 retries)
  ├─ Optional IWDG_Init(20000 ms) if ENABLE_IWDG == 1
  └─ Enter mainScreen() (mainran == 1)  [mainran == 3 runs LCD_animation()]
        │
        ▼
  mainScreen() non-blocking loop (boots directly into Phone-Style Home Screen):
   1. Feed IWDG, run Button_Update(), and service Settings_ServiceMicAuto(low_batt_mode):
        └─ Fires TV1/TV2 immediately while PA3 (MIC) is HIGH if set to AUTO (resets sleep timer)
   2. Service SerialRPC_ServiceOneWire() + BootGuard / Auto2Wire (3 s 1-Wire / 5 s 2-Wire SWD window):
        ├─ Debugger attached / PA7 held / SWD locked ──► Keep PA13/PA14 in AF0 (SWD)
        └─ Serial active ──► Poll SerialRPC_Poll(): plain text -> 21×20 TFT, '!' -> RPC (!GPIO, !FFT, !HOME, ...)
            └─ If !BOOT pending ──► Launch SerialBoot_Run(baud) (SPI-staged updater, 60 s timeout)
   3. Handle button input:
        ├─ 7 s hold on PA7 (ANY screen) ──► Jump to USART1 Terminal (release ignored; 1x click exits back to SWD/Diagnostics)
        ├─ Home Screen:  1x Next app, 2x Prev app (instant), 1.0 s hold Open selected app (DIAG, GAL, FFT, OSC, TDR, UART, SET, SNK)
        ├─ Diagnostics:  5x Return to Home Screen, 10x Open Settings
        ├─ Oscilloscope: 1x Timebase, 2x Pin (PA0..PB2), 3x Exit to Home, 4x Edge (^/v), Long -> HOLD
        ├─ FFT Analyzer: 1x Span (1k–200k), 2x Input Pin (PA0..PB2) / PGA Gain, 3x Exit to Home
        ├─ TDR Mode:     1x Range (2x..4t), 2x VF (.66–.85), 3x Exit to Home, 4x COIL/PA4, Long -> ZERO
        ├─ Gallery:      1x Next, 2x Pause/Resume, 3x Prev, Long -> Exit to Home
        ├─ Settings P1/2:Long -> Next row, 1x +/ON/Select, 2x -/OFF, 3x/VLong -> Save & Exit to Home, 10x -> Serial Flash
        └─ Snake Game:   1x Turn Left (or Play on Game Over), 2x Turn Right, 3 s hold -> Exit to Home
   4. Unified Sleep Policy (MAIN SLP for Home + all apps except Gallery=GAL SLP and UART=SER SLP; Tier 1/2 overrides):
        ├─ Shut off manual outputs (keeps TV AUTO armed) & exit active app cleanly
        ├─ Power down LCD, Flash rail (PB4 HIGH), Batt Divider (PA12 LOW), PC14/PC15 LOW, ADC, SPI1/2, PWM
        └─ Enter STOP Mode; on wake restore PAD GPIO if enabled, fire TV AUTO on MIC wake, & return to Home Screen
   5. Update active app (HomeScreen / Gallery / Settings / Oscilloscope / FFT / TDR / Snake)
   6. Every 150 ms (1500 ms during instrument modes, non-blocking TIM6 check):
        ├─ VoltageMonitor_UpdateReadings() & check g_rtc_sync ("RTCSYNC!") SRAM mailbox
        ├─ Enforce Tier 2 (< 3.10 V cutoff) & Tier 1 (≤ 5% low-battery saver) across all screens
        └─ If Diagnostics active (or !MAIN override): redraw live telemetry, RTC, & sleep countdown
```

---

## Verified Pinout (`XD0011`)

### GPIOA

| Pin | Mode / AF | Signal | Function / Notes |
| :--- | :--- | :--- | :--- |
| `PA0` | Analog (`ADC_CH_0`) | `PA0` | Spare analog input |
| `PA1` | Analog (`ADC_CH_1`) | `TV1_SENSE` | MOSFET 1 output sense (1:1 divider) |
| `PA2` | Analog (`ADC_CH_2`) | `TV2_SENSE` | MOSFET 2 output sense (1:1 divider) |
| `PA3` | Input (Pull-Down, `EXTI3`) | `MIC` | Directional suction/DP switch (active-HIGH, STOP wake & `AUTO` MOSFET trigger) |
| `PA4` | Output PP (LOW) | `GPIO_PA4` | Spare digital output (toggleable in Settings) |
| `PA5` | `AF3` (`TIM8_CH1`) | `TV1` | High-side MOSFET Ch 1 (active-HIGH PWM) |
| `PA6` | `AF2` (`TIM3_CH1`) | `LCD_BL` | LCD Backlight PWM (20 kHz, active-LOW) |
| `PA7` | Input (Pull-Up, `EXTI7`) | `BUTTON` | Tactile button (active-LOW, STOP wake) |
| `PA8` | Output PP (HIGH) | `FLASH_CS` | `SPI2` Flash chip select (active-LOW) |
| `PA9` | `AF0` (`SPI2_SCK`) | `FLASH_SCK` | `SPI2` Flash clock |
| `PA10` | `AF0` (`SPI2_MISO`) | `FLASH_MISO` | `SPI2` Flash MISO |
| `PA11` | `AF0` (`SPI2_MOSI`) | `FLASH_MOSI` | `SPI2` Flash MOSI |
| `PA12` | Output PP (HIGH) | `BATT_DIV_EN` | Active-HIGH enable for Q5 (`PB2` `BATT_V_DIV` resistor divider; driven LOW in STOP) |
| `PA13` | `AF0` → `AF4` | `SWDIO` / `USART1_RX` | SWD Data at boot → UART RX / 1-Wire CC1 (5.1 kΩ pulldown) |
| `PA14` | `AF0` (`EXTI14`) → `AF4` | `SWCLK` / `USART1_TX` | SWD Clock / STOP wake → UART TX / 1-Wire CC2 (5.1 kΩ pulldown) |
| `PA15` | Output PP (HIGH) | `LCD_CS` | `SPI1` LCD chip select (active-LOW) |

### GPIOB & GPIOC

| Pin | Mode / AF | Signal | Function / Notes |
| :--- | :--- | :--- | :--- |
| `PB0` | Output PP (LOW) | `LP4086_ISET` | Charger control (LOW = charge enabled, HIGH = pause for OCV) |
| `PB1` | Input (Pull-Up, `EXTI1`) | `LP4086_CHRG` | Charger status (active-LOW = charging) |
| `PB2` | Analog (`ADC_CH_10`) | `BATT_V_DIV` | Battery voltage monitor (1:1 divider, gated by `PA12`) |
| `PB3` | `AF0` (`SPI1_SCK`) | `LCD_SCK` | `SPI1` LCD clock |
| `PB4` | Output OD (LOW) | `LCD_FLASH_PWR_EN` | Switched LCD + Flash rail (LOW = ON, Hi-Z = OFF) |
| `PB5` | `AF0` (`SPI1_MOSI`) | `LCD_MOSI` | `SPI1` LCD data (half-duplex during boot ID read) |
| `PB6` | Output PP (HIGH) | `LCD_RST` | LCD hardware reset (active-LOW) |
| `PB7` | Output PP (HIGH) | `LCD_DC` | LCD Data/Command select (LOW = cmd, HIGH = data) |
| `PB8` | `AF5` (`TIM1_CH3`) | `TV2` | High-side MOSFET Ch 2 (active-HIGH PWM) |
| `PC14` | Input (Pull-Up) | `FSLP` | Spare pad (driven LOW in STOP to prevent leakage) |
| `PC15` | Input (Pull-Up) | `VPSW` | Boot-pause recovery pad (hold LOW at boot to pause) |

*Internal ADC channels:* `ADC_CH_12` = die temperature sensor (`V25 = 1300 mV`, `3.9 mV/°C`), `ADC_CH_13` = `1.20 V` internal `VREFINT`.

> **Note on `PA3` (`MIC`):** The onboard metal capsule is a directional capacitive differential-pressure switch—not an audio microphone. It ignores ambient noise and positive pressure, tripping HIGH only on ~100–300 Pa of suction (negative pressure) with an internal ~8–10 s safety cutoff. Connect silicone tubing for a pneumatic/hands-free trigger (or desolder the capsule to reclaim a 3-pad `VDD / GND / PA3` header supporting `EXTI3` or `ADC_IN3`).

---

## Hardware Resource Allocation

| Resource | Assignment | Notes |
| :--- | :--- | :--- |
| `DMA_CH1` | `USART1_RX` | Circular RX ring buffer (`VERY_HIGH` priority) |
| `DMA_CH2` | `USART1_TX` | Non-blocking RPC replies (`MEDIUM` priority) |
| `DMA_CH3` | `SPI1_TX` | LCD pixel/command streaming |
| `DMA_CH4` / `CH5` | `SPI2_RX` / `SPI2_TX` | External 4 MB SPI Flash DMA reads |
| `TIM1` | MOSFET Ch 2 (`PB8`) | Independent advanced PWM (`TIM1_CH3`, `AF5`) |
| `TIM3` | LCD Backlight (`PA6`) | 20 kHz PWM Mode 2 (`TIM3_CH1`, `AF2`) |
| `TIM6` | Button Timebase | 1 kHz polled counter (no IRQ; zero `LPTIM` conflict) |
| `TIM8` | MOSFET Ch 1 (`PA5`) | Independent advanced PWM (`TIM8_CH1`, `AF3`) |
| `LPTIM` | STOP Wakeup | LSI-clocked 10 s periodic wake (`EXTI23`) for `IWDG` |
| `RTC` | Calendar Clock | 30 kHz LSI (`99` / `299` = 1 Hz), `RTC_DelayCmd = DISABLE` |

---

## On-Device Controls, Pages & Settings

All on-device navigation uses the single tactile button (`PA7`).

### Page & Mode Controls

| Active Screen / App | Button Action | Behavior |
| :--- | :--- | :--- |
| **Any Screen / App** | **Hold 7 seconds (`>= 7 s`)** | Global shortcut: cleanly exits active app, shuts off MOSFETs, and jumps to **UART Mode** (release is ignored; toggles back to SWD/Diagnostics if already in UART) |
| **UART Mode** | **1 short click (`1x`)** | Cleanly exits UART (`SerialRPC_ReleaseToSWD()`) back to **SWD / Diagnostics Mode** |
| **Home Screen** *(default boot)* | **1 short click (`1x`)** | Advance app highlight (`DIAG` → `GAL` → `FFT` → `OSC` → `TDR` → `UART` → `SET` → `SNK` wrap) |
| **Home Screen** | **2 short clicks (`2x`)** | Step backward to previous app (wraps; fires immediately via `max=2`) |
| **Home Screen** | **Hold 1.0 second (`>= 1.0 s`)** | Launch highlighted app immediately (live bottom progress bar; release is consumed) |
| **Diagnostics** | **5 fast clicks (`5x`)** | Return to **Home Screen** |
| **Diagnostics** | **10 fast clicks (`10x`)** | Jump straight to **Settings Page 1** |
| **Oscilloscope** | **1 / 2 / 3 / 4 clicks, Long** | `1x` Timebase (`80us`–`16ms`), `2x` Pin (`PA0`–`PB2`), `3x` Exit to Home, `4x` Trigger edge (`^`/`v`), `Long` Freeze (`HOLD`) |
| **FFT Analyzer** | **1 / 2 / 3 short clicks** | `1x` Frequency span (`1kHz`–`200kHz`), `2x` Input pin (`PA0`–`PB2`) / PGA Gain, `3x` Exit to Home |
| **TDR Mode** | **1 / 2 / 3 / 4 clicks, Long** | `1x` Distance Range (`2x`..`4t/px`), `2x` Velocity Factor (`0.66`–`0.85`), `3x` Exit to Home, `4x` Mode (`COIL` ↔ `PA4`), `Long` `ZERO` Cal |
| **Gallery Mode** | **1 / 2 / 3 clicks, Long** | `1x` Next, `2x` Pause/Resume, `3x` Prev, `Long` Exit to Home |
| **Settings (Page 1 & 2)** | **Long / 1x / 2x / 3x / 10x** | `Long` Next row, `1x` +/ON/Select (`PAGE 2 >`, `< PAGE 1`, `SAVE&EXIT`), `2x` -/OFF (or discard & exit), `3x`/VLong Save & Exit to Home, `10x` Serial Flash Mode |
| **Snake Game** | **1x / 2x / Hold 3 seconds** | `1x` Turn Left 90° CCW (or Play Again on Game Over), `2x` Turn Right 90° CW (instant via `max=2` + `180 ms` window + 2-deep FIFO queue), **Hold 3 s** Exit cleanly to Home |

**Unified Sleep Policy:** **`MAIN SLP`** (including `∞` Never) applies to the **Home Screen** and **all apps** (Diagnostics, Oscilloscope, FFT, TDR, Settings, Snake), **except** **Gallery** (uses **`GAL SLP`**) and **UART / Serial** (uses **`SER SLP`**). Tier 1 (`≤ 5%` → `3 s` timeout, `10%` backlight) and Tier 2 (`< 3.10 V` → cutoff + `STOP`) protections remain active across all screens.

### Two-Page Settings Menu (`0x3FF000` `SET1`)

| Settings Page 1 (`1/2`) | Settings Page 2 (`2/2`) |
| :---: | :---: |
| <img src="images/sim/screen_settings.png" alt="Settings Page 1 Simulation" width="210" /> | <img src="images/sim/screen_settings_p2.png" alt="Settings Page 2 Simulation" width="210" /> |

<sub><em>Simulated two-page Settings UI (<code>settings.c</code>) showing custom <code>∞</code> Never-sleep glyph, cyan <code>TV1 AUTO</code>, <code>PAGE 2 &gt;</code>, <code>HOME BG</code>, and <code>PAD GPIO</code>.</em></sub>

#### Page 1

| Row | Label | Options / Default | Persisted? | Notes |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `BRIGHT` | 10% – 100% (10 levels; default `50%`) | Yes | Applies live to `PA6` backlight PWM |
| 2 | `MAIN SLP` | 10 – 60 s or **`∞`** Never (default `10 s`) | Yes | Unified timeout for Home Screen & all non-Gallery/UART apps |
| 3 | `GAL SLP` | 10 – 60 s or **`∞`** Never (default `20 s`) | Yes | Inactivity timeout in Gallery Mode |
| 4 | `1W SERIAL` | `OFF` / `ON` (`SCN` / `A13` / `A14`; default `OFF`) | Yes | Auto-detects 1-Wire host on CC1 or CC2 |
| 5 | `SER SLP` | 10 – 60 s or **`∞`** Never (default `∞`) | Yes | Sleep timeout while Serial/RPC is active |
| 6 | `TV1 (PA5)` | `OFF` / `AUTO` / `ON!` | `AUTO` only | `AUTO` fires at `TV1 PWM` only while `PA3` (`MIC`) is HIGH |
| 7 | `TV1 PWM` | 10% – 100% (default `20%`) | Yes | Duty cycle used for `TV1` `ON!` and `AUTO` modes |
| 8 | `TV2 (PB8)` | `OFF` / `AUTO` / `ON!` | `AUTO` only | `AUTO` fires at `TV2 PWM` only while `PA3` (`MIC`) is HIGH |
| 9 | `TV2 PWM` | 10% – 100% (default `20%`) | Yes | Duty cycle used for `TV2` `ON!` and `AUTO` modes |
| 10 | `PWM FREQ` | 100 Hz, 500 Hz, 1 kHz, 5 kHz, 10 kHz, 20 kHz (default `1 kHz`) | Yes | Shared frequency for `TV1`/`TV2` `ON!` and `AUTO` modes |
| 11 | `PA4 OUT` | `OFF` / `ON` | No (boots OFF) | Manual toggle for spare `PA4` output |
| 12 | `CHRG PAUS` | `OFF` / `ON` | No (boots OFF) | Drives `PB0` (`LP4086_ISET`) HIGH to pause charging |
| 13 | `PAGE 2 >` | `[1x]` Open Page 2 / `[2x]` Discard & Exit | — | `3x` or VLong from either page saves & exits immediately |

#### Page 2

| Row | Label | Options / Default | Persisted? | Notes |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `HOME BG` | `ON` / `OFF` (default **`ON`**) | Yes (byte 16) | Uses first full-screen SPI Flash slot (`GRAZ` TOC or stock `0x000008`/`0x000000`) as Home Screen wallpaper |
| 2 | `PAD GPIO` | `OFF` / `ON` (default **`OFF`**) | Yes (byte 17) | Enables `PC14` (`FSLP`) & `PC15` (`VPSW`) control/polling via Serial RPC `!GPIO` (boot `PC15` LOW pause & `STOP` low-leakage remain safe) |
| 3 | `< PAGE 1` | `[1x]` Return to Page 1 | — | Returns to Settings Page 1 |
| 4 | `SAVE&EXIT` | `[1x]` Save & Exit / `[2x]` Discard & Exit | — | Sector RMW at `0x3FF000` (preserves Snake `"SNK1"` high scores at `0x3FF800`) |

*Extended `SET1` fields:* Byte 14 (`boot_2wire_en`) enables auto 2-Wire Serial after the 5 s SWD boot guard; byte 15 (`tv_auto_mask`) stores `TV1`/`TV2` `AUTO`; byte 16 (`home_bg_en`, `0xFF` → `1`) and byte 17 (`pad_gpio_en`, `0xFF` → `0`) upgrade older 16-byte sectors seamlessly.

### Snake Game & Persistent Top-5 High Scores (`snake.c`)

| Active Gameplay | Game Over & Top-5 High Scores (`0x3FF800`) |
| :---: | :---: |
| <img src="images/sim/screen_snake.png" alt="Snake Gameplay Simulation" width="210" /> | <img src="images/sim/screen_snake_gameover.png" alt="Snake Game Over and Top 5 High Scores" width="210" /> |

* **`15 × 16` Playfield (`8 × 8` px cells) & Custom Sprites:** Reuses `nv3029.c`'s `buffer[0..255]` for the snake ring buffer and renders incremental cell-only updates (3–4 cells/tick) via a compact single-burst SPI1 sprite blitter: **directional 4-way head** (bright green with dark outline, two eyes, flickering red tongue), **rounded scaly body**, **tapered directional tail tip**, and a **red apple** (dimpled silhouette, specular highlight, brown stem, green leaf).
* **Controls & Turn Queue:** **`1x`** turns Left 90° CCW and **`2x`** turns Right 90° CW. Snake configures `Button_SetMultiClickMax(2)` and a `180 ms` click window so `2x` Right fires instantaneously on the second release while a **2-deep FIFO turn queue** pops at most 1 turn per movement tick (`350 ms` start → `215 ms` floor, `-6 ms`/apple) for crisp back-to-back 1-cell U-turns (`L+L` / `R+R`) and zigzags (`L+R`) with zero accidental 180° self-collisions. **Hold `3 s`** exits cleanly back to the Home Screen (restoring default button settings). On Game Over, `1x` starts a new round.
* **Persistent Top-5 High Scores:** Stored at `0x3FF800` (`"SNK1"` magic) with abbreviated RTC date/time (`MM/DD HH:MM`, e.g., `1.  38 01/01 00:34`), preserved across both Settings saves and ESP32 Web `/settings` writes.

---

## Serial Terminal & `!` RPC Reference

<p align="center">
  <img src="images/sim/screen_serial_terminal.png" alt="Serial Terminal and RPC Simulation" width="240" />
  <br />
  <sub><em>Simulated 21×20 auto-scrolling TFT terminal and <code>!COLOR</code> / <code>!RECT</code> / <code>!TXT</code> RPC rendering (<code>serial_rpc.c</code>).</em></sub>
</p>

### Wiring (3.3 V Logic, 115200 8N1)

* **2-Wire Normal Serial (ESP32-C6 or standard 3.3 V USB-TTL adapter, e.g., DFRobot RainbowLink):**
  * Host `TX` → **100 Ω–1 kΩ** series resistor → Board `CC1` (`PA13` / `USART1_RX`)
  * Host `RX` ← Board `CC2` (`PA14` / `USART1_TX`) *(optional 100 Ω–1 kΩ series resistor)*
  * `GND` ↔ `GND` *(no external pull-ups required; keep `1W SERIAL` set to `OFF` on the vape)*
  * *Note:* Use **100 Ω** series resistors if sharing the lines with Fast SWD; **1 kΩ** is ideal for dedicated USB-TTL adapters to limit 3.3 V → 3.0 V ESD backfeed in `STOP` mode.
* **1-Wire Auto-Detect Serial (`CC1` or `CC2`):**
  * Both CC pins have onboard **5.1 kΩ pulldowns**. The vape auto-detects a 1-Wire host when **exclusively one** CC line idles HIGH (`PA13 ^ PA14`) for 150 ms after the 3 s boot guard.
  * For reliable 1-Wire RX, keep 100 Ω series resistors and add a **1 kΩ pull-up to 3.3 V** on the active line (either via a switchable spare GPIO or fixed pull-up with the inactive line driven LOW), giving `~2.76 V` idle HIGH and `~0.30 V` LOW.

### `!` RPC Command Reference

Any line without a leading `!` prints directly to the 21×20 auto-scrolling TFT terminal (automatically exiting Gallery/Dashboard mode). Commands start with `!` and terminate with `\n`:

| Command | Example | Description |
| :--- | :--- | :--- |
| `!PING` | `!PING` | Replies `OK PONG` |
| `!CLR [hex565]` | `!CLR 0000` | Clears screen to RGB565 color and resets terminal cursor |
| `!COLOR fg [bg]` | `!COLOR 07E0 0000` | Sets terminal foreground / background RGB565 colors |
| `!TXT x y sc fg bg text` | `!TXT 0 0 2 FFFF 0000 Hi` | Draws positioned text on LCD |
| `!RECT x y w h hex565` | `!RECT 10 10 40 20 F800` | Draws a filled rectangle |
| `!IMG x y w h hex_addr` | `!IMG 0 0 128 160 000000` | Streams an RGB565 asset from `SPI2` Flash via DMA |
| `!BL duty` | `!BL 75` | Sets backlight PWM brightness (`0–100%`) |
| `!PWM ch freq duty` | `!PWM 1 20000 50` | Sets MOSFET `1` (`PA5`), `2` (`PB8`), or `0` (both); `freq=0` keeps current frequency |
| `!STAT` | `!STAT` | Replies `OK BAT=... PCT=... VDD=... TMP=... MIC=... CHRG=... BTN=...` |
| `!TIME` | `!TIME` | Reads current RTC date/time (`OK TIME YYYY-MM-DD HH:MM:SS`) |
| `!TIME yy mo dd hh mm ss [wd]` | `!TIME 26 12 24 12 30 0 4` | Sets hardware RTC calendar (`yy` accepts `26` or `2026`; `wd` 1–7) and replies with updated time |
| `!HOME` | `!HOME` | Switches LCD to the phone-style Home Screen while keeping UART active |
| `!MAIN` | `!MAIN` | Exits active app and displays the live Diagnostics telemetry screen while keeping UART active |
| `!GALLERY` | `!GALLERY` | Enters SPI Flash Gallery Mode on the LCD while keeping UART active |
| `!GPIO [args]` | `!GPIO`, `!GPIO PC14 OUT 1`, `!GPIO VPSW IN PU` | Controls/polls `PC14` (`FSLP`) & `PC15` (`VPSW`) when Settings Page 2 `PAD GPIO` is `ON` (replies `ERR GPIO DISABLED` when `OFF`). Supports `READ`, `IN [PU\|PD\|FL]`, and `OUT <0\|1>` |
| `!FFT [pin] [rng]` | `!FFT`, `!FFT PA0 20k`, `!FFT PA1 50k` | Runs a deterministic one-shot 256-pt Q15 FFT on `PA0`..`PB2` (`0`..`5`) and range `1k`..`200k` (`0`..`7`), streaming `OK FFT PIN=... FS=... MAX=... BINS=128 P1=... P2=...`, 8× `BIN <start>: ...` lines, and `OK FFT END` |
| `!BOOT [baud]` | `!BOOT` or `!BOOT 115200` | Enters SPI-staged Serial Flash Mode (`57600` default, `9600–115200` accepted; replies `OK BOOT <baud>` or `ERR LOWBATT`) |
| `!WAKE` | `!WAKE` | Resets sleep inactivity timer (`OK`) |
| `!SLEEP` | `!SLEEP` | Replies `OK SLEEP` and enters light sleep |
| `!SWD` | `!SWD` | Replies `OK SWD` and releases `PA13`/`PA14` back to `AF0` SWD for reflashing |

> **Hardware safety note:** Add Schottky flyback diodes across inductive loads (motors, pumps, solenoids) driven by `PA5`/`PB8`, and use current limiting when driving high-power LEDs from Li-ion battery voltage.

---

## SPI-Staged Serial Self-Updater (`serial_boot.c`)

<p align="center">
  <img src="images/sim/screen_serial_boot.png" alt="Serial Flash Mode Simulation" width="240" />
  <br />
  <sub><em>Simulated <code>SERIAL FLASH MODE</code> staging screen (<code>serial_boot.c</code>) receiving CRC16 frames into SPI Flash.</em></sub>
</p>

Reflash the N32G031K8's internal 64 KB Flash over standard 2-wire UART (`PA13` RX / `PA14` TX) using any 3.3 V USB-TTL converter without needing an SWD probe.

* **How to Enter:** Either **10× fast clicks while on the Settings page** (`57600 8N1`) or send **`!BOOT [baud]`** over Serial RPC. If no valid `HELLO` arrives within **60 seconds**, the board automatically resets back into normal firmware.
* **Staging & Verification:** Uploads into external SPI Flash **`0x3E0000 – 0x3EFFFF`** (leaving `GRAZ` TOC at `0x3FE000` and `SET1` at `0x3FF000` untouched) using 512-byte CRC16 Request/ACK frames with an on-screen LCD progress bar. Before erasing internal Flash, the MCU reads back the entire staged SPI image to verify **CRC32**, **size (`15 KB – 64 KB`)**, and valid **Cortex-M0 Initial SP / Reset Vector**, then copies the 336-byte position-independent `sram_spi_to_flash_copier` into SRAM, programs `0x08000000`, and triggers `SYSRESETREQ`.
* **Safety Guards:** Refuses entry below **`3.40 V`** when unplugged, shuts off all MOSFET/GPIO outputs, feeds `IWDG` continuously, and is statically verified on every build by `Tools/flash_tools/verify_sram_copier.py` to guarantee zero hidden Flash calls or `.rodata` pointers.

### Host Upload Command (`Tools/flash_tools/serial_flash.py`)

```bash
python3 Tools/flash_tools/serial_flash.py /dev/ttyACM0 \
  Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/ReFlasher.bin --baud 57600
```

*(If `HELLO` times out on a USB-C breakout, flip the USB-C plug or swap `TX`/`RX`.)*

---

## Companion ESP32-C6 Wi-Fi SWD Programmer (`Tools/esp32/`)

The companion ESPHome firmware ([Tools/esp32/README.md](../Tools/esp32/README.md)) turns a **XIAO ESP32-C6** into a wireless SWD debug probe, 4 MB SPI Flash programmer, multi-mode UART bridge, and local web studio on port **`8080`**:

* **`/`** — Internal 64 KB MCU Flash & 8 KB SRAM backups/flashing, 1248 B v2 SRAM SPI loader (48 MHz PLL + 12 MHz `SPI2`, ping-pong buffering, safe `0xD8` 64 KB block erase), stepped Dedicated GPIO SWD speeds (`500 kHz`–`8 MHz`), & diagnostics.
* **`/studio`** — Visual SPI Flash asset picker, PNG export, direct-slot RMW patching, and `GRAZ` Gallery playlist builder (preserves `0x3FF000` `SET1` settings sector).
* **`/optics`** — SLM Optics & Hologram Lab (Gerchberg-Saxton CGH + optical masks/gratings with far-field simulation and ~1.5 s direct flash).
* **`/settings`** — Bridge mode switcher (`SWD` / `Normal Serial` / `1-Wire CC1` / `1-Wire CC2`), `0x3FF000` `SET1` editor (including `∞` Never sleep & `TV1`/`TV2` MIC-Auto), one-click RTC sync, and local serial console (`!PING`, `!STAT`, `!TIME`, `!MAIN`, `!GALLERY`, `!WAKE`, `!CLR`, `!BL 50`, `!SWD`).
* **Binary RPC (`3336`) & OpenOCD (`3335`):** Supports `Tools/flash_tools/myFlasherC6.py` and `openocd -f Tools/esp32/n32g031_wifi.cfg`.

---

## Development Environment Setup (Fresh Ubuntu / Debian)

Verified from scratch inside a clean **`x86_64` Ubuntu 24.04 LTS** container (also compatible with **Ubuntu 22.04+ / Debian 12+ `x86_64`**).

> **Host Architecture Requirement:** Arm Compiler 6 (`armclang`) and the `vcpkg` Arm artifacts registry provide **`x86_64` (`amd64`) Linux** binaries only. Native `arm64`/`aarch64` Linux hosts (e.g., Raspberry Pi) are not supported by `armclang`.

### 1. System Prerequisites (`apt`)

```bash
sudo apt-get update
sudo apt-get install -y \
  git curl ca-certificates unzip xz-utils tar \
  cmake gcc libc6-dev \
  python3 python3-venv python3-pip
```

* **`cmake`**: Required by `cbuild` (`cbuild2cmake`) and not pinned inside `vcpkg-configuration.json`.
* **`gcc` + `libc6-dev`**: Required to compile and run the host C verification suites (`test_fft_math.py`, `test_scope_math.py`, `test_tdr_math.py`, and `Tools/screen_sim/simulate_screens.py`).
* **Serial / USB Permissions (for flashing over `/dev/ttyACM*` or `/dev/ttyUSB*`):**
  ```bash
  sudo usermod -aG dialout "$USER"
  # Log out and back in (or run `newgrp dialout`) for the group change to take effect
  ```

### 2. Install CMSIS-Toolbox, Arm Compiler 6 & Ninja (`vcpkg`)

The repository root contains [vcpkg-configuration.json](../vcpkg-configuration.json) pinning exact tool versions (`cmsis-toolbox@2.12.0`, `armclang@6.24.0`, `armdbg@6.6.1`, `mdk-toolbox@1.1.0`, `arm-none-eabi-gcc@14.3.1`, `ninja@1.13.2`).

**Option A — Standalone CLI (headless / terminal workflow):**

```bash
# 1. Bootstrap vcpkg into ~/.vcpkg (run from an interactive bash shell)
. <(curl -sSL https://aka.ms/vcpkg-init.sh)

# 2. Load vcpkg-shell (re-run in new terminals if calling cbuild/armlm directly)
. ~/.vcpkg/vcpkg-init

# 3. From the RAZ-RE repository root, download & activate all tools in vcpkg-configuration.json
cd /path/to/RAZ-RE
vcpkg-shell activate
```

*(Option B — VS Code GUI: install the **Arm Keil Studio Pack** / **Arm Environment Manager** extension; opening the repo automatically reads `vcpkg-configuration.json` and installs the toolchain under `~/.vcpkg/artifacts/`.)*

### 3. Activate Free Arm Compiler 6 License (Keil MDK Community)

Arm Compiler 6 (`armclang`) uses Arm User-Based Licensing (UBL). Non-commercial users can activate the free **Keil MDK Community Edition (`KEMDK-COM0`)** in a single command (no personal license key needed; cached locally under `~/.armlm/`):

```bash
armlm activate -product KEMDK-COM0 -server https://mdk-preview.keil.arm.com
armlm inspect
```

* Confirm `armlm inspect` lists `Keil MDK Community (non-commercial free of charge)` (`KEMDK-COM0`).
* The local UBL cache automatically renews on a 7-day rolling window while online; if you work offline past expiry, refresh with `armlm reactivate -product KEMDK-COM0`.
* Never commit `~/.armlm/` or commercial activation codes to git.

### 4. CMSIS Device Pack (`NSING::N32G031_DFP@1.0.5`)

`NSING::N32G031_DFP@1.0.5` is indexed in the public Open-CMSIS-Pack catalog (`https://www.keil.com/pack/index.pidx`). On the first build, `cbuild --packs` inside `Firmware/build.sh` automatically initializes `~/.cache/arm/packs/`, downloads `NSING.N32G031_DFP.1.0.5.pack`, and extracts it.

To pre-install or inspect packs manually:

```bash
cpackget init https://www.keil.com/pack/index.pidx
cpackget add NSING::N32G031_DFP@1.0.5
```

### 5. Python Virtual Environment (Host Tools, Math Tests & Screen Simulator)

```bash
python3 -m venv .venv
source .venv/bin/activate
pip install -r Tools/requirements.txt
```

*(Note: `Tools/flash_tools/verify_sram_copier.py` uses only the Python 3 standard library and parses `ReFlasher.axf` directly—no `objdump`, `fromelf`, or extra packages are required for the build-time SRAM copier audit.)*

### 6. Build & Verify

```bash
# Build ReFlasher.axf, ReFlasher.bin, and ReFlasher.hex + run verify_sram_copier.py
bash Firmware/build.sh

# Run host math tests & source-driven 128x160 TFT screen simulator checks (with .venv active)
python3 Tools/flash_tools/test_fft_math.py
python3 Tools/flash_tools/test_scope_math.py
python3 Tools/flash_tools/test_tdr_math.py
python3 Tools/flash_tools/test_homescreen_apps.py
python3 Tools/screen_sim/test_simulator.py
```

`Firmware/build.sh` respects an already-activated `vcpkg-shell` environment on `PATH`, or auto-detects installed toolchains under `~/.vcpkg/artifacts/*` (VS Code) and `~/.vcpkg/downloads/artifacts/*` (standalone `vcpkg-init.sh`), so it works even in fresh shells without re-running `vcpkg-shell activate`.

### Troubleshooting

* **`armclang: error: Failed to check out a license`**: Run `armlm inspect`. If empty or expired, activate/refresh with `armlm activate -product KEMDK-COM0 -server https://mdk-preview.keil.arm.com` (or `armlm reactivate -product KEMDK-COM0`). Note that even `armclang --version` performs a license check.
* **`armlink` fails with `Killed` / `FAILED: [code=137]` in Docker or containers**: Modern Docker/systemd defaults set `ulimit -n` (`RLIMIT_NOFILE`) above `10^9`, causing `armlink` 6.x to exhaust RAM and trigger the OOM killer. `Firmware/build.sh` automatically caps `ulimit -n` to `65536`; if invoking `cbuild`/`armlink` directly, run `ulimit -n 65536` first (or pass `--ulimit nofile=65536:65536` to `docker run`).
* **`vcpkg-init.sh: ZSH_EVAL_CONTEXT: unbound variable`**: If sourcing `vcpkg-init.sh` or `~/.vcpkg/vcpkg-init` inside a script with `set -u`, temporarily wrap it with `set +u ... set -u`.
* **`Permission denied: '/dev/ttyACM0'`**: Add your user to `dialout` (`sudo usermod -aG dialout "$USER"`), log out and back in, and ensure no serial monitor or `ModemManager` is holding the port.
* **`arm-none-eabi-gdb` missing `libncurses5` on Ubuntu 24.04+**: Install `sudo apt-get install gdb-multiarch` instead of using the bundled `arm-none-eabi-gdb` binary.

---

## Building & Flashing

* **Toolchain:** CMSIS-Toolbox (`cbuild` / Arm Keil Studio for VS Code) with Arm Compiler 6 (`armclang`), `NSING::N32G031_DFP@1.0.5`, and MicroLIB ([ReFlasher.cproject.yml](keil-mdk/MDK-ARM/ReFlasher.cproject.yml)).
* **Build Script:** Run `bash Firmware/build.sh` (or `./Firmware/build.sh`) from anywhere in the repo. Resolves paths via `BASH_SOURCE`, uses tools already on `PATH` or auto-detects `$HOME/.vcpkg/{artifacts,downloads/artifacts}/*`, and supports an explicit `VCPKG_ROOT` override. Outputs `elf`, `bin`, and `hex` to `Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/` and automatically audits `sram_spi_to_flash_copier` (`344 B / 512 B max`) via `Tools/flash_tools/verify_sram_copier.py`.
* **Verified Memory Footprint (`optimize: size` / `-Oz`):** **`55.04 KB / 64 KB`** Flash (`56,360 B`: `Code=51218, RO=5038, RW=104`, `8.96 KB` free) and **`5.51 KB / 8 KB`** SRAM (`5,640 B`: `RW=104, ZI=5536`, incl. 3 KB stack; max stack depth **`1,240 B`**).
* **Flashing MCU Firmware (`0x08000000`):**
  * **Over USB-TTL Serial:** Trigger `SERIAL FLASH MODE` (10× clicks on Settings or `!BOOT`) and run `Tools/flash_tools/serial_flash.py`.
  * **Over Wi-Fi SWD:** Upload `ReFlasher.bin` via **`http://<esp-ip>:8080/`**, `Tools/flash_tools/myFlasherC6.py` (port `3336`), or OpenOCD/J-Link (port `3335`).
* **Vendor Documentation:** Full N32G031 datasheets, User Manual, Errata, and SDK examples are in `Firmware/Libraries/N32G031xx_V2.2 (2).0/`; flash controller register details are in [flash_registers.md](flash_registers.md).
