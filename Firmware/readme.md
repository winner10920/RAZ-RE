# RAZ-RE Custom Firmware (XD0011 Board Variant)

Custom bare-metal C firmware for repurposing the **XD0011 / XD0011V5** disposable vape PCB as a compact, battery-powered display, sensor, RTC clock, media gallery, and dual-MOSFET PWM controller—supporting both a **SPI-staged serial self-updater** (works with any 3.3 V USB-TTL adapter) and a wireless **ESP32-C6 Wi-Fi SWD Programmer & Web Studio**.

---

## Hardware Target (`XD0011` Variant)

| Subsystem | Specification |
| :--- | :--- |
| **MCU** | Nations Tech **N32G031K8** (ARM Cortex-M0 @ 48 MHz PLL from HSI, 64 KB Flash, 8 KB SRAM) |
| **External Flash** | **4 MB (32 Mbit)** SPI NOR Flash on `SPI2` (e.g., JEDEC `0xC46016` / W25Q / GD25Q / Puya variants) |
| **Display** | **128 × 160** RGB565 IPS TFT (NV3029 / ST7735S-compatible; observed ID `333025-C00000`) on `SPI1` |
| **Backlight** | Active-LOW PWM on `PA6` (`TIM3_CH1`, 20 kHz, PWM Mode 2) |
| **Power Outputs** | Dual high-side MOSFETs on `PA5` (`TV1`) and `PB8` (`TV2`) (~25 mΩ $R_{DS(\text{on})}$) with 1:1 sense dividers (`PA1`, `PA2`) |
| **Power / Charging** | 3.0 V system LDO (`VDD`), LP4086/LP4068 Li-ion charger (`PB0` `ISET`, `PB1` `CHRG`), switched LCD+Flash rail (`PB4`), switched battery-sense divider enable (`PA12`) |
| **Airflow / Pressure** | Directional capacitive differential-pressure switch on `PA3` (`MIC`, active-HIGH, `EXTI3`) |
| **RTC** | Internal hardware RTC clocked from 30 kHz LSI (`99` / `299` prescalers = 1 Hz), stays running through `STOP` mode |
| **Host Interface** | Shared SWD (`AF0`) / `USART1` (`AF4`, 115200 8N1) on `PA13`/`PA14` (USB-C `CC1`/`CC2` with onboard 5.1 kΩ pulldowns) |

---

## Current Feature Status

* **Display, DMA Streaming & Gallery Mode (`nv3029.c`, `dma.c`, `gallery.c`)**
  * Fast polled 16-bit `SPI1` text rendering (`5×8` font) for responsive dashboard, settings, and terminal UI.
  * Non-overlapped 4 KB chunked DMA streaming (`SPI2` Flash → SRAM → `SPI1` LCD) with `SPI2` RX overrun flushing to eliminate pixel artifacts.
  * SPI Flash **Gallery Mode** reads a custom Table of Contents (TOC) built by **RAZ Studio**, or falls back to the stock 4 MB backgrounds and 42-frame animations.
* **Single-Page On-Device Settings & Persistence (`settings.c`)**
  * All 13 settings fit on a single `128×160` screen without scrolling and save persistently to the final 4 KB SPI Flash sector (**`0x3FF000`**, 16-byte `SET1` struct).
  * Controls brightness, Main/Gallery/Serial sleep timers (including **`∞` Never** in serial mode), 1-Wire/2-Wire serial boot options, and 3-state **`OFF` / `AUTO` / `ON!`** MOSFET output control (`AUTO` persists across sleep/reboots and fires `TV1`/`TV2` instantaneously while `PA3` `MIC` is HIGH).
* **SPI-Staged Serial Self-Updater (`serial_boot.c`, `serial_flash.py`, `verify_sram_copier.py`)**
  * Allows reflashing internal 64 KB MCU Flash over a standard 2-wire 3.3 V USB-TTL adapter—no SWD debugger required.
  * Stages images (15 KB – 64 KB) into SPI Flash (`0x3E0000 – 0x3EFFFF`) using 512 B CRC16 Request/ACK framing (`57600 8N1` default, 60 s auto-reset, `≥ 3.40 V` battery guard), verifies SPI readback **CRC32 + vector table**, then executes a build-audited **336-byte position-independent SRAM copier** (`sram_spi_to_flash_copier`) to flash `0x08000000` and reboot.
