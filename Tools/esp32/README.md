# N32G031 Wi-Fi SWD Programmer & Serial Bridge (ESP32-C6 / ESPHome)

A standalone, ESPHome-based wireless SWD debugger, 4 MB external SPI Flash programmer, multi-mode UART bridge, and local web suite built on a **Seeed Studio XIAO ESP32-C6** (or ESP32-C3). It plugs directly into a modified **`XD0011`** board's USB-C port (using `CC1`/`CC2` for SWD and shared Serial) and exposes local web tools (`/`, `/studio`, `/optics`, `/settings`), an OpenOCD `remote_bitbang` server, a high-speed binary RPC port, and Home Assistant controls over Wi-Fi.

---

## Architecture & Network Ports

The firmware (`esphome/components/n32_swd_bridge.h`) runs four FreeRTOS tasks protected by a recursive SWD bus mutex (`swd_mutex`) so Web, OpenOCD, RPC, and Home Assistant polling never collide:

| Service | TCP Port | Task | Purpose |
| :--- | :---: | :--- | :--- |
| **Web UI & REST API** | **`8080`** | `swd_web` | Hosts `/`, `/studio`, `/optics`, `/settings`, binary memory/SPI dumpers, serial console, and JSON APIs |
| **Binary SWD RPC** | **`3336`** | `swd_rpc` | High-speed binary protocol for Python flashing scripts (`Tools/flash_tools/myFlasherC6.py`) |
| **OpenOCD Bitbang** | **`3335`** | `swd_bb` | Standard OpenOCD `remote_bitbang` TCP server for GDB and CLI debugging |
| **WDT Keepalive** | — | `swd_wdt` | Feeds the N32G031 `IWDG` every 1.5 s while the target CPU is held halted |
| **ESPHome Native API** | **`6053`** | ESPHome | Home Assistant entities, `Bridge Mode` selector, `send_serial` action, and RX events |

---

## Hardware Build & Wiring

### Bill of Materials

