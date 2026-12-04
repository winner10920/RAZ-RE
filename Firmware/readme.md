# RAZ-RE Custom Firmware (XD0011 Board Variant)

Custom bare-metal C firmware for repurposing the **XD0011 / XD0011V5** disposable vape PCB as a compact, battery-powered display, sensor, and dual-MOSFET PWM controller with a DMA-backed serial terminal and RPC interface (designed to pair with an ESP32-C6 or other host MCU).

---

## Hardware Target (`XD0011` Variant)

| Subsystem | Specification |
| :--- | :--- |
| **MCU** | Nations Tech **N32G031K8** (ARM Cortex-M0 @ 48 MHz PLL from HSI, 64 KB Flash, 8 KB SRAM) |
| **External Flash** | **4 MB (32 Mbit)** SPI NOR Flash on `SPI2` (e.g., JEDEC ID `0xC46016` / W25Q / GD25Q / Puya variants) |
| **Display** | **128 × 160** RGB565 IPS TFT (ST7735S / NV3029-compatible; observed ID `333025-C00000`) on `SPI1` |
| **Backlight** | Active-LOW PWM on `PA6` (`TIM3_CH1`, 20 kHz, PWM Mode 2) |
| **Power Outputs** | Dual high-side MOSFETs on `PA5` (`TV1`) and `PB8` (`TV2`) with ~25 mΩ $R_{DS(\text{on})}$ and 1:1 voltage-sense dividers (`PA1`, `PA2`) |
| **Power / Charging** | 3.0 V system LDO (`VDD`), LP4086/LP4068 Li-ion charger (`PB0` `ISET`, `PB1` `CHRG`), switched LCD+Flash power rail (`PB4`), low-voltage cutoff (`PA12`) |
| **Host Interface** | Shared SWD (`AF0`) / `USART1` (`AF4`, 115200 8N1) on `PA13`/`PA14` (routed to USB-C `CC1`/`CC2` with onboard 5.1 kΩ pulldowns) |

---

## Current Feature Status

* **Display & Graphics (`nv3029.c`, `dma.c`)**
  * Fast polled 16-bit SPI1 text rendering (`5×8` font) for responsive UI updates.
  * 3-channel ping-pong DMA streaming (`SPI2` Flash → `1 KB` SRAM double buffer → `SPI1` LCD) for icons, full-screen images, and animations directly from external SPI Flash.
* **Smoothed Ratiometric Telemetry (`adc.c`, `voltage_monitor.c`)**
  * Built strictly on N32G031 StdPeriph `ADC` symbols (`0x40020800` AHB base) with hardware self-calibration.
  * Uses 239.5-cycle sampling, channel-switch settling discards, an 18-sample trimmed mean (dropping min/max to cancel 20 kHz backlight ripple), and Q3 EMA smoothing ($\alpha = 1/8$).
  * Measures live `VDD` and `VBAT` ratiometrically against the internal `1.20 V` bandgap (`VREFINT`), plus `PA0`, `TV1`/`TV2` sense taps, and internal die temperature.
* **Button Engine (`button.c`)**
  * Uses polled **`TIM6`** (1 ms timebase, no IRQ) + `EXTI7` (`PA7`) for debounced press duration, short/long/very-long holds, and 1–5 multi-click detection without blocking `TIM1`/`TIM8` or `LPTIM`.
* **Independent Dual-MOSFET PWM (`mosfet_pwm.c`)**
  * `PA5` (`TIM8_CH1`, `AF3`) and `PB8` (`TIM1_CH3`, `AF5`) run at independent frequencies (`10 Hz–100 kHz`) and glitch-free `0–100%` duty cycles.
* **Serial Terminal & `!` RPC Engine (`serial_rpc.c`)**
  * Dedicated `DMA_CH1` (circular RX) and `DMA_CH2` (TX) on `USART1` (`PA13`/`PA14`) — completely isolated from LCD/Flash DMA (`DMA_CH3/4/5`).
  * Plain text lines auto-scroll on a 21×20 TFT terminal; lines prefixed with `!` execute RPC commands.
  * Includes a **3-second SWD boot guard** (and `!SWD` command) so the board never locks out reflashing.
* **Zero-Backfeed Sleep & Watchdog (`sleep_wake.c`, `iwdg.c`)**
  * Cuts the switched LCD+Flash rail (`PB4` HIGH) and drives all SPI/LCD/analog/spare pins LOW before entering **STOP mode**, preventing ESD-diode backfeed.
  * `LPTIM` (`EXTI23`) wakes every 10 s to feed the optional 20 s `IWDG` (with automatic `DBG_CTRL.IWDGSTP` freeze during SWD halts).
* **Removed Legacy Flasher (`flashScreen`)**
  * On-device SPI Flash read/write mode (`flashScreen()` and its 4 KB staging buffer) has been removed in favor of external ESP32-C6 SWD Wi-Fi flashing, freeing >3 KB of SRAM.

---

## Program Flow