* **Hardware RTC & Live Time Sync (`main.c`, `serial_rpc.c`)**
  * Displays live `YYYY-MM-DD HH:MM:SS` on the main dashboard and persists across soft resets and `STOP` sleep.
  * Uses `RTC_DelayCmd = DISABLE` (preventing `n32g031_rtc.c` from resetting `TIM6` or clashing with `LPTIM`) and enables shadow bypass after calendar writes so `STOP`-mode wakes never stall reads.
  * Settable via Serial (`!TIME`) or live over SWD via the 16-byte `"RTCSYNC!"` SRAM mailbox (`g_rtc_sync`) without halting or rebooting.
* **Smoothed Ratiometric Telemetry (`adc.c`, `voltage_monitor.c`)**
  * Uses N32G031 StdPeriph `ADC` (`0x40020800`) with hardware self-calibration, 239.5-cycle sampling, channel-switch settling discards, an 18-sample trimmed mean (canceling 20 kHz backlight ripple), and Q3 EMA smoothing ($\alpha = 1/8$).
  * Measures `VDD` and `VBAT` ratiometrically against the internal `1.20 V` `VREFINT`, plus `PA0`, `TV1`/`TV2` sense taps, and internal die temperature.
* **Button Engine (`button.c`)**
  * Polled **`TIM6`** (1 ms timebase, no IRQ) + `EXTI7` (`PA7`) for debounced press duration, short/long/very-long holds, and multi-click sequences (1–10+ clicks) with zero `LPTIM`/`TIM1`/`TIM8` conflicts.
* **Independent Dual-MOSFET PWM (`mosfet_pwm.c`)**
  * `PA5` (`TIM8_CH1`, `AF3`) and `PB8` (`TIM1_CH3`, `AF5`) run at independent frequencies (`10 Hz–100 kHz`) and glitch-free `0–100%` duty cycles.
* **Multi-Mode Serial Terminal & `!` RPC Engine (`serial_rpc.c`)**
  * Dedicated `DMA_CH1` (circular RX) and `DMA_CH2` (TX) on `USART1` (`PA13`/`PA14`), isolated from LCD/Flash DMA (`DMA_CH3/4/5`).
  * Supports **2-Wire Normal Serial** (`PA13` RX / `PA14` TX) and **1-Wire Auto-Detect** on either USB-C CC line (`PA14` hardware `HDSEL` half-duplex or `PA13` DMA RX + cycle-accurate bit-bang TX).
  * Includes a boot-time SWD guard window, `!SWD` release command, `!MAIN`/`!GALLERY`/`!BOOT` mode controls, and 7-second button toggle.