* **1× Seeed Studio XIAO ESP32-C6** (or other ESP32-C6 / ESP32-C3 board)
* **1× USB-C breakout** (female receptacle or male plug wired to your target board's USB-C port, exposing `CC1`, `CC2`, `GND`, and optional `VBUS`)
* **2× 100 Ω resistors** (series protection on `SWDIO`/`CC1` and `SWCLK`/`CC2`)
* *(Optional, for 1-Wire Serial RX)* **2× 1 kΩ resistors** (pull-ups to `3.3 V` or two spare ESP32-C6 GPIOs)

### Pinout & Wiring Diagram

Default pins passed to `n32_swd::start_bridge(swclk_gpio, swdio_gpio, nrst_gpio)` match the XIAO ESP32-C6 underside JTAG solder pads: `SWCLK = GPIO6` (`MTCK`), `SWDIO = GPIO7` (`MTDO`), and `NRST = GPIO4` (`MTMS`, pass `-1` if not wired).

| XIAO ESP32-C6 Pad | Series Resistor | USB-C Pin | N32G031 Pin | Functions |
| :--- | :---: | :--- | :--- | :--- |
| **`GPIO7`** (`MTDO` / `SWDIO`) | **100 Ω** | **`CC1`** | **`PA13`** | SWD Data (`AF0`) / ESP TX → Vape RX (2-Wire) / 1-Wire CC1 |
| **`GPIO6`** (`MTCK` / `SWCLK`) | **100 Ω** | **`CC2`** | **`PA14`** | SWD Clock (`AF0`) / ESP RX ← Vape TX (2-Wire) / 1-Wire CC2 |
| **`GPIO4`** (`MTMS` / `NRST`, opt.) | — | *(Test pad)* | `NRST` | Optional hardware reset (not routed to USB-C on stock XD0011) |
| **`GND`** | — | **`GND`** | **`GND`** | Common reference ground |
| **`5V` (optional)** | — | **`VBUS`** | Charger IN | Powers/charges the vape battery during unattended remote testing |

> **Pin selection warning:** Avoid ESP32-C6 strapping pins (such as `GPIO15`, which is also the XIAO onboard yellow status LED) for SWD or pulled-up lines.

### Resistor Sizing Notes (SWD vs. 1-Wire Serial)

Stock `XD0011` boards have **5.1 kΩ pulldown resistors** on both `CC1` (`PA13`) and `CC2` (`PA14`):

| Wiring Setup | `500 kHz` (Safe) | `2 MHz` (Cable) | `4–8 MHz` (Dedicated GPIO) | 2-Wire Serial | 1-Wire CC1/CC2 RX |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **33–47 Ω series** (short leads) | Yes | Yes | **Yes (Best)** | Yes | No (`~0.34 V` idle) |
| **100 Ω series** (baseline) | Yes | Yes | `4 MHz` typ. | Yes | No (`~0.34 V` idle) |
| **1 kΩ series only** | Yes | No (slow RC edge) | No | Yes | No (`~0.33 V` idle) |
| **100 Ω series + 1 kΩ pull-up to 3.3 V** | Yes | Yes | `4 MHz` typ. | Yes | **Yes** (`~2.76 V` idle / `~0.30 V` LOW) |

* **Safe Legacy Default vs. Experimental High-Speed Backends:** Both runtime selectors default to the proven **Legacy** path on boot (`swd_use_dedic_gpio = false`, `spi_use_fast_loader = false`) so **no `dedic_gpio` bundle is allocated at boot** and standard bit-banged GPIO + the 156-byte SRAM loader work reliably out of the box. You can live-toggle **SWD Backend** (`Legacy GPIO` ↔ `Dedic GPIO (Beta)`) and **SPI Loader** (`Legacy 156B` ↔ `Fast Ping-Pong (Beta)`) independently from `/` or Home Assistant (`SWD Dedicated GPIO Mode` / `SPI Fast Ping-Pong Loader` switches, both `ALWAYS_OFF` on boot) and run **`Probe SWD`** (`POST /api/swd_probe` / `GET /api/swd_diag`) to compare `DPIDR`, `CHIP_ID`, `ACK` counts (`OK`/`WAIT`/`FAULT`/`NO_ACK_HI`/`NO_ACK_LO`), parity errors, and raw `SWDIO` idle levels during A/B troubleshooting.
* **Dedicated GPIO SWD Speed Tiers (`500 kHz` / `2 MHz` / `4 MHz` / `8 MHz`):** In Legacy mode, `500 kHz` uses the proven `1 µs` delay and `2/4/8 MHz` use `0 µs` Legacy Fast (`~1.7 MHz`). In Dedicated GPIO (Beta) mode, the bridge uses RISC-V `driver/dedic_gpio.h` + `hal/dedic_gpio_cpu_ll.h` with `500 kHz` initial connect and verified auto-stepup (with automatic `500 kHz` fallback on errors).
  * *ESP32-C6 Bidirectional `oen_sel = 1` Note:* `dedic_gpio_new_bundle()` leaves `GPIO.func_out_sel_cfg[pin].oen_sel = 0` (peripheral OEN permanently enabled, causing `GPIO.enable_w1tc` to be ignored on `SWDIO`). The bridge explicitly sets `oen_sel = 1` on `SWCLK` and `SWDIO` immediately after bundle creation so `GPIO.enable_w1ts` / `enable_w1tc` cleanly tri-state `SWDIO` during SWD turnaround while preserving single-cycle CSR output writes.
  * *`/api/swd_probe` Hardware State & Loopback Check:* In `dedic` mode, `/api/swd_probe` and `/api/swd_diag` also report `out_mask`, `in_mask`, `oen_sel`, `clk_out_sel`, `dio_out_sel`, and a non-destructive tri-state/loopback sanity check (`LOOP=OK` / `LOOP=FAIL(lo,hi,z0/z1)`) verifying `SWDIO` drives `0`/`1` and genuinely releases to the same passive bus state when tri-stated.
  * *Live HIL Benchmarks (XIAO ESP32-C6 → N32G031K8):* Hardware-in-the-loop testing verified **3/3 clean connects** at **`500 kHz`, `2 MHz`, `4 MHz`, and `8 MHz`** (`DPIDR=0x0BB11477`, `CHIP_ID=0x2F140311`, `ACK=OK`, `PAR=0`, `oen_sel=1/1`, `LOOP=OK`), with bit-exact SHA-256 external SPI Flash reads up to **`49.1 KB/s`** (`8 MHz` Dedicated GPIO + 48 MHz PLL / 12 MHz `SPI2` Fast Ping-Pong streaming) vs. `23.1 KB/s` Legacy streaming and `7.3–12.3 KB/s` legacy per-sector HTTP reads (sustained throughput is Wi-Fi RSSI limited when signal drops below ~`-80 dBm`).
* **High-Speed Signal Integrity Tip (`>= 4 MHz`):** On `CC1`/`CC2`, **`33–47 Ω`** series damping resistors with short USB-C leads produce cleaner edges at `4–8 MHz` than `100 Ω`. Keep `100 Ω` if you prefer extra contention-current margin, and keep **1 kΩ pull-ups** for 1-Wire CC1/CC2 Serial.

---

## Development Environment / Prerequisites (Fresh Ubuntu / Debian)

Verified from scratch inside a clean **`x86_64` Ubuntu 24.04 LTS** container (compatible with **Ubuntu 22.04+ / Debian 12+**).

### 1. System Packages (`apt`) & Isolated ESPHome Virtual Environment

```bash
sudo apt-get update && sudo apt-get install -y \
  python3 python3-venv python3-pip git curl ca-certificates

# Create a dedicated ESPHome venv inside Tools/esp32/.venv (gitignored)
python3 -m venv Tools/esp32/.venv
Tools/esp32/.venv/bin/pip install esphome

# Allow non-root USB flashing of the XIAO ESP32-C6 (/dev/ttyACM0)
sudo usermod -aG dialout "$USER"
# Log out and back in (or run `newgrp dialout`)
```

### 2. Standalone Local Validation & ESP32-C6 Compile Check (`check_esphome_build.sh`)

You can validate and compile the full ESP32-C6 ESP-IDF firmware locally **without** needing Home Assistant's `common/base.yaml` or any real credentials:

```bash
# Incremental compile (reuses .esphome-check/ cache; first run downloads ESP-IDF + RISC-V toolchain)
bash Tools/esp32/check_esphome_build.sh

# Fast YAML-only check or forced clean rebuild
bash Tools/esp32/check_esphome_build.sh --config-only
bash Tools/esp32/check_esphome_build.sh --clean
```

`check_esphome_build.sh` stages `Tools/esp32/esphome/n32-swd-bridge.yaml` and `components/*.h` into `.esphome-check/` (gitignored) alongside a synthetic `common/base.yaml` + dummy `secrets.yaml`, runs `esphome config` and `esphome compile`, and reports ESP32-C6 RAM/Flash usage.

### 3. Rebuilding the N32G031 SRAM SPI Flash Loader (`sram_loader/`)

The embedded 1248-byte N32G031 SRAM SPI loader binary (`components/n32_sram_loader_bin.h`) is built reproducibly from `Tools/esp32/sram_loader/sram_loader.c` using `arm-none-eabi-gcc` (auto-detected from `PATH` or `~/.vcpkg/artifacts`):

```bash
bash Tools/esp32/sram_loader/build_loader.sh
python3 Tools/flash_tools/test_swd_spi_loader.py
```

### 4. Flashing via USB or Syncing to Home Assistant ESPHome

* **Direct USB Flash:** Copy [secrets.yaml.example](esphome/secrets.yaml.example) to `Tools/esp32/esphome/secrets.yaml` (gitignored), ensure `common/base.yaml` (or standalone `wifi`/`api`/`ota`) is present, and run `Tools/esp32/.venv/bin/esphome run Tools/esp32/esphome/n32-swd-bridge.yaml`.
* **Home Assistant ESPHome OTA:** Copy `Tools/esp32/esphome/n32-swd-bridge.yaml` and `Tools/esp32/esphome/components/*.h` (including `n32_sram_loader_bin.h`) into your HA `/config/esphome/` directory and trigger an OTA install from the ESPHome dashboard.

### 3. OpenOCD & GDB (Optional — for Wireless SWD Debugging on Port `3335`)

```bash
sudo apt-get install -y openocd gdb-multiarch
openocd -f Tools/esp32/n32g031_wifi.cfg
```

*(On Ubuntu 24.04+, `gdb-multiarch` is recommended over legacy `arm-none-eabi-gdb` binaries that require `libncurses5`.)*

### 4. Local Web UI Preview & Headless Screenshot Capture (`preview_web_ui.py`)

* **`--serve` mode (live local preview):** Requires only `Tools/requirements.txt` (`Pillow`).
* **Headless PNG capture & `test_web_preview.py`:** Additionally install WebKit2GTK + `broadwayd` and create your `.venv` with `--system-site-packages` (or use system `python3`):
  ```bash
  sudo apt-get install -y python3-gi gir1.2-webkit2-4.1 libgtk-3-bin
  ```

---

## Initial Setup (ESPHome)

### 1. Required File Layout

Place the YAML and custom headers inside your ESPHome config directory:

```text
/config/esphome/
├── n32-swd-bridge.yaml
├── secrets.yaml                 # Copy from secrets.yaml.example (or wire into common/base.yaml)
└── components/
    ├── n32_sram_loader_bin.h    # Auto-generated 1248 B N32G031 v2 SRAM SPI loader binary
    ├── n32_swd_bridge.h         # Dedicated-GPIO SWD, v2 SRAM SPI loader, UART bridge, TCP/HTTP servers
    ├── raz_studio_html.h        # Embedded HTML/JS for /studio (Image & Animation Studio)
    ├── raz_optics_html.h        # Embedded HTML/JS for /optics (SLM Optics & Hologram Lab)
    └── raz_settings_html.h      # Embedded HTML/JS for /settings (Settings, RTC & Serial Console)
```

### 2. Essential YAML Configuration (`esphome/n32-swd-bridge.yaml`)

Uses the **ESP-IDF** framework on **`seeed_xiao_esp32c6`** with `CONFIG_LWIP_MAX_SOCKETS: "22"` so the web UI, ESPHome API, OpenOCD, and RPC tasks can stay open concurrently:

```yaml
substitutions:
  devicename: "n32_swd_bridge"
  device_friendly_name: "N32G031 SWD Bridge"
  swclk_pin: "6"   # C6 Backside MTCK (GPIO6) -> PA14 (SWCLK)
  swdio_pin: "7"   # C6 Backside MTDO (GPIO7) -> PA13 (SWDIO)
  nrst_pin: "4"    # C6 Backside MTMS (GPIO4) -> NRST (or "-1")

esphome:
  name: $devicename
  friendly_name: $device_friendly_name
  includes:
    - components/n32_sram_loader_bin.h
    - components/raz_settings_html.h
    - components/n32_swd_bridge.h
    - components/raz_studio_html.h
    - components/raz_optics_html.h
  on_boot:
    priority: -100
    then:
      - lambda: |-
          n32_swd::start_bridge(${swclk_pin}, ${swdio_pin}, ${nrst_pin});

packages:
  - !include common/base.yaml   # Or replace with standalone wifi/api/ota using secrets.yaml.example

esp32:
  board: seeed_xiao_esp32c6
  variant: esp32c6
  framework:
    type: esp-idf
    sdkconfig_options:
      CONFIG_LWIP_MAX_SOCKETS: "22"
```

The included [n32-swd-bridge.yaml](esphome/n32-swd-bridge.yaml) also defines:
* **`select` (`Bridge Mode` & `SWD Clock Speed`):** `SWD` / `Normal Serial` / `1-Wire Serial (CC1)` / `1-Wire Serial (CC2)` and stepped SWD clock presets (`500 kHz`, `2 MHz`, `4 MHz`, `8 MHz`).
* **`switch` (`SWD Dedicated GPIO Mode`, `SPI Fast Ping-Pong Loader`, `SWD Fast Mode`):** Independent runtime toggles for experimental Dedicated GPIO SWD and Fast Ping-Pong v2 SPI loader (both `restore_mode: ALWAYS_OFF` = Legacy default on boot) plus the legacy `SWD Fast Mode` toggle.
* **`api.actions`:** `send_serial`, `read_memory`, `write_memory`, `write_memory_byte`.
* **`binary_sensor` / `text_sensor`:** `N32G031 SWD Connected`, `Wi-Fi Debugger Active`, `N32G031 DPIDR`, `Last Memory Operation`, and `Last Serial Reply`.
* **`interval`:** 5 s lightweight `swd_connect_and_init_dap()` connectivity/DPIDR probe (skipped in OpenOCD/UART modes) and 50 ms serial RX pump publishing `esphome.raz_serial_rx` events.

### 3. First-Time Flash & OTA Updates

1. Copy [secrets.yaml.example](esphome/secrets.yaml.example) to `secrets.yaml` (or ensure your ESPHome `common/base.yaml` supplies Wi-Fi/API/OTA).
2. Connect the XIAO ESP32-C6 over USB and run:
   ```bash
   esphome run /config/esphome/n32-swd-bridge.yaml
   ```
3. Open `http://<esp-ip>:8080/` and click **Run SWD Diagnostics**. A healthy target returns `CONN=1 DPIDR=0x0BB11477` with valid `FLASH[0]` and `RESET_VEC`.
4. Subsequent updates can be pushed over Wi-Fi OTA with `esphome run`.

---

## Web Interfaces (Port `8080`)

<p align="center">
  <img src="images/preview/web_overview.png" alt="ESP32-C6 Wi-Fi SWD Bridge Web Suite Overview" width="820" />
  <br />
  <sub><em>All Web UI previews are actively sourced and rendered directly from the embedded C++ HTML headers (<code>n32_swd_bridge.h</code>, <code>raz_studio_html.h</code>, <code>raz_optics_html.h</code>, <code>raz_settings_html.h</code>) via <a href="preview_web_ui.py"><code>preview_web_ui.py</code></a>.</em></sub>
</p>

> **Browser Tip:** Always browse directly to **`http://<esp-ip>:8080`** (same-origin HTTP) on desktop or Android Chrome to avoid CORS and Private Network Access (PNA) restrictions. Every page (`/`, `/studio`, `/optics`, `/settings`) shares a unified responsive top navigation bar (**Main Flasher**, **Image Studio**, **Optics Lab**, **Settings & Serial**) with the active page highlighted so you can jump between any two tools in one tap.

### 1. Main Flasher & Dumper — `http://<esp-ip>:8080/`

* **Source:** `WEB_FLASHER_HTML` in [esphome/components/n32_swd_bridge.h](esphome/components/n32_swd_bridge.h)
* **Internal 64 KB MCU Flash & 8 KB SRAM:** One-click backups (`/dump_flash.bin`, `/dump_sram.bin`, `/dump_custom.bin?addr=...&len=...`) and unlock → mass erase → flash for `ReFlasher.bin`.
* **External 4 MB SPI Flash (Dual Runtime SRAM Loaders):** Defaults to the proven **Legacy 156B** SRAM SPI loader (`spi_use_fast_loader = false`) and includes a live **`Loader: Fast Ping-Pong (Beta)`** selector switching to the 1248-byte v2 (`"RAZ2"`) loader (48 MHz PLL + 12 MHz hardware `SPI2`, on-chip multi-page programming + `WIP` polling, 2 KB ping-pong double buffering, and safe `0xD8` 64 KB block erase guarding `0x3F0000` / `0x3FF000`).
* **SWD Backend, Speed & Diagnostics:** Independent **`SWD: Legacy GPIO`** (default, zero `dedic_gpio` allocation at boot) vs. **`SWD: Dedic GPIO (Beta)`** switch, stepped SWD clock selector (**`500 kHz` / `2 MHz` / `4 MHz` / `8 MHz`**), **`Probe SWD`** (`POST /api/swd_probe` / `GET /api/swd_diag` returning `DPIDR`, N32G031 `CHIP_ID` `0x1FFFF508`, `ACK` counts, parity errors, and raw `SWDIO` idle levels), **Halt CPU (+Feed WDT)**, **Run (Go)**, **Unlock FMC**, **Reset MCU**, and quick UART RPC / **`!SWD → Recover SWD`**.

<details>
<summary>Full-page preview — Main Flasher &amp; Dumper (<code>/</code>)</summary>
<p align="center">
  <img src="images/preview/web_flasher.png" alt="Main Flasher & Dumper Web UI Preview" width="460" />
</p>
</details>

### 2. RAZ Image & Animation Studio — `http://<esp-ip>:8080/studio`

* **Source:** `RAZ_STUDIO_HTML` in [esphome/components/raz_studio_html.h](esphome/components/raz_studio_html.h)
* **Stock Asset Patcher:** Inspect stock SPI Flash layouts (`XD0011V5`, `XD0011V9`, `V9 No-Hdr`, `Old No-Hdr`, or custom `manifest.json`) with live visual thumbnails, export slots to PNG, pull any individual stock slot directly via **`Pull Slot from Vape`** (next to **`Preview Slot From .bin`**, fetching only that slot's bytes via `/api/spi_dump` into a live working buffer and animating/previewing it immediately without a full 4 MB dump), and patch individual slots in place via read-modify-write.
* **Custom Gallery (`GRAZ`) Mode (`0x3FE000`):** Assemble, inspect, and re-edit multi-slot image/video playlists while preserving the `0x3FF000` `SET1` settings sector:
  * **Fast Metadata-Only `Check TOC` (`~0.3 s`):** Click **`Check TOC`** inside Section 3 (or **Detect Vape**) to fetch only the 4 KB `0x3FE000` TOC sector via `/api/spi_dump?addr=0x3FE000&len=4096`, populating `#galTocMap` and rendering each slot as a `REMOTE` playlist card without downloading megabytes of pixels. Full-gallery **Flash** and **Save 4MB .bin** block cleanly while any slot remains `REMOTE` so untouched slots are never overwritten with empty data.
  * **Per-Slot `↓` Download & Anchored `↑` In-Place Upload:** Each playlist card includes compact **`↓`** (download just that slot's bytes and render its live thumbnail/animation), **`↑`** (replace that slot in-place from Section 2's loaded image or cached RGB565 video), and **`✕`** buttons. Before touching Flash, **`↑` Upload** strictly verifies that the replacement fits within `nextSlot.addr - slot.addr` (or `0x3FE000 - slot.addr`), preserves neighboring bytes across unaligned 4 KB SPI NOR sector boundaries via read-modify-write, streams only the affected sectors, and updates only that slot's metadata in `0x3FE000` with all sibling slot addresses anchored (never touching `0x3FF000`).
  * **Automatic `GRAZ` TOC Import & Playlist Reconstruction:** Both **Pull From Vape** and **Load Base `.bin`** automatically inspect offset `0x3FE000` for a valid `"GRAZ"` TOC (`GalleryHeader_t` + `GalleryEntry_t[]`), switch Studio into Custom Gallery mode (`GRAZ (N)` badge instead of `V9 No-Hdr`), reconstruct every slot's exact geometry (`x, y, w, h`), frame count, `delay_ms` / derived FPS, RGB565 frame payload, thumbnail preview, and TOC memory map.
  * **Smart TOC-First Pull & Streaming Range API (`GET /api/spi_dump?addr=...&len=...`):** Clicking **`Pull From Vape`** first reads only the 4 KB `0x3FE000` TOC sector via `/api/spi_dump?addr=0x3FE000&len=4096`. When a valid `GRAZ` TOC is present, Studio streams only the used `0x000000..maxEnd` region over a single continuous binary HTTP stream (using continuous 2 KB ping-pong overlapped reads when `Fast Ping-Pong` is active) instead of 1024 individual 4 KB HTTP requests. An explicit **`Pull Full 4 MB`** button remains available anytime for complete backups.
  * **Native Video FPS Detection:** Automatically inspects MP4/MOV (`moov → trak → mdia → mdhd/stts` for `vide`) and WebM/MKV (`DefaultDuration`) container metadata in pure JS (with a muted `<= 500 ms` `requestVideoFrameCallback` fallback and graceful `Unknown` handling) and offers a one-tap `Use <fps> fps` match button.
  * **FPS-Driven Calculation:** Set **Start (s)**, **End (s)**, and **Target FPS** (`0.5–30 fps`, default `12 fps`) to automatically compute exact `frameCount`, `delayMs`, and live Flash usage (flagging `0x3E0000` serial-staging overlap and `0x3FE000` `GRAZ` TOC overflow).
  * **Pre-Insert RGB565 Live Preview & Cache:** Click **`Preview Video`** to run the full RGB565 quantization pipeline and play back the actual `128×160` RGB565 frames at the exact `delayMs` with Play/Pause, live frame counter, and frame scrubber. Processed frames are cached so clicking **`+ Add to Gallery`** without changing parameters inserts immediately with zero re-decoding (changing any parameter automatically invalidates the cache and stops playback).

<details>
<summary>Full-page preview — RAZ Image &amp; Animation Studio (<code>/studio</code>)</summary>
<p align="center">
  <img src="images/preview/web_studio.png" alt="RAZ Image & Animation Studio Web UI Preview" width="460" />
</p>
</details>

### 3. RAZ SLM Optics & Hologram Lab — `http://<esp-ip>:8080/optics`

* **Source:** `RAZ_OPTICS_HTML` in [esphome/components/raz_optics_html.h](esphome/components/raz_optics_html.h)
* Interactive lab for using a stripped `128×160` XD0011 TFT as a Spatial Light Modulator (SLM):
  * **Laser Hologram (CGH):** Gerchberg-Saxton phase-only (1 polarizer peeled) or amplitude grayscale/binary hologram generator from text, built-in vector shapes, or uploaded images, with selectable laser wavelength (`380–1064 nm`), channel, off-axis placement, phase stroke, and virtual Fresnel lens focus.
  * **Optical Masks & Gratings:** Live dual preview showing both the `128×160` SLM pattern and the simulated far-field laser projection.
  * **On-Device `GRAZ` TOC (`Check TOC`) & Per-Slot `↓` / `↑` Patching:** Click **`Check TOC`** to read only the 4 KB `0x3FE000` TOC sector (`~0.3 s`) and list every on-device slot as a `REMOTE` card. Each card supports single-slot **`↓` Download/Preview** (renders and animates in a dedicated preview box without disturbing the active pattern generator) and **`↑` In-Place Upload** from either the **Current Pattern (`1f`, `40 KB`)** or the queued **Optics Playlist (multi-frame animation)**—strictly checking `nextBoundary - slot.addr` before touching Flash, preserving neighboring bytes across unaligned 4 KB sectors via read-modify-write, and updating `0x3FE000` with all sibling slot addresses anchored (never touching `0x3FF000`).
  * **Fast Live Flash & Playlist Guard:** Streams patterns directly to SPI Flash (`~1.5 s`) or builds a multi-pattern Gallery playlist, with an overwrite confirmation prompt whenever on-device `GRAZ` TOC slots are loaded so single-slot patching (`↑`) is never accidentally bypassed.

<details>
<summary>Full-page preview — RAZ SLM Optics &amp; Hologram Lab (<code>/optics</code>)</summary>
<p align="center">
  <img src="images/preview/web_optics.png" alt="RAZ SLM Optics & Hologram Lab Web UI Preview" width="460" />
</p>
</details>

### 4. RAZ Settings & Serial Console — `http://<esp-ip>:8080/settings`

* **Source:** `RAZ_SETTINGS_HTML` in [esphome/components/raz_settings_html.h](esphome/components/raz_settings_html.h)
* **Programmer Bridge Mode:** One-click switching between **SWD**, **Normal Serial**, **1-Wire CC1**, and **1-Wire CC2** (synced with Home Assistant).
* **One-Click Remote Serial Test:** Writes the vape's `SET1` boot flag (`0x3FF000`), reboots the vape, flips the bridge pins, waits **5.5 s** for 2-Wire (matching the 5 s boot guard) or **3.6 s** for 1-Wire (matching the 3 s boot guard), and sends `!PING`.
* **Vape Flash Settings (`0x3FF000`):** Reads and writes all `SET1` fields—brightness, `MAIN`/`GAL`/`SER` sleep timers (including **`∞` Never**), 1-Wire & 2-Wire boot flags, `TV1`/`TV2` PWM duty, `TV1`/`TV2` MIC-Auto masks (byte 15), MOSFET PWM frequency, **`HOME BG`** wallpaper toggle (byte 16), and **`PAD GPIO`** `PC14`/`PC15` toggle (byte 17)—while preserving the upper half of `0x3FF000` (`0x3FF800` `"SNK1"` Snake high scores) on write.
* **Sync Time Now:** Pushes browser local time live over SWD (`"RTCSYNC!"` SRAM mailbox) or `!TIME` in Serial mode.
* **Serial Test Console:** Quick RPC chips (`!PING`, `!STAT`, `!TIME`, `!HOME`, `!MAIN`, `!GALLERY`, `!GPIO`, `!FFT PA0 20k`, `!WAKE`, `!CLR`, `!BL 50`, `Hello`, `!SWD`), custom command bar, and 1 s unsolicited RX polling.

<details>
<summary>Full-page preview — RAZ Settings &amp; Serial Console (<code>/settings</code>)</summary>
<p align="center">
  <img src="images/preview/web_settings.png" alt="RAZ Settings & Serial Console Web UI Preview" width="460" />
</p>
</details>

### Source-Driven Preview Generator & Live Local Server (`preview_web_ui.py`)

Rather than maintaining static mockups or hand-captured screenshots, [preview_web_ui.py](preview_web_ui.py) parses the C++11 raw string literals (`WEB_FLASHER_HTML`, `RAZ_STUDIO_HTML`, `RAZ_OPTICS_HTML`, `RAZ_SETTINGS_HTML`) directly out of `esphome/components/*.h` and serves them through a local mock ESP32 bridge API (backed by a real 4 MB SPI Flash dump and `SET1` sector) into headless WebKit2GTK:

```bash
# Regenerate all 4 full-page PNGs + 2x2 overview directly from esphome/components/*.h
python3 Tools/esp32/preview_web_ui.py

# Serve the live HTML headers on localhost (auto-reloads edits to .h files on browser refresh)
python3 Tools/esp32/preview_web_ui.py --serve --port 8080

# Run the automated extraction, API, canvas, and live source-edit verification suite
python3 Tools/esp32/test_web_preview.py

# Run the standalone C++/JS syntax, unified nav bar, and GRAZ video math/container-parser suite
python3 Tools/flash_tools/test_web_ui.py
```

Requires Python 3 with `pillow`, `numpy`, `PyGObject` (`gir1.2-webkit2-4.1`), and `broadwayd` (for headless PNG capture; `--serve` requires only Python 3 + `pillow`).

---

## OpenOCD & GDB Debugging (Port `3335`)

Use the included [n32g031_wifi.cfg](n32g031_wifi.cfg):

```tcl
adapter driver remote_bitbang
remote_bitbang host n32-swd-bridge.local
remote_bitbang port 3335

transport select swd

set _CHIPNAME n32g031
swd newdap $_CHIPNAME cpu -expected-id 0x0bb11477
dap create $_CHIPNAME.dap -chain-position $_CHIPNAME.cpu
target create $_CHIPNAME.cpu cortex_m -dap $_CHIPNAME.dap

reset_config srst_only srst_nogate

proc n32_unlock_flash {} {
    mww 0x40022004 0x45670123
    mww 0x40022004 0xCDEF89AB
}

init
```

```bash
openocd -f Tools/esp32/n32g031_wifi.cfg
```

While connected, `Wi-Fi Debugger Active` turns **ON** in Home Assistant, local SWD polling pauses, and you can attach `arm-none-eabi-gdb` to `localhost:3333` or `telnet localhost 4444`.

---

## High-Speed Binary RPC (Port `3336` / `myFlasherC6.py`)

TCP port **`3336`** provides a compact binary protocol used by [Tools/flash_tools/myFlasherC6.py](../flash_tools/myFlasherC6.py):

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

## REST API Quick Reference (CLI / SSH)

```bash
ESP="http://192.168.0.196:8080"

# Status & SWD diagnostics
curl -s "$ESP/api/status"
curl -s "$ESP/api/diag"

# Set stepped SWD clock preset: 0=500kHz | 1=2MHz | 2=4MHz | 3=8MHz
curl -s -X POST "$ESP/api/swd_speed?preset=0"

# Switch SWD backend (legacy | dedic) and SPI loader (legacy | fast) independently
curl -s -X POST "$ESP/api/swd_backend?mode=legacy"
curl -s -X POST "$ESP/api/spi_loader?mode=legacy"
curl -s -X POST "$ESP/api/swd_config?backend=dedic&loader=fast"

# Non-destructive SWD probe with ACK/parity/SWDIO idle diagnostics (A/B troubleshooting)
curl -s -X POST "$ESP/api/swd_probe"
curl -s "$ESP/api/swd_diag"

# Legacy Slow/Fast toggle (500 kHz <-> Fast)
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
curl -s -X POST "$ESP/api/rtc_sync?y=26&mo=12&d=24&h=12&mi=30&s=0&wd=4"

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
  2. To beat rapid 1-Wire re-latch, send `!SWD`, switch to `SWD`, and immediately halt in one line (try `mode=normal` if `mode=cc2` misses):
     ```bash
     ESP="http://<esp-ip>:8080"; curl -s -X POST "$ESP/api/bridge_mode?mode=cc2"; curl -s -X POST -d '!SWD' "$ESP/api/serial_send"; curl -s -X POST "$ESP/api/bridge_mode?mode=swd"; curl -s -X POST "$ESP/api/halt"; curl -s "$ESP/api/diag"
     ```
  3. Physical fallback: hold `PA7` (Button) or `PC15` (`VPSW`) LOW during power-on/reset to pause in `AF0` SWD.
* **`JEDEC=0x000000` when probing/reading SPI Flash:** Verify `GET /api/diag` returns `CONN=1`; toggle back to **Slow (500 kHz)** on long USB-C cables.
* **No reply in `1-Wire Serial (CC1)` / `(CC2)`:** Confirm an external **1 kΩ pull-up** is present on the active CC line.
* **Upload stalls on Android phone:** Open `http://<esp-ip>:8080` directly (not via HTTPS proxy) and keep the tab foregrounded.

---

# N32G031 High-Speed SRAM SPI Flash Loader v2 (`sram_loader/`)

A reproducible bare-metal **ARMv6-M Thumb-1** applet (`1248 bytes`, built from [sram_loader/sram_loader.c](sram_loader/sram_loader.c) via [sram_loader/build_loader.sh](sram_loader/build_loader.sh) into [esphome/components/n32_sram_loader_bin.h](esphome/components/n32_sram_loader_bin.h)) injected directly into the N32G031K8's 8 KB SRAM over SWD. It turns the target MCU into a high-speed SPI Flash coprocessor without touching internal 64 KB MCU Flash:

* **On-Chip 48 MHz PLL + 12 MHz Hardware `SPI2`:** Safely steps N32G031 HCLK from 8 MHz HSI up to **48 MHz PLL** (`FLASH_AC` 2 wait states + prefetch), powers `PB4` LOW, and configures `SPI2` (`PA9`/`PA10`/`PA11` `AF0`) at **`PCLK2 / 4` = `12 MHz`** (strictly within the N32G031 datasheet's `18 MHz` SPI maximum), with automatic fallback to fast 48 MHz bit-bang if `PA10`/`PA11` are swapped.
* **On-Chip Multi-Page Programming & Local `WIP` Polling:** Programs up to 2048 B (`8 × 256 B` pages) per mailbox command with zero SWD traffic during programming, skipping all-`0xFF` pages automatically and feeding `IWDG` (`0xAAAA`) in every polling loop.
* **Ping-Pong Double Buffering:** Overlaps SWD upload/download of Buffer A (`2 KB`) while N32G031 simultaneously executes `SPI2` programming or reading on Buffer B (`2 KB`).
* **64 KB Block Erase (`0xD8`) Safety Rules:** Supports both `0x20` (4 KB Sector Erase) and `0xD8` (64 KB Block Erase via `POST /api/spi_erase_64k`). When preserving `0x3FF000` (`SET1`/`SNK1`), both firmware and Studio JS **strictly refuse `0xD8` on `0x3F0000–0x3FFFFF`** and automatically fall back to 4 KB `0x20` sector erases for `0x3F0000–0x3FE000`.

## 8 KB SRAM Memory Map (`0x20000000 – 0x20001FFF`)

| Address Range | Size | Purpose |
| :--- | :---: | :--- |
| `0x20000000 – 0x200004FF` | `1248 / 1280 B` | `SRAM_LOADER_CODE` Thumb-1 executable (`_start` at `0x20000000`, zero `.data`/`.bss`) |
| `0x20000500 – 0x200005FF` | `256 B` | **Mailbox control registers** (`cmd`, `status`, `spi_addr`, `buf_addr`, `length`, `result0`, `result1`, `magic="RAZ2"`) |
| `0x20000600 – 0x20000DFF` | `2048 B` | **Ping-Pong Buffer A** (`8 × 256 B` SPI Flash pages) |
| `0x20000E00 – 0x200015FF` | `2048 B` | **Ping-Pong Buffer B** (`8 × 256 B` SPI Flash pages) |
| `0x20001600 – 0x20001FFF` | `2560 B` | **Dedicated Loader Stack** (`MSP` starts at `0x20002000`) |

### Mailbox Struct Layout (`0x20000500`)

| Offset | Field | Written By | Description |
| :---: | :--- | :--- | :--- |
| `+0x00` | `cmd` | Host → `1..6`, MCU → `0` | Doorbell: `1=INIT`, `2=READ_BUF`, `3=PROG_BUF`, `4=ERASE_4K`, `5=ERASE_64K`, `6=JEDEC` |
| `+0x04` | `status` | MCU | Result code: `0=OK`, `1=BAD_CMD`, `2=BAD_ARGS`, `3=WIP_TIMEOUT`, `4=NO_FLASH` |
| `+0x08` | `spi_addr` | Host | 24-bit SPI NOR Flash address |
| `+0x0C` | `buf_addr` | Host | Target SRAM buffer address (`0x20000600` Buf A or `0x20000E00` Buf B) |
| `+0x10` | `length` | Host | Transfer length in bytes (`1..2048`) |
| `+0x14` | `result0` | MCU | JEDEC ID (`0x9F`) |
| `+0x18` | `result1` | MCU | Flags: `bit0=PLL48`, `bit1=HW_SPI2`, `bit2=SWAPPED`, `bits[15:8]=SPI MHz` |
| `+0x1C` | `magic` | MCU | `0x52415A32` (`"RAZ2"`) written once `_start` enters its command loop |

### Execution Lifecycle

1. **Boot (`spi_loader_boot`):** Connects at safe `500 kHz`, halts Cortex-M0, stretches `IWDG` (~35 s), uploads `SRAM_LOADER_CODE` (`1248 B`) to `0x20000000`, zeros mailbox, sets `PRIMASK=1`, `SP=0x20002000`, `PC=0x20000000`, `xPSR=0x01000000`, releases core, waits for `magic == "RAZ2"`, runs `CMD_INIT` (48 MHz PLL + 12 MHz `SPI2` + JEDEC probe), then steps SWD up to the user's selected clock preset (`2/4/8 MHz`).
2. **Overlapped Transfer:** Writes upload chunk `N+1` into the alternate 2 KB buffer while N32G031 programs chunk `N` on-chip; reads kick off `SPI2` read into Buffer B while draining Buffer A over SWD.
3. **Exit:** Host resets `spi_erased_64k_mask` and triggers `AIRCR.SYSRESETREQ` (`0x05FA0004`), cleanly rebooting internal MCU firmware.
