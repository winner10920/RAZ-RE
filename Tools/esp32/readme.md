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