* **Zero-Backfeed Sleep, Battery Protection & Watchdog (`sleep_wake.c`, `iwdg.c`)**
  * Cuts the switched LCD+Flash rail (`PB4` HIGH) and battery-sense divider (`PA12` LOW) and drives SPI/LCD/analog/spare pins LOW before entering **STOP mode** (or Headless SWD-Ready light sleep when SWD is connected).
  * **Tier 1 Low-Battery Saver (`≤ 5%`, exit `> 8%` or charging):** Disables manual & `AUTO` outputs, exits Gallery, dims backlight to `10%`, and shortens sleep timeout to `3 s`.
  * **Tier 2 Critical Cutoff (`< 3.10 V` unplugged):** Disables outputs, flashes `LOW BATT! / PLUG IN USB`, and forces `STOP` mode.
  * `LPTIM` (`EXTI23`) wakes every 10 s to feed the optional 20 s `IWDG` (with `DBG_CTRL.IWDGSTP` freeze during SWD halts).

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
  mainScreen() non-blocking loop:
   1. Feed IWDG, run Button_Update(), and service Settings_ServiceMicAuto(low_batt_mode):
        └─ Fires TV1/TV2 immediately while PA3 (MIC) is HIGH if set to AUTO (resets sleep timer)
   2. Service SerialRPC_ServiceOneWire() + BootGuard / Auto2Wire (3–5 s SWD window):
        ├─ Debugger attached / PA7 held / SWD locked ──► Keep PA13/PA14 in AF0 (SWD)
        └─ Serial active ──► Poll SerialRPC_Poll(): plain text -> 21×20 TFT, '!' -> RPC
            └─ If !BOOT pending ──► Launch SerialBoot_Run(baud) (SPI-staged updater, 60 s timeout)
   3. Handle button input:
        ├─ 7 s hold on PA7 ──► Toggle SWD Dashboard <-> USART1 Terminal
        ├─ Main Screen: 5 clicks -> Gallery (saved timeout), 10 clicks -> Settings
        ├─ Gallery: 1x Next, 2x Pause/Resume, 3x Prev, Long -> Exit
        └─ Settings: Long -> Next row, 1x +/Next, 2x -/Prev, 3x/VLong -> Save & Exit, 10x -> Serial Flash Mode
   4. Check SleepWake_CheckTimeout():
        ├─ Shut off manual outputs (keeps TV AUTO armed) & exit Settings
        ├─ Power down LCD, Flash rail (PB4 HIGH), Batt Divider (PA12 LOW), ADC, SPI1/2, PWM
        └─ Enter STOP Mode (or SWD-safe light sleep); on PA3 MIC wake skip 1 s splash & fire AUTO immediately
   5. Update Gallery_Update() / Settings_Update()
   6. Every 150 ms (non-blocking TIM6 check):
        ├─ VoltageMonitor_UpdateReadings() & check g_rtc_sync ("RTCSYNC!") SRAM mailbox
        ├─ Enforce Tier 2 (< 3.10 V cutoff) & Tier 1 (≤ 5% low-battery saver)
        └─ If Dashboard active (SWD mode or !MAIN override): redraw telemetry, live RTC, & sleep countdown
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
| `PA12` | Output PP (HIGH) | `BATT_DIV_EN` *(legacy `lV_CUTOFF_EN`)* | Active-HIGH enable for the `PB2` (`BATT_V_DIV`) resistor divider (driven LOW in STOP to stop leakage) |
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

| Active Page | Button Action | Behavior |
| :--- | :--- | :--- |
| **Any Page** | **Hold 7 seconds** | Toggle cleanly between **SWD Dashboard** and **USART1 Terminal** (`UART MODE` / `SWD MODE`) |
| **Main Dashboard** | **5 fast clicks** | Enter **Gallery Mode** (switches sleep countdown to saved `GAL SLP`, default 20 s) |
| **Main Dashboard** | **10 fast clicks** | Enter **Settings Page** |
| **Gallery Mode** | **1 short click** | Next image / animation |
| **Gallery Mode** | **2 short clicks** | Pause / resume animation |
| **Gallery Mode** | **3 short clicks** | Previous image / animation |
| **Gallery Mode** | **Long press** | Exit Gallery back to Main Dashboard |
| **Settings Page** | **Long press** | Advance cursor (`>`) to next setting (wraps around) |
| **Settings Page** | **1 short click** | Increment value / Step mode (`OFF` → `AUTO` → `ON!`) / Activate `SAVE&EXIT` |
| **Settings Page** | **2 short clicks** | Decrement value / Step mode backward (or discard & exit on `SAVE&EXIT`) |
| **Settings Page** | **3–9 short clicks** or **Very-long press** | Save settings to SPI Flash (`0x3FF000`) and exit immediately |
| **Settings Page** | **10 fast clicks** | Enter **Serial Flash Mode** (SPI-staged UART firmware updater, `57600 8N1`, 60 s auto-reset) |

### Single-Page Settings Menu (`0x3FF000` `SET1`)