```text
Power-On / Reset
  │
  ▼
setup()
  ├─ Check PC15 (VPSW): if held LOW at boot, pause indefinitely for safe SWD recovery
  ├─ Enable LCD+Flash rail (PB4 LOW) & LV Cutoff (PA12 HIGH); hold MOSFETs OFF
  ├─ VoltageMonitor_Init()  ──► ADC clocks, calibration, VREFINT, Temp sensor
  ├─ dma_init() / sFLASH_Init() / LCD_init() / PWM_Init(20 kHz, 50%)
  ├─ MosfetPWM_Init()       ──► TIM8 (PA5) & TIM1 (PB8) configured at 0% (OFF)
  ├─ Button_Init()          ──► TIM6 1 ms polled tick
  └─ SleepWake_Init(10 s)   ──► EXTI3 (MIC), EXTI7 (BTN), LPTIM (10 s wake)
  │
  ▼
main()
  ├─ Verify SPI2 Flash JEDEC ID (up to 3 retries)
  ├─ Optional IWDG_Init(20000 ms) if ENABLE_IWDG == 1
  └─ Enter mainScreen() (mainran == 1)  [mainran == 3 runs LCD_animation()]
        │
        ▼
  mainScreen() non-blocking loop:
   1. Feed IWDG (if enabled) & run Button_Update()
   2. Service SerialRPC_ServiceBootGuard(115200, 3000 ms):
        ├─ First 3 s (or while debugger attached / PA7 held): PA13/PA14 stay AF0 (SWD)
        └─ After 3 s: switches PA13/PA14 to AF4 (USART1), clears to terminal, sends "OK READY"
   3. Poll SerialRPC_Poll():
        ├─ Plain text ──► Print & auto-scroll on 21×20 TFT terminal
        └─ '!' prefix ──► Execute RPC command & reply over DMA_CH2
   4. Check SleepWake_CheckTimeout() (10 s inactivity):
        ├─ Power down LCD, Flash rail (PB4 HIGH), ADC, SPI1/2, PWM, and zero-backfeed pins
        ├─ If SWD/UART active ──► Rail-Off Light Sleep (__WFI)
        └─ Standalone battery ──► STOP Mode (wakes on PA7, PA3, PA14 SWCLK, or 10 s LPTIM)
            └─ On wake: feed IWDG, restore 48 MHz PLL & peripherals, resume loop
   5. Every 150 ms (non-blocking TIM6 check):
        ├─ Always run VoltageMonitor_UpdateReadings() (keeps !STAT telemetry live)
        └─ If SerialRPC is inactive: redraw local telemetry dashboard on TFT

Shared SWD (`AF0`) / `USART1` (`AF4`, 115200 8N1) on `PA13`/`PA14` (routed to USB-C `CC1`/`CC2` with onboard 5.1 kΩ pulldowns) |

```

Verified Pinout (XD0011)

## GPIOA

| Pin | Mode / AF | Signal | Function / Notes |
|---|---|---|---|
| PA0 | Analog (ADC_CH_0) | PA0 | Spare analog input |
| PA1 | Analog (ADC_CH_1) | TV1_SENSE | MOSFET 1 output sense (1:1 divider) |
| PA2 | Analog (ADC_CH_2) | TV2_SENSE | MOSFET 2 output sense (1:1 divider) |
| PA3 | Input (Pull-Down, EXTI3) | MIC | Airflow / puff sensor (active-HIGH, STOP wake) |
| PA4 | Output PP (LOW) | NC | Spare / unused |
| PA5 | AF3 (TIM8_CH1) | TV1 | High-side MOSFET Ch 1 (active-HIGH PWM) |
| PA6 | AF2 (TIM3_CH1) | LCD_BL | LCD Backlight PWM (20 kHz, active-LOW) |
| PA7 | Input (Pull-Up, EXTI7) | BUTTON | Tactile button (active-LOW, STOP wake) |
| PA8 | Output PP (HIGH) | FLASH_CS | SPI2 Flash chip select (active-LOW) |
| PA9 | SPI2 AF | FLASH_SCK | SPI2 Flash clock |
| PA10 | SPI2 AF | FLASH_MISO | SPI2 Flash MISO |
| PA11 | SPI2 AF | FLASH_MOSI | SPI2 Flash MOSI |
| PA12 | Output PP (HIGH) | LV_CUTOFF_EN | Low-voltage cutoff enable (LOW in STOP) |
| PA13 | AF0 → AF4 | SWDIO / USART1_RX | SWD Data at boot → UART RX (USB-C CC1) |
| PA14 | AF0 (EXTI14) → AF4 | SWCLK / USART1_TX | SWD Clock at boot → UART TX (USB-C CC2) |
| PA15 | Output PP (HIGH) | LCD_CS | SPI1 LCD chip select (active-LOW) |

## GPIOB & GPIOC

