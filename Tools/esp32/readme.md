# N32G031 Wi-Fi SWD Programmer & Serial Bridge (ESP32-C6 / ESPHome)

A standalone, ESPHome-based wireless SWD debugger, 4 MB external SPI Flash programmer, multi-mode UART bridge, and web UI built on an **ESP32-C6** (or ESP32-C3). It plugs directly into a modified **XD0011** board's USB-C port (using `CC1`/`CC2` for SWD and shared Serial) and exposes local web tools, an OpenOCD `remote_bitbang` server, a high-speed binary RPC port, and Home Assistant controls over Wi-Fi.

---

## Architecture & Network Ports

The firmware (`n32_swd_bridge.h`) runs four FreeRTOS tasks protected by a recursive SWD bus mutex (`swd_mutex`) so Web, OpenOCD, RPC, and Home Assistant polling never collide:

| Service | TCP Port | Task | Purpose |
| :--- | :---: | :--- | :--- |
| **Web UI & REST API** | **`8080`** | `swd_web` | Hosts `/`, `/studio`, `/settings`, binary memory/SPI dumpers, serial console, and JSON APIs |
| **Binary SWD RPC** | **`3336`** | `swd_rpc` | High-speed binary protocol for Python flashing scripts (`myFlasher.py`) |
| **OpenOCD Bitbang** | **`3335`** | `swd_bb` | Standard OpenOCD `remote_bitbang` TCP server for GDB and CLI debugging |
| **WDT Keepalive** | — | `swd_wdt` | Feeds the N32G031 `IWDG` every 1.5 s while the target CPU is held halted |
| **ESPHome Native API** | **`6053`** | ESPHome | Home Assistant entities, `Bridge Mode` selector, `send_serial` action, and RX events |

---

## Hardware Build & Wiring

### Bill of Materials