| Row | Label | Options / Default | Persisted? | Notes |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `BRIGHT` | 10% – 100% (10 levels; default `50%`) | Yes | Applies live to `PA6` backlight PWM |
| 2 | `MAIN SLP` | 10 – 60 s (10 levels; default `10 s`) | Yes | Inactivity timeout on Main Dashboard |
| 3 | `GAL SLP` | 10 – 60 s (10 levels; default `20 s`) | Yes | Inactivity timeout in Gallery Mode |
| 4 | `1W SERIAL` | `OFF` / `ON` (`SCN` / `A13` / `A14`; default `OFF`) | Yes | Auto-detects 1-Wire host on CC1 or CC2 |
| 5 | `SER SLP` | 10 – 60 s or **`∞`** Never (default `∞`) | Yes | Sleep timeout while Serial/RPC is active |
| 6 | `TV1 (PA5)` | `OFF` / `AUTO` / `ON!` | `AUTO` only | `AUTO` fires at `TV1 PWM` only while `PA3` (`MIC`) is HIGH; `ON!` resets to `OFF` on sleep/boot |
| 7 | `TV1 PWM` | 10% – 100% (default `20%`) | Yes | Duty cycle used for `TV1` `ON!` and `AUTO` modes |
| 8 | `TV2 (PB8)` | `OFF` / `AUTO` / `ON!` | `AUTO` only | `AUTO` fires at `TV2 PWM` only while `PA3` (`MIC`) is HIGH; `ON!` resets to `OFF` on sleep/boot |
| 9 | `TV2 PWM` | 10% – 100% (default `20%`) | Yes | Duty cycle used for `TV2` `ON!` and `AUTO` modes |
| 10 | `PWM FREQ` | 100 Hz, 500 Hz, 1 kHz, 5 kHz, 10 kHz, 20 kHz (default `1 kHz`) | Yes | Shared frequency for `TV1`/`TV2` `ON!` and `AUTO` modes |
| 11 | `PA4 OUT` | `OFF` / `ON` | No (boots OFF) | Manual toggle for spare `PA4` output |
| 12 | `CHRG PAUS` | `OFF` / `ON` | No (boots OFF) | Drives `PB0` (`LP4086_ISET`) HIGH to pause charging |
| 13 | `SAVE&EXIT` | `[1x]` Save & Exit / `[2x]` Discard & Exit | — | Erases & writes 16-byte `SET1` struct at `0x3FF000` |

*Extended `SET1` fields:* Byte offset 14 (`boot_2wire_en`) enables automatic 2-Wire Normal Serial startup after the SWD boot guard (toggleable via `/settings`); byte offset 15 (`tv_auto_mask`) stores `TV1 AUTO` (bit 0) and `TV2 AUTO` (bit 1).

---

## Serial Terminal & `!` RPC Reference

### Wiring (3.3 V Logic, 115200 8N1)

* **2-Wire Normal Serial (ESP32-C6 or standard 3.3 V USB-TTL adapter, e.g., DFRobot RainbowLink):**
  * Host `TX` → **100 Ω–1 kΩ** series resistor → Board `CC1` (`PA13` / `USART1_RX`)
  * Host `RX` ← Board `CC2` (`PA14` / `USART1_TX`) *(optional 100 Ω–1 kΩ series resistor)*
  * `GND` ↔ `GND` *(no external pull-ups required; keep `1W SERIAL` set to `OFF` on the vape)*
  * *Note:* Use **100 Ω** series resistors if sharing the lines with Fast SWD; **1 kΩ** is ideal for dedicated USB-TTL adapters to limit 3.3 V → 3.0 V ESD backfeed in `STOP` mode.
* **1-Wire Auto-Detect Serial (`CC1` or `CC2`):**
  * Both CC pins have onboard **5.1 kΩ pulldowns**. The vape auto-detects a 1-Wire host when **exclusively one** CC line idles HIGH (`PA13 ^ PA14`) for 150 ms after boot.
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
| `!MAIN` | `!MAIN` | Exits Gallery/Settings and displays the live Main Telemetry Dashboard while keeping UART active |
| `!GALLERY` | `!GALLERY` | Enters SPI Flash Gallery Mode on the LCD while keeping UART active |
| `!BOOT [baud]` | `!BOOT` or `!BOOT 115200` | Enters SPI-staged Serial Flash Mode (`57600` default, `9600–115200` accepted; replies `OK BOOT <baud>` or `ERR LOWBATT`) |
| `!WAKE` | `!WAKE` | Resets sleep inactivity timer (`OK`) |
| `!SLEEP` | `!SLEEP` | Replies `OK SLEEP` and enters light sleep |
| `!SWD` | `!SWD` | Replies `OK SWD` and releases `PA13`/`PA14` back to `AF0` SWD for reflashing |