| Pin | Mode / AF | Signal | Function / Notes |
|---|---|---|---|
| PB0 | Output PP (LOW) | LP4086_ISET | Charger control (LOW = charge enabled, HIGH = pause) |
| PB1 | Input (Pull-Up) | LP4086_CHRG | Charger status (active-LOW = charging) |
| PB2 | Analog (ADC_CH_10) | BATT_V_DIV | Battery voltage monitor (1:1 divider) |
| PB3 | AF0 (SPI1_SCK) | LCD_SCK | SPI1 LCD clock |
| PB4 | Output OD (LOW) | LCD_FLASH_PWR_EN | Switched LCD + Flash rail (LOW = ON, Hi-Z = OFF) |
| PB5 | AF0 (SPI1_MOSI) | LCD_MOSI | SPI1 LCD data (half-duplex during boot ID read) |
| PB6 | Output PP (HIGH) | LCD_RST | LCD hardware reset (active-LOW) |
| PB7 | Output PP (HIGH) | LCD_DC | LCD Data/Command select (LOW = cmd, HIGH = data) |
| PB8 | AF5 (TIM1_CH3) | TV2 | High-side MOSFET Ch 2 (active-HIGH PWM) |
| PC14 | Input (Pull-Up) | FSLP | Spare pad (driven LOW in STOP to prevent leakage) |
| PC15 | Input (Pull-Up) | VPSW | Boot-pause recovery pad (hold LOW at boot to pause) |


Internal ADC channels: ADC_CH_12 = die temperature sensor (V25 = 1300 mV, 3.9 mV/°C), ADC_CH_13 = 1.20 V internal VREFINT.


## Hardware Resource Allocation

| Resource | Assignment | Notes |
|---|---|---|
| DMA_CH1 | USART1_RX | Circular 128–256 B RX ring buffer (VERY_HIGH priority) |
| DMA_CH2 | USART1_TX | Non-blocking RPC replies |
| DMA_CH3 | SPI1_TX | LCD pixel/command streaming |
| DMA_CH4 / CH5 | SPI2_RX / SPI2_TX | External 4 MB SPI Flash DMA reads |
| TIM1 | MOSFET Ch 2 (PB8) | Independent advanced PWM (TIM1_CH3, AF5) |
| TIM3 | LCD Backlight (PA6) | 20 kHz PWM Mode 2 (TIM3_CH1, AF2) |
| TIM6 | Button Timebase | 1 kHz polled counter (no IRQ; zero LPTIM conflict) |
| TIM8 | MOSFET Ch 1 (PA5) | Independent advanced PWM (TIM8_CH1, AF3) |
| LPTIM | STOP Wakeup | LSI-clocked 10 s periodic wake (EXTI23) for IWDG |


## Serial Terminal & ! RPC Reference

Connect a 3.3 V host MCU (such as a XIAO ESP32-C6) at 115200 baud, 8N1:
 * Board PA14 (TX) → Host RX
 * Board PA13 (RX) → Host TX
 * GND ↔ GND (optional 1 kΩ series resistors prevent backfeeding during STOP mode)
Any line without a leading ! prints directly to the 21×20 auto-scrolling TFT terminal. Commands begin with ! and terminate with \n:

| Command | Example | Description |
|---|---|---|
| !PING | !PING | Replies OK PONG |
| !CLR [hex565] | !CLR 0000 | Clears screen and resets terminal cursor |
| !COLOR fg [bg] | !COLOR 07E0 0000 | Sets terminal foreground / background RGB565 colors |
| !TXT x y sc fg bg text | !TXT 0 0 2 FFFF 0000 Hi | Draws positioned text on LCD |
| !RECT x y w h hex565 | !RECT 10 10 40 20 F800 | Draws a filled rectangle |
| !IMG x y w h hex_addr | !IMG 0 0 128 160 000000 | Streams an RGB565 asset from SPI2 Flash via DMA |
| !BL duty | !BL 75 | Sets backlight PWM brightness (0–100%) |
| !PWM ch freq duty | !PWM 1 20000 50 | Sets MOSFET 1 (PA5), 2 (PB8), or 0 (both); freq=0 keeps current frequency |
| !STAT | !STAT | Replies OK BAT=... PCT=... VDD=... TMP=... MIC=... CHRG=... BTN=... |
| !WAKE / !SLEEP | !WAKE | Resets inactivity timer or enters light sleep |
| !SWD | !SWD | Releases PA13/PA14 back to AF0 SWD for reflashing |


> Hardware safety note: Add Schottky flyback diodes across any inductive load (motors, pumps, solenoids) driven by PA5/PB8, and use current limiting when driving high-power LEDs directly from Li-ion battery voltage.
>
> 
Building & Flashing
 * Toolchain: CMSIS-Toolbox (csolution / Arm Keil Studio for VS Code) with Arm Compiler 6 (armclang), NSING::N32G031_DFP@1.0.5, and MicroLIB (cproject.yml).
 * Output Binary: Add output: type: [elf, bin] in cproject.yml to generate the raw binary in out/<Project>/<Target>/.
 * Flash Address: Flash the .bin image to 0x08000000 via SWD (J-Link, OpenOCD, or ESP32-C6 SWD bridge).
 * Recovery: If UART mode (AF4) prevents attaching over SWD, either send !SWD\n, connect within the 3-second boot window, or hold PA7 (Button) or PC15 (VPSW) LOW during reset.