* **1× ESP32-C6** board (e.g., Seeed Studio XIAO ESP32-C6; ESP32-C3 also works)
* **1× USB-C breakout** (female receptacle or male plug wired to your target board's USB-C port, exposing `CC1`, `CC2`, `GND`, and optional `VBUS`)
* **2× 100 Ω resistors** (series protection on `SWDIO`/`CC1` and `SWCLK`/`CC2`)
* *(Optional, for 1-Wire Serial RX)* **2× 1 kΩ resistors** (pull-ups to `3.3 V` or two spare ESP32-C6 GPIOs)

### Pinout & Wiring Diagram

Default pins passed to `n32_swd::start_bridge(swclk_gpio, swdio_gpio, nrst_gpio)` are `SWCLK = GPIO6`, `SWDIO = GPIO7`, and `NRST = GPIO4` (pass `-1` if `NRST` is not wired).

| ESP32-C6 Pin | Series Resistor | USB-C Pin | N32G031 Pin | Functions |
| :--- | :---: | :--- | :--- | :--- |
| **`GPIO7`** (`SWDIO`) | **100 Ω** | **`CC1`** | **`PA13`** | SWD Data (`AF0`) / ESP TX → Vape RX (2-Wire) / 1-Wire CC1 |
| **`GPIO6`** (`SWCLK`) | **100 Ω** | **`CC2`** | **`PA14`** | SWD Clock (`AF0`) / ESP RX ← Vape TX (2-Wire) / 1-Wire CC2 |
| **`GPIO4`** (`NRST`, opt.) | — | *(Test pad)* | `NRST` | Optional hardware reset (not routed to USB-C on stock XD0011) |
| **`GND`** | — | **`GND`** | **`GND`** | Common reference ground |
| **`5V` (optional)** | — | **`VBUS`** | Charger IN | Powers/charges the vape battery during unattended remote testing |

> **Pin selection warning:** Avoid ESP32-C6 strapping pins (such as `GPIO15`) for SWD or pulled-up lines, as external pull-ups/pull-downs on strapping pins can prevent the ESP32-C6 from booting normally.

### Resistor Sizing Notes (SWD vs. 1-Wire Serial)

Stock XD0011 boards have **5.1 kΩ pulldown resistors** on both `CC1` (`PA13`) and `CC2` (`PA14`):

| Wiring Setup | Slow SWD (~500 kHz) | Fast SWD (~1.7 MHz) | 2-Wire Serial | 1-Wire CC1/CC2 RX |
| :--- | :---: | :---: | :---: | :---: |
| **100 Ω series only** (baseline) | Yes | Yes | Yes | No (`~0.34 V` idle) |
| **1 kΩ series only** | Yes | No (slow RC edge) | Yes | No (`~0.33 V` idle) |
| **100 Ω series + 1 kΩ pull-up to 3.3 V** | Yes | Yes | Yes | **Yes** (`~2.76 V` idle / `~0.30 V` LOW) |

* **Always keep the 100 Ω series resistors** (never replace them with 1 kΩ series resistors). They limit contention current without rounding off `1.7 MHz` SWD edges (~18 ns rise/fall).
* **For 1-Wire CC1/CC2 Serial:** Because the ESP32-C6's ~45 kΩ internal pull-up cannot overcome the vape's 5.1 kΩ pulldown during RX turnaround, add **1 kΩ pull-ups** to the CC lines:
  * *Best:* Wire two spare ESP32-C6 GPIOs through 1 kΩ resistors to `CC1`/`CC2` (float them in SWD/2-Wire, drive only the active channel HIGH in 1-Wire).
  * *Alternative:* Tie fixed 1 kΩ pull-ups from `3.3 V` to `CC1`/`CC2` and drive the inactive CC line LOW in firmware (draws ~0.54 mA/line idle).

---

## Initial Setup (ESPHome)

### 1. Required File Layout

Place the YAML and custom headers inside your ESPHome config directory:

```text
/config/esphome/
├── n32-swd-bridge.yaml
└── components/
    ├── n32_swd_bridge.h       # SWD bitbang, SRAM SPI loader, UART bridge, TCP/HTTP servers
    ├── raz_studio_html.h      # Embedded HTML/JS for /studio (Image & Animation Studio)
    └── raz_settings_html.h    # Embedded HTML/JS for /settings (Settings, RTC & Serial Console)
```

### 2. Essential YAML Configuration

Use the **ESP-IDF** framework (tested with ESP-IDF `5.5.x` and ESPHome `2026.x`) with increased lwIP sockets so the web UI, ESPHome API, OpenOCD, and RPC tasks can stay open concurrently:

```yaml
substitutions:
  swclk_pin: "6"
  swdio_pin: "7"
  nrst_pin: "4" # Set to "-1" if NRST is not connected

esphome:
  name: n32-swd-bridge
  includes:
    - components/raz_studio_html.h
    - components/raz_settings_html.h
    - components/n32_swd_bridge.h
  on_boot:
    priority: -100
    then:
      - lambda: |-
          n32_swd::start_bridge(${swclk_pin}, ${swdio_pin}, ${nrst_pin});

esp32:
  board: esp32-c6-devkitc-1
  framework:
    type: esp-idf
    sdkconfig_options:
      CONFIG_LWIP_MAX_SOCKETS: "22"
```

### 3. Home Assistant Entities, Actions & Serial Reply Bridge

Add these sections to `n32-swd-bridge.yaml` to control the bridge mode, send serial commands, and receive replies in Home Assistant:

```yaml
api:
  actions:
    - action: send_serial
      variables:
        message: string
      then:
        - lambda: |-
            n32_swd::bridge_send_serial(message);

select:
  - platform: template
    id: bridge_mode_select
    name: "Bridge Mode"
    optimistic: false
    restore_value: false
    initial_option: "SWD"
    options:
      - "SWD"
      - "Normal Serial"
      - "1-Wire Serial (CC1)"
      - "1-Wire Serial (CC2)"
    set_action:
      - lambda: |-
          n32_swd::bridge_set_mode(n32_swd::bridge_mode_from_name(x));
          id(bridge_mode_select).publish_state(n32_swd::bridge_mode_name());

text_sensor:
  - platform: template
    id: serial_rx_sensor
    name: "Last Serial Reply"
    icon: "mdi:console-line"

script:
  - id: publish_serial_reply
    mode: single
    parameters:
      line: string
      mode: string
    then:
      - text_sensor.template.publish:
          id: serial_rx_sensor
          state: !lambda 'return line;'
      - homeassistant.event:
          event: esphome.raz_serial_rx
          data:
            line: !lambda 'return line;'
            mode: !lambda 'return mode;'

interval:
  - interval: 50ms
    then:
      - lambda: |-
          if (n32_swd::bridge_mode_sync_needed) {
            n32_swd::bridge_mode_sync_needed = false;
            id(bridge_mode_select).publish_state(n32_swd::bridge_mode_name());
          }
          n32_swd::bridge_poll_serial_rx();
          std::string rx_line;
          if (n32_swd::bridge_pop_rx_line(rx_line)) {
            id(publish_serial_reply)->execute(rx_line, n32_swd::bridge_mode_name());
          }
```

### 4. First-Time Flash & OTA Updates

1. **Initial USB flash:** Connect the ESP32-C6 to your workstation over USB and run:
   ```bash
   esphome run /config/esphome/n32-swd-bridge.yaml
   ```
2. **Verify boot:** Watch the ESPHome serial log for `Web Flasher + UART RPC UI listening on http://0.0.0.0:8080/` and note the assigned IP address.
3. **Verify target connection:** Plug the XD0011 target into the breakout, open `http://<esp-ip>:8080/`, and click **Run SWD Diagnostics**. A healthy connection returns `CONN=1 DPIDR=0x0BB11477` with valid `FLASH[0]` and `RESET_VEC` readback.
4. **Subsequent updates:** All future firmware updates to the ESP32-C6 can be pushed wirelessly over Wi-Fi OTA with `esphome run`.

---

## Web Interfaces (Port `8080`)

> **Browser Tip:** Always browse directly to **`http://<esp-ip>:8080`** (same-origin HTTP) on desktop or Android Chrome to avoid CORS and Private Network Access (PNA) restrictions.

### 1. Main Flasher & Dumper — `http://<esp-ip>:8080/`

* **Internal 64 KB MCU Flash & 8 KB SRAM:**
  * One-click backups: **Download 64KB Flash** (`/dump_flash.bin`), **Download 8KB SRAM** (`/dump_sram.bin`), or **Download Custom Region** (`/dump_custom.bin?addr=...&len=...`).
  * **Unlock, Mass Erase & Flash MCU:** Uploads a `.bin` firmware image (up to 64 KB) to `0x08000000` in 1 KB chunks, re-locks the FMC, resets the target, and resumes execution.
* **External 4 MB SPI Flash (Zero-Mod SRAM Loader):**
  * Injects a 156-byte ARMv6-M Thumb-1 SPI Mode-0 driver into target SRAM (`0x20000000`) without modifying internal MCU flash.
  * **Probe JEDEC ID** automatically detects swapped `PA10`/`PA11` (`MISO`/`MOSI`) wiring and reads chip capacity.
  * **Download 4MB SPI** streams the full external NOR image; **Upload to SPI Flash** streams `.bin` files in 16 KB batches (`4 × 4 KB` sectors) with automatic DAP/loader recovery, 5× HTTP retries, and Browser Screen Wake Lock.
* **SWD Speed & Control:**
  * Toggle **Slow (~500 kHz, 1 µs delay)** vs. **Fast (~1.7 MHz, 0 µs delay)**.
  * **Halt CPU (+Feed WDT)** halts the core, stretches `IWDG` to ~35 s, and starts the 1.5 s background feeder.
  * **Run (Go)**, **Unlock FMC**, **Reset MCU**, **Run SWD Diagnostics**, and quick UART RPC / **`!SWD → Recover SWD`** controls.

### 2. RAZ Image & Animation Studio — `http://<esp-ip>:8080/studio`

* Connects directly to `/api/spi_init`, `/api/spi_read_sector`, `/api/spi_write_sector`, and `/api/spi_finish`.
* Lets you inspect SPI Flash assets with live visual thumbnails, export existing sprites/animations to PNG, patch individual asset slots in place (read-modify-write), and build custom **Gallery TOC** playlists without overwriting the `0x3FF000` `SET1` settings sector.

### 3. RAZ Settings & Serial Console — `http://<esp-ip>:8080/settings`

* **Programmer Bridge Mode:** One-click switching between **SWD**, **Normal Serial**, **1-Wire CC1**, and **1-Wire CC2** (automatically stays synced with Home Assistant's `Bridge Mode` select).
* **One-Click Remote Serial Test:** Writes the target's `SET1` boot flag (`0x3FF000`), reboots the vape, flips the bridge pins to the chosen serial mode, waits 3.6 s for the SWD boot guard, and runs `!PING`.
* **Vape Flash Settings (`0x3FF000`):** **Read From Vape** decodes the persistent `SET1` block into dropdowns; **Write & Reboot Vape** saves updated brightness, sleep timers, PWM defaults, and 1-Wire/2-Wire boot flags.
* **Sync Time Now:** Pushes your browser's local date/time to the vape's hardware RTC—scanning SRAM for the `"RTCSYNC!"` mailbox when in **SWD** mode (zero reboot) or sending `!TIME` when in a **Serial** mode.
* **Serial Test Console:** Quick RPC chips (`!PING`, `!STAT`, `!TIME`, `!WAKE`, `!CLR`, `!BL 50`, `!SWD`), custom command bar, and live RX reply polling.

---

## OpenOCD & GDB Debugging (Port `3335`)

The bridge implements OpenOCD's standard `remote_bitbang` protocol on TCP port **`3335`**.

### Sample `n32g031_wifi.cfg`

```tcl
adapter driver remote_bitbang
remote_bitbang host 192.168.0.196
remote_bitbang port 3335

transport select swd
adapter speed 500

set CHIPNAME n32g031
source [find target/stm32f0x.cfg]

proc n32_unlock_flash {} {
    mww 0x40022004 0x45670123
    mww 0x40022004 0xCDEF89AB
    mww 0x4002200C 0x00000034
    mdw 0x40022010
}
```

### Running OpenOCD

```bash
openocd -f n32g031_wifi.cfg
```

While OpenOCD is running:
* The **`Wi-Fi Debugger Active`** binary sensor in Home Assistant turns **ON** and pauses local SWD polling (and exits UART mode back to SWD automatically).
* Attach **`arm-none-eabi-gdb`** to **`localhost:3333`** for breakpoints, stepping, and symbol inspection.
* Or **`telnet localhost 4444`** to run interactive commands over Wi-Fi:
  * Halt the core: `reset halt`
  * Inspect internal Flash: `mdw 0x08000000 16`
  * Unlock the N32G031 Flash Controller: `n32_unlock_flash`
  * Run custom flash programming or RAM-loading Tcl scripts.

---

## High-Speed Binary RPC (Port `3336` / `myFlasher.py`)

TCP port **`3336`** provides a compact binary protocol for fast automated flashing from Python (`Tools/flash_tools/myFlasher.py`), bypassing HTTP and bitbang overhead.

**Packet Format:**
* **Request Header (9 bytes, little-endian):** `[uint8 cmd][uint32 addr][uint32 len]` + optional `len`-byte payload.
* **Response Header (5 bytes, little-endian):** `[uint8 status (0=OK, 1=ERR)][uint32 data_len]` + optional `data_len`-byte payload.

| Cmd | Operation | Payload / Response |
| :---: | :--- | :--- |
| `0x01` | Connect & Init DAP | Returns 4-byte `DPIDR` |
| `0x02` | Halt Core + Stretch IWDG | Status only |
| `0x03` | Run Core (`DHCSR_RUN`) | Status only |
| `0x04` | Reset Target (`AIRCR_SYSRESET`) | Status only |
| `0x05` | Unlock Internal Flash FMC | Status only |
| `0x06` | Mass Erase Internal Flash | Status only |
| `0x10` | Read Memory Block (`len ≤ 4096`) | Returns `len` bytes from `addr` |
| `0x11` | Write Memory Block (`len ≤ 4096`) | Writes `len` bytes to `addr` |
| `0x12` | Program Internal Flash (`len ≤ 4096`) | Programs `len` bytes at `addr` (skips `0xFFFFFFFF` words) |

---

## Home Assistant Usage

* **Switch Modes:** Change `select.n32_swd_bridge_bridge_mode` between `SWD`, `Normal Serial`, `1-Wire Serial (CC1)`, and `1-Wire Serial (CC2)`.
* **Send Serial Commands:** Call action `esphome.n32_swd_bridge_send_serial` with `message: "!STAT"` (or any `!` RPC / plain-text line). Works identically in 2-Wire and 1-Wire modes.
* **Receive Replies:**
  * **Dashboard:** Display `text_sensor.n32_swd_bridge_last_serial_reply` for the latest response line.
  * **Automations / AppDaemon (Lossless):** Subscribe to the **`esphome.raz_serial_rx`** event (`event.data.line` and `event.data.mode`) to capture every line, including repeated `"OK"` replies, or parse `!STAT` battery/temperature telemetry into HA sensors.

---

## REST API Quick Reference (CLI / SSH)

```bash
ESP="[http://192.168.0.196:8080](http://192.168.0.196:8080)"

# Status & SWD diagnostics
curl -s "$ESP/api/status"
curl -s "$ESP/api/diag"

# Toggle Slow (500 kHz) / Fast (1.7 MHz) SWD clock
curl -s -X POST "$ESP/api/fast_mode"

# Halt (+auto-feed WDT), Run, or Reset target
curl -s -X POST "$ESP/api/halt"
curl -s -X POST "$ESP/api/go"
curl -s -X POST "$ESP/api/reset"

# Switch bridge mode: swd | normal | cc1 | cc2 | swd_force (900ms CC float-release)
curl -s -X POST "$ESP/api/bridge_mode?mode=normal"

# Send serial command (always single-quote '!' in bash to prevent history expansion)
curl -s -X POST -d '!PING' "$ESP/api/serial_send"
curl -s -X POST -d '!STAT' "$ESP/api/serial_send"

# Sync hardware RTC (auto-uses SWD SRAM mailbox in SWD mode or !TIME in Serial mode)
curl -s -X POST "$ESP/api/rtc_sync?y=26&mo=12&d=9&h=21&mi=45&s=0&wd=3"

# Backups
curl -s -o flash_64k.bin    "$ESP/dump_flash.bin"
curl -s -o sram_8k.bin      "$ESP/dump_sram.bin"
curl -s -o spiflash_4m.bin  "$ESP/dump_spiflash.bin"
```

---

## Troubleshooting & Remote Recovery

* **`CONN=0` / `DPIDR=0x00000000` (Target Offline):**
  1. Target may be in UART or 1-Wire mode (`PA13`/`PA14` remuxed to `AF4`). Run forced release:
     ```bash
     curl -s -X POST "http://<esp-ip>:8080/api/bridge_mode?mode=swd_force"
     ```
  2. If the vape re-latches 1-Wire mode immediately after SWD connects, send `!SWD`, switch to `SWD`, and immediately halt the core in one line (try `mode=normal` if `mode=cc2` misses):
     ```bash
     ESP="http://<esp-ip>:8080"; curl -s -X POST "$ESP/api/bridge_mode?mode=cc2"; curl -s -X POST -d '!SWD' "$ESP/api/serial_send"; curl -s -X POST "$ESP/api/bridge_mode?mode=swd"; curl -s -X POST "$ESP/api/halt"; curl -s "$ESP/api/diag"
     ```
  3. Physical fallback: hold `PA7` (Button) or `PC15` (`VPSW`) LOW during power-on/reset to pause in `AF0` SWD.
* **`JEDEC=0x000000` when probing/reading SPI Flash:**
  * Verify `GET /api/diag` returns `CONN=1` first. If using Fast SWD over a long USB-C cable, toggle back to **Slow (500 kHz)** and retry **Probe JEDEC ID**.
* **No reply in `1-Wire Serial (CC1)` / `(CC2)`:**
  * Confirm an external **1 kΩ pull-up** is present on the active CC line (100 Ω series resistors alone cannot pull above the vape's 5.1 kΩ CC pulldown during RX).
* **Upload stalls on Android phone:**
  * Open `http://<esp-ip>:8080` directly (not via HTTPS proxy) and keep the tab foregrounded so the Screen Wake Lock stays active during 4 MB SPI uploads.

---
---

# N32G031 156-Byte SRAM SPI Mode-0 Loader (`SPI_SRAM_LOADER`)

A zero-modification, hand-assembled **ARMv6-M Thumb-1** applet (`78 × uint16_t` = **156 bytes**) injected directly into the N32G031K8's 8 KB SRAM over SWD. It turns the target MCU into a high-speed SPI Mode-0 coprocessor controlled through a shared SRAM mailbox—allowing full 4 MB external SPI NOR Flash dumps, sector patching, and JEDEC probing without ever erasing or modifying the target's internal 64 KB MCU Flash.

---

## Why Use an SRAM Loader?

External SPI Flash chips on boards like the XD0011 are wired strictly to the N32G031 (`PA8–PA11`), not to the USB-C port. Reading or writing 4 MB by toggling N32G031 GPIO registers directly over SWD from an ESP32 requires dozens of SWD transactions per bit (~30–60+ minutes for 4 MB).

By injecting a 156-byte native Thumb-1 stub into target SRAM:
* **Local SPI clocking:** The N32G031 clocks all 8 bits of each byte locally in tight register loops while the ESP32 transfers 4 KB blocks in burst auto-increment SWD reads/writes (`CSW_SIZE_32BIT_INC`).
* **Zero internal Flash wear:** Stock or custom MCU firmware at `0x08000000` is completely untouched; a single `AIRCR.SYSRESETREQ` restores normal operation when done.
* **Watchdog-safe:** The stub continuously reloads the N32G031 `IWDG` (`0x40003000 ← 0xAAAA`) while idling between host commands.

---

## 8 KB SRAM Memory Map (`0x20000000 – 0x20001FFF`)

| Address Range | Size | Purpose |
| :--- | :---: | :--- |
| `0x20000000 – 0x2000009B` | 156 B | `SPI_SRAM_LOADER` Thumb-1 executable code + 12-byte literal pool |
| `0x20000400 – 0x20000427` | 40 B | **Mailbox header & GPIO pin config** (`SRAM_LOADER_MB_ADDR`) |
| `0x20000428 – 0x20000437` | 16 B | **`TX1` command/address buffer** (e.g., `0x03`/`0x02`/`0x20` + 24-bit SPI address) |
| `0x20000440 – 0x2000044F` | 16 B | **Scratch buffer** for `0x9F` (JEDEC) & `0x05` (RDSR) so the 4 KB buffer stays intact |
| `0x20000800 – 0x200017FF` | 4096 B | **4 KB sector staging buffer** (`SRAM_LOADER_BUF_ADDR`, matches NOR erase sector) |
| `0x20001FFC` (growing down) | ~2 KB free | **Main Stack Pointer (`MSP`)** — stub only pushes 12 bytes (`{R6, R7, LR}`) |

### Mailbox Struct Layout (`0x20000400`)

| Offset | Field | Written By | Description |
| :---: | :--- | :--- | :--- |
| `+0x00` | `cmd` | Host → `1`, MCU → `0` | **Doorbell flag:** Host writes `1` to start transaction; MCU writes `0` when `CS` returns HIGH |
| `+0x04` | `tx1_len` | Host | Byte count to transmit from `0x20000428` (`TX1` opcode/address) |
| `+0x08` | `tx2_len` | Host | Byte count to transmit from `data_ptr` (e.g., 256-byte page program payload) |
| `+0x0C` | `rx_len` | Host | Byte count to clock in (sending `0xFF` dummy bytes) and store at `data_ptr` |
| `+0x10` | `data_ptr` | Host | Target SRAM address for `TX2` or `RX` (typically `0x20000800` or scratch `0x20000440`) |
| `+0x14` | `cs_mask` | Host | Bitmask for `CS` pin (e.g., `1 << 8` for `PA8`) |
| `+0x18` | `sck_mask` | Host | Bitmask for `SCK` pin (e.g., `1 << 9` for `PA9`) |
| `+0x1C` | `mosi_mask` | Host | Bitmask for `MOSI` pin (e.g., `1 << 11` for `PA11`, or `1 << 10` if swapped) |
| `+0x20` | `miso_mask` | Host | Bitmask for `MISO` pin (e.g., `1 << 10` for `PA10`, or `1 << 11` if swapped) |
| `+0x24` | `gpio_base` | Host | Peripheral base address of the GPIO port (e.g., `0x40010800` for `GPIOA`) |

---

## Execution Lifecycle

### 1. Boot & Injection (`spi_loader_boot` on ESP32-C6)
1. **Halt & Stretch WDT:** Halts the Cortex-M0 via `DHCSR` and sets the `IWDG` prescaler/reload to maximum (~35 s on 30 kHz LSI).
2. **Upload Stub:** Zeroes the mailbox header and writes the 156-byte binary into `0x20000000`.
3. **Configure Target Hardware Over SWD:** Enables `GPIOA`/`GPIOB` clocks in `RCC->APB2PCLKEN`, drives `PB4` (`LCD_FLASH_PWR_EN`) LOW to power up the SPI Flash rail, configures `PA8–PA11` as push-pull outputs + pull-up input, waits 15 ms for power stabilization, and populates `pin_cfg` (`+0x14..+0x24`).
4. **Hijack CPU Context (`DCRSR`/`DCRDR`):**
   * `Reg 20` (`PRIMASK`) = `0x00000001` — **masks all peripheral IRQs** so stock firmware ISRs in internal Flash cannot preempt the SRAM stub.
   * `R13` (`SP`) & `R17` (`MSP`) = `0x20001FFC`.
   * `R15` (`PC`) = `0x20000000` (loader entry point).
   * `R16` (`xPSR`) = `0x01000000` (sets the mandatory ARMv6-M Thumb `T` bit).
5. **Release Core & Auto-Detect Pins:** Writes `DHCSR_RUN`, issues `0xAB` (Wake) and `0x9F` (Read JEDEC ID). If JEDEC returns `0x000000` or `0xFFFFFF`, the host reconfigures `PA10`/`PA11` swapped and updates `pin_cfg` in SRAM—no stub restart required.

### 2. Per-Transaction Handshake (`spi_loader_xfer`)
1. Host writes `TX1` bytes to `0x20000428` (and `TX2` payload to `data_ptr` if writing).
2. Host writes `[tx1_len, tx2_len, rx_len, data_ptr]` to `0x20000404`.
3. Host rings the doorbell: writes `1` to `0x20000400`.
4. N32G031 pulls `CS` LOW → clocks out `TX1` → clocks out `TX2` → clocks in `RX` (sending `0xFF`) → drives `CS` HIGH → writes `0` back to `0x20000400`.
5. Host polls `0x20000400` until it reads `0`, then reads any returned data from `data_ptr`.

### 3. Clean Exit
The host triggers a system reset (`AIRCR = 0x05FA0004`) and clears debug halt, booting the N32G031 cleanly back into its unmodified internal Flash firmware.

---

## Annotated Disassembly (All 156 Bytes)

Register usage throughout the main loop: **`R4`** = Mailbox base (`0x20000400`), **`R5`** = `GPIO_BASE` (`0x40010800`), **`R6`** = current buffer pointer, **`R7`** = remaining byte counter.

N32G031 GPIO register offsets used: **`+0x10`** = `PID` (Input Data), **`+0x18`** = `PBSC` (Atomic Bit Set), **`+0x28`** = `PBC` (Atomic Bit Clear).

```armasm
; === Entry & Idle Doorbell Loop (0x20000000 - 0x2000000F) ===
0000: 4C23      LDR   R4, [PC, #0x8C]   ; R4 = 0x20000400 (Mailbox base)
0002: 6A65      LDR   R5, [R4, #0x24]   ; R5 = GPIO_BASE (0x40010800)
wait_loop:
0004: 4823      LDR   R0, [PC, #0x8C]   ; R0 = 0x40003000 (IWDG_KEY)
0006: 4924      LDR   R1, [PC, #0x90]   ; R1 = 0x0000AAAA (Reload key)
0008: 6001      STR   R1, [R0, #0]      ; Feed watchdog while waiting
000A: 6820      LDR   R0, [R4, #0]      ; R0 = mb->cmd
000C: 2800      CMP   R0, #0            ; cmd == 0?
000E: D0F9      BEQ   wait_loop         ; Stay idle until host writes non-zero

; === Assert CS LOW & Reload Live Pin Config (0x20000010 - 0x20000015) ===
0010: 6A65      LDR   R5, [R4, #0x24]   ; Reload GPIO_BASE (supports live port/pin swaps)
0012: 6960      LDR   R0, [R4, #0x14]   ; R0 = CS_MASK
0014: 62A8      STR   R0, [R5, #0x28]   ; GPIO->PBC = CS_MASK (CS LOW)

; === Phase 1: TX1 Command/Address Bytes from 0x20000428 (0x20000016 - 0x2000002B) ===
0016: 1C26      MOVS  R6, R4            ; R6 = 0x20000400
0018: 3628      ADDS  R6, #0x28         ; R6 = 0x20000428 (TX1 buffer)
001A: 6867      LDR   R7, [R4, #0x04]   ; R7 = tx1_len
tx1_loop:
001C: 2F00      CMP   R7, #0
001E: D005      BEQ   tx2_start
0020: 7830      LDRB  R0, [R6, #0]      ; Load next TX1 byte
0022: 3601      ADDS  R6, #1
0024: F000 F81C BL    spi_xfer_byte     ; Clock out byte
0028: 3F01      SUBS  R7, #1
002A: E7F7      B     tx1_loop

; === Phase 2: TX2 Data Payload from data_ptr (0x2000002C - 0x2000003F) ===
tx2_start:
002C: 6926      LDR   R6, [R4, #0x10]   ; R6 = data_ptr
002E: 68A7      LDR   R7, [R4, #0x08]   ; R7 = tx2_len
tx2_loop:
0030: 2F00      CMP   R7, #0
0032: D005      BEQ   rx_start
0034: 7830      LDRB  R0, [R6, #0]      ; Load next payload byte
0036: 3601      ADDS  R6, #1
0038: F000 F812 BL    spi_xfer_byte     ; Clock out byte
003C: 3F01      SUBS  R7, #1
003E: E7F7      B     tx2_loop

; === Phase 3: RX Data into data_ptr, clocking out 0xFF (0x20000040 - 0x20000055) ===
rx_start:
0040: 6926      LDR   R6, [R4, #0x10]   ; R6 = data_ptr
0042: 68E7      LDR   R7, [R4, #0x0C]   ; R7 = rx_len
rx_loop:
0044: 2F00      CMP   R7, #0
0046: D006      BEQ   done_xfer
0048: 20FF      MOVS  R0, #0xFF         ; Dummy MOSI byte = 0xFF
004A: F000 F809 BL    spi_xfer_byte     ; Clock in byte -> R0
004E: 7030      STRB  R0, [R6, #0]      ; Store RX byte
0050: 3601      ADDS  R6, #1
0052: 3F01      SUBS  R7, #1
0054: E7F6      B     rx_loop

; === Deassert CS HIGH & Signal Done (0x20000056 - 0x2000005F) ===
done_xfer:
0056: 6960      LDR   R0, [R4, #0x14]   ; R0 = CS_MASK
0058: 61A8      STR   R0, [R5, #0x18]   ; GPIO->PBSC = CS_MASK (CS HIGH)
005A: 2000      MOVS  R0, #0
005C: 6020      STR   R0, [R4, #0]      ; mb->cmd = 0 (signal host)
005E: E7D1      B     wait_loop         ; Return to idle + WDT feed

; === Subroutine: SPI Mode-0 Bit-Bang (CPOL=0, CPHA=0, MSB-First) ===
; Input: R0 = TX byte | Output: R0 = RX byte | Preserves: R4-R7
spi_xfer_byte:
0060: B5C0      PUSH  {R6, R7, LR}
0062: 0600      LSLS  R0, R0, #24       ; Align TX byte to bits so MSB shifts into Carry
0064: 2100      MOVS  R1, #0            ; R1 = RX byte accumulator
0066: 2208      MOVS  R2, #8            ; R2 = 8 bits remaining
0068: 6A26      LDR   R6, [R4, #0x20]   ; R6 = MISO_MASK
006A: 69A7      LDR   R7, [R4, #0x18]   ; R7 = SCK_MASK
bit_loop:
006C: 69E3      LDR   R3, [R4, #0x1C]   ; R3 = MOSI_MASK (reloaded each bit; R3 reused for PID)
006E: 0040      LSLS  R0, R0, #1        ; Shift next MSB into Carry flag
0070: D301      BCC   mosi_low          ; Carry == 0 -> drive MOSI LOW
0072: 61AB      STR   R3, [R5, #0x18]   ; GPIO->PBSC = MOSI_MASK (MOSI HIGH)
0074: E000      B     sck_high
mosi_low:
0076: 62AB      STR   R3, [R5, #0x28]   ; GPIO->PBC  = MOSI_MASK (MOSI LOW)
sck_high:
0078: 61AF      STR   R7, [R5, #0x18]   ; GPIO->PBSC = SCK_MASK  (SCK RISING EDGE)
007A: 0049      LSLS  R1, R1, #1        ; Make room for incoming LSB
007C: 692B      LDR   R3, [R5, #0x10]   ; R3 = GPIO->PID (sample MISO while SCK is HIGH)
007E: 4233      TST   R3, R6            ; (PID & MISO_MASK) == 0?
0080: D000      BEQ   sck_low
0082: 3101      ADDS  R1, #1            ; Set RX bit 0
sck_low:
0084: 62AF      STR   R7, [R5, #0x28]   ; GPIO->PBC  = SCK_MASK  (SCK FALLING EDGE)
0086: 3A01      SUBS  R2, #1            ; Decrement bit counter
0088: D1F0      BNE   bit_loop          ; Loop for all 8 bits
008A: 1C08      MOVS  R0, R1            ; Return RX byte in R0
008C: BDC0      POP   {R6, R7, PC}      ; Return to caller
008E: 46C0      NOP                     ; 4-byte alignment padding for literal pool

; === Literal Pool (0x20000090 - 0x2000009B) ===
0090: 20000400  .word 0x20000400        ; Mailbox base
0094: 40003000  .word 0x40003000        ; IWDG_KEY register
0098: 0000AAAA  .word 0x0000AAAA        ; IWDG reload key
```

### Compact Engineering Tricks in This Stub
* **Zero-branch MSB extraction (`LSLS R0, #24` + `LSLS R0, #1` + `BCC`):** Shifting the TX byte into the top 8 bits lets every `LSLS #1` pop the next MSB straight into the ARM Carry flag without needing a bitmask register.
* **Atomic `PBSC`/`PBC` writes:** Writing directly to `GPIO->PBSC` and `GPIO->PBC` avoids read-modify-write on `POD`, keeping the stub tiny and glitch-free on adjacent pins (like `PA12` / `PA15`).
* **Live `pin_cfg` reload:** `GPIO_BASE` and every pin mask are read fresh from the mailbox on each command, allowing the host to swap `MISO`/`MOSI`—or even retarget a different SPI device on another GPIO port—without reloading the executable.
* **Register squeezing:** On Cortex-M0 (only `R0–R7` easily accessible in Thumb-1), `R3` holds `MOSI_MASK` during the first half of each bit and is reused to sample `GPIO->PID` during the second half, reloaded at `0x006C` at the start of the next bit.

---

## Limitations & Tradeoffs

| Limitation | Cause & Impact |
| :--- | :--- |
| **Bit-banged clock speed** | Each bit loop executes ~12–14 instructions (~20–24 cycles), yielding **~2 MHz** SCK if the MCU was already on its 48 MHz PLL, or **~330 kHz** if halted right after reset on the 8 MHz HSI. Faster than SWD GPIO toggling by orders of magnitude, but slower than hardware `SPI2` + DMA. |
| **Single GPIO port per transfer** | The mailbox holds one `gpio_base` (`R5`), so `CS`, `SCK`, `MOSI`, and `MISO` must reside on the same GPIO port (e.g., all on `GPIOA`). *(Workaround: set `cs_mask = 0` and toggle an off-port `CS` pin from the host over SWD before/after `spi_loader_xfer`.)* |
| **SPI Mode 0 & phased half-duplex only** | Hardcoded to `CPOL=0, CPHA=0`, MSB-first. `TX1`, `TX2`, and `RX` execute sequentially rather than capturing MISO simultaneously during `TX2`. Does not support Modes 1–3 or Dual/Quad SPI. |
| **Destructive to target SRAM** | Overwrites `0x20000000 – 0x20001FFF`, destroying the halted application's stack and RAM variables. The target must be reset afterward rather than resumed. |
| **No mid-transfer WDT feed** | `IWDG_KEY` is only reloaded in `wait_loop`. Fine for 4 KB sectors (tens of milliseconds vs. a 35 s stretched WDT), but a multi-megabyte single transfer on an 8 MHz clock could expire an unstretched watchdog. |
| **No double-buffering or built-in CRC** | Host and MCU take turns on the single 4 KB buffer (`0x20000800`), and verification relies on SWD parity or an explicit host readback rather than an on-MCU CRC32. |
| **No relocated vector table** | `PRIMASK = 1` blocks maskable IRQs, but an NMI or HardFault will still vector into internal Flash (`0x08000000`). |
| **N32G031 register offsets baked in** | Offsets `+0x10` (`PID`), `+0x18` (`PBSC`), `+0x28` (`PBC`), and `0x40003000` (`IWDG_KEY`) are specific to Nations Tech N32G031 (though straightforward to re-assemble for other Cortex-M0 chips). |

---

## Potential Other Use Cases

Because `SPI_SRAM_LOADER` is a completely generic, pin-configurable SPI Mode-0 engine—and a clean blueprint for SWD-injected "RAMlets"—it extends well beyond dumping vape SPI Flash:

1. **Forensic Dumping & Zero-Mod Patching of External Flash**
   * Back up or modify assets, fonts, or calibration tables on *any* N32G031 device (disposable electronics, small displays, consumer modules) without touching or risking the factory internal firmware.
2. **Direct LCD Driving & Bring-Up Over SWD (No Firmware Build Required)**
   * On the XD0011, `SPI1` LCD clock/data live on `GPIOB` (`PB3`/`PB5`) while `LCD_CS` is on `PA15`. By setting `gpio_base = GPIOB`, `cs_mask = 0`, and toggling `PA15` (`LCD_CS`) and `PB7` (`LCD_DC`) via SWD memory writes, you can probe unknown displays, iterate initialization tables, or push test frames straight from Python/ESP32 without compiling C firmware.
3. **SWD-to-SPI Hardware Bench Bridge**
   * Turn any spare N32G031 board into a wireless SPI host to test **SD cards (SPI mode)**, **LoRa transceivers (`SX1262`/`RFM95`)**, **SPI ADCs/DACs**, **FRAM/EEPROMs**, or **OLEDs** interactively over Wi-Fi.
4. **High-Speed Internal Flash Programmer (CMSIS-DAP / `.FLM` Pattern)**
   * Applying the exact same 156-byte stub + 4 KB mailbox architecture to the internal Flash Memory Controller (`FMC` at `0x40022000`) lets the N32G031 poll `FLASH_STS.BUSY` locally while programming 4 KB pages in a single SWD burst—eliminating per-word SWD round-trips.
5. **Factory Provisioning & Hardware Self-Test**
   * Inject a tiny RAMlet on fresh or salvaged boards to check SPI Flash JEDEC ID, read `VREFINT`/ADC rails, test MOSFET sense feedback, and burn initial `SET1` configuration sectors without wearing out internal Flash erase cycles.
6. **Portable Across Low-Cost Cortex-M0 / M0+ MCUs**
   * Swapping the three GPIO register offsets (`IDR`, `BSRR`, `BRR`) and watchdog key address adapts the exact same 156-byte assembly stub to **STM32F0 / G0 / L0**, **Puya PY32F002A / F030**, **GD32E230**, or **HK32F030** targets.
7. **Timing-Critical Bit-Bang Coprocessor**
   * The same mailbox + `PRIMASK=1` RAMlet pattern can host tiny bit-banged stubs for **WS2812B LEDs**, **1-Wire (`DS18B20`)**, **I²C bus scanners**, or **infrared pulse capture** that cannot meet microsecond timing directly over Wi-Fi SWD.