> **Hardware safety note:** Add Schottky flyback diodes across inductive loads (motors, pumps, solenoids) driven by `PA5`/`PB8`, and use current limiting when driving high-power LEDs from Li-ion battery voltage.

---

## SPI-Staged Serial Self-Updater (`serial_boot.c`)

Reflash the N32G031K8's internal 64 KB Flash over standard 2-wire UART (`PA13` RX / `PA14` TX) using any 3.3 V USB-TTL converter without needing an SWD probe.

* **How to Enter:** Either **10× fast clicks while on the Settings page** (`57600 8N1`) or send **`!BOOT [baud]`** over Serial RPC. If no valid `HELLO` arrives within **60 seconds**, the board automatically resets back into normal firmware.
* **Staging & Verification:** Uploads into external SPI Flash **`0x3E0000 – 0x3EFFFF`** (leaving `SET1` at `0x3FF000` untouched) using 512-byte CRC16 Request/ACK frames with an on-screen LCD progress bar. Before erasing internal Flash, the MCU reads back the entire staged SPI image to verify **CRC32**, **size (`15 KB – 64 KB`)**, and valid **Cortex-M0 Initial SP / Reset Vector**, then copies the 336-byte position-independent `sram_spi_to_flash_copier` into SRAM, programs `0x08000000`, and triggers `SYSRESETREQ`.
* **Safety Guards:** Refuses entry below **`3.40 V`** when unplugged, shuts off all MOSFET/GPIO outputs, feeds `IWDG` continuously, and is statically verified on every build by `Tools/flash_tools/verify_sram_copier.py` to guarantee zero hidden Flash calls or `.rodata` pointers.

### Host Upload Command (`Tools/flash_tools/serial_flash.py`)

```bash
python3 Tools/flash_tools/serial_flash.py /dev/ttyACM0 \
  Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/ReFlasher.bin --baud 57600
```

*(If `HELLO` times out on a USB-C breakout, flip the USB-C plug or swap `TX`/`RX`.)*

---

## ESP32-C6 Wi-Fi SWD Programmer (`n32_swd_bridge.h`)

The companion ESPHome firmware (`n32-swd-bridge.yaml` + `n32_swd_bridge.h`) turns an **ESP32-C6** (or C3) into a wireless SWD debug probe, 4 MB SPI Flash programmer, multi-mode UART bridge, and local web studio—allowing full remote flashing, asset editing, settings management, and serial testing over Wi-Fi or SSH/HA tunnels.

### Network Services & Default Pins

| Interface | Port / Pins | Purpose |
| :--- | :--- | :--- |
| **Web UI & REST API** | TCP **`8080`** | Hosts `/`, `/studio`, `/settings`, memory/flash dumpers, and JSON/binary APIs |
| **Binary SWD RPC** | TCP **`3336`** | High-speed binary protocol for `Tools/flash_tools/myFlasher.py` |
| **OpenOCD Bitbang** | TCP **`3335`** | Standard OpenOCD `remote_bitbang` server for GDB/CLI debugging |
| **SWD / Serial Lines** | `SWCLK` (default `GPIO6`), `SWDIO` (default `GPIO7`), `NRST` (`GPIO4`, optional) | Wired through **100 Ω series resistors** to USB-C `CC2` (`PA14`) and `CC1` (`PA13`) |

> **Android Chrome / Browser Note:** Always open the web interfaces directly at **`http://<esp-ip>:8080`** (same-origin) rather than from a local file or HTTPS origin to avoid Chrome CORS and Private Network Access (PNA) blocks.

### Built-In Webpages

1. **Main Flasher & Dumper — `http://<esp-ip>:8080/`**
   * **Internal 64 KB MCU Flash & 8 KB SRAM:** One-click full backups (`/dump_flash.bin`, `/dump_sram.bin`, or custom hex range) and unlock → mass erase → flash for `ReFlasher.bin`.
   * **External 4 MB SPI Flash (Zero-Mod 156 B SRAM Loader):** Injects a 156-byte ARMv6-M Thumb-1 SPI driver into target SRAM (`0x20000000`) to probe JEDEC ID (auto-detecting swapped MISO/MOSI), download the full 4 MB NOR image (`/dump_spiflash.bin`), or stream `.bin` uploads in resilient 16 KB batches with automatic SWD resync and screen wake lock.
   * **SWD Controls & Diagnostics:** Toggle **Slow (`~500 kHz`) / Fast (`~1.7 MHz`)** SWD speed, **Halt CPU (+auto-feed IWDG)**, **Run**, **Unlock FMC**, **Reset**, and **Run SWD Diagnostics** (reads `DPIDR`, `DP_STAT`, `DHCSR`, `FLASH_OPT`, `RESET_VEC`, and `IWDG_STS`).
   * **Quick UART RPC & `!SWD` Recovery:** Send quick commands (`!PING`, `!STAT`, `!CLR`, `!PWM OFF`) or click **`!SWD → Recover SWD`**.

2. **RAZ Image & Animation Studio — `http://<esp-ip>:8080/studio`**
   * **Visual Asset Patching:** Inspect SPI Flash assets with a visual thumbnail picker and export existing sprites/frames directly as PNGs.
   * **Direct-Slot RMW Flashing:** Replace individual images or animations in place via read-modify-write sector patching—no need to re-upload a full 4 MB binary for small edits.
   * **Gallery Playlist Builder:** Assemble custom still images and multi-frame animations into the SPI Flash Gallery TOC while preserving the `0x3E0000` updater staging slot and `0x3FF000` `SET1` settings sector.

3. **RAZ Settings & Serial Console — `http://<esp-ip>:8080/settings`**
   * **Bridge Mode Switcher:** Switch the ESP32-C6 pins between **`SWD`**, **`Normal Serial`**, **`1-Wire CC1`**, and **`1-Wire CC2`** (kept in sync with Home Assistant).
   * **One-Click Remote Serial Test:** Automatically writes the vape's `SET1` boot flag (`0x3FF000`), reboots the vape, switches the bridge to the selected serial mode, waits for the SWD boot guard, and sends `!PING`.
   * **Vape Flash Settings (`0x3FF000`):** **Read From Vape** decodes the current `SET1` struct into form controls; **Write & Reboot Vape** saves updated brightness, sleep timers, PWM defaults, `TV1`/`TV2` MIC-Auto masks, and 1-Wire/2-Wire boot flags.
   * **One-Click `Sync Time Now`:** Reads your browser's local clock and pushes it to the vape live—either over **SWD** (scanning SRAM for `"RTCSYNC!"` without rebooting) or via **`!TIME`** when in a serial mode.
   * **Local Serial Console:** Quick RPC chips (`!PING`, `!STAT`, `!TIME`, `!MAIN`, `!GALLERY`, `!WAKE`, `!CLR`, `!BL 50`, `!SWD`), custom command input, and live reply polling.

### Home Assistant Integration

The ESPHome node exposes a minimal set of HA entities without polluting Home Assistant with device-specific registers:
* **`select.<node>_bridge_mode`**: Switch between `SWD`, `Normal Serial`, `1-Wire Serial (CC1)`, and `1-Wire Serial (CC2)`.
* **`esphome.<node>_send_serial`**: Action accepting `message` (string); works across 2-Wire and 1-Wire CC1/CC2 (with automatic TX→RX turnaround).
* **`text_sensor.<node>_last_serial_reply`**: Displays the most recent ASCII reply line from the vape.
* **`esphome.raz_serial_rx` Event**: Fires losslessly on every received line (`event.data.line` and `event.data.mode`) for automations or AppDaemon telemetry parsers.

### Useful REST Endpoints (CLI / SSH Automation)

```bash
ESP="http://<esp-ip>:8080"

# Check SWD connection, DPIDR, reset vector, and debug status
curl -s "$ESP/api/diag"

# Switch bridge mode: swd | normal | cc1 | cc2 | swd_force (900 ms CC float-release)
curl -s -X POST "$ESP/api/bridge_mode?mode=normal"

# Send a serial RPC command (use single quotes in bash so '!' isn't expanded)
curl -s -X POST -d '!STAT' "$ESP/api/serial_send"

# Sync RTC time (works in both SWD and Serial modes)
curl -s -X POST "$ESP/api/rtc_sync?y=26&mo=12&d=24&h=12&mi=30&s=0&wd=4"

# Halt CPU (stretches & auto-feeds IWDG) or resume execution
curl -s -X POST "$ESP/api/halt"
curl -s -X POST "$ESP/api/go"
```

### Remote Lockout Recovery

If the vape is left in UART or 1-Wire mode and SWD reports `CONN=0`:
1. **Standard release:** Switch to `Normal Serial` (or `1-Wire CC2`) and send `!SWD` twice, or call `POST /api/bridge_mode?mode=swd_force` (sends `!SWD` and floats both CC pins for 900 ms to trip the 600 ms unplug escape).
2. **Beat rapid 1-Wire re-latch (remote SSH one-liner):** Send `!SWD`, switch to `SWD`, and immediately `/api/halt` before the 150 ms auto-detect timer fires:
   ```bash
   ESP="http://<esp-ip>:8080"; curl -s -X POST "$ESP/api/bridge_mode?mode=cc2"; curl -s -X POST -d '!SWD' "$ESP/api/serial_send"; curl -s -X POST "$ESP/api/bridge_mode?mode=swd"; curl -s -X POST "$ESP/api/halt"; curl -s "$ESP/api/diag"
   ```
3. **Physical fallback:** Hold `PA7` (Button) or `PC15` (`VPSW`) LOW during power-on/reset to pause in `AF0` SWD indefinitely.

---

## Building & Flashing

* **Toolchain:** CMSIS-Toolbox (`cbuild` / `raz-build` / Arm Keil Studio for VS Code) with Arm Compiler 6 (`armclang`), `NSING::N32G031_DFP@1.0.5`, and MicroLIB (`Firmware/keil-mdk/MDK-ARM/ReFlasher.cproject.yml`).
* **Required Sources:** Ensure `n32g031_rtc.c`, `src/settings.c`, and `src/serial_boot.c` are included in `ReFlasher.cproject.yml`, with `output: type: [elf, bin]` generating `out/ReFlasher/RAZ/ReFlasher.bin` and `ReFlasher.axf`.
* **Automated SRAM Copier Audit:** `raz-build` automatically runs `Tools/flash_tools/verify_sram_copier.py` on `ReFlasher.axf` after every build to confirm `sram_spi_to_flash_copier` (`336 B / 512 B max`) contains zero internal Flash calls or `.rodata` pointers.
* **Memory Footprint:** Current build uses **~36.0 KB / 64 KB** Flash and **~5.08 KB / 8 KB** SRAM.
* **Flashing MCU Firmware (`0x08000000`):**
  * **Over USB-TTL Serial:** Trigger `SERIAL FLASH MODE` (10× clicks on Settings or `!BOOT`) and run `Tools/flash_tools/serial_flash.py`.
  * **Over Wi-Fi SWD:** Upload `ReFlasher.bin` via **`http://<esp-ip>:8080/`**, `Tools/flash_tools/myFlasher.py` (port `3336`), or J-Link/OpenOCD (port `3335`).
* **Flashing ESP32-C6 Programmer:** Compile and OTA-update via ESPHome (`esphome run /config/esphome/n32-swd-bridge.yaml`), ensuring `raz_studio_html.h`, `raz_settings_html.h`, and `n32_swd_bridge.h` are listed under `esphome: includes:`.
