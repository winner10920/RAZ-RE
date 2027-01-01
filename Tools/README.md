# Tools

Host-side utilities, wireless programmer firmware, binary parsers, and image/asset scripts for **RAZ-RE** (`XD0011` and related N32G031 boards).

## Directory Index

| Folder | Status | Description |
| :--- | :--- | :--- |
| [`screen_sim/`](screen_sim/README.md) | **Active** | Source-driven `128×160` TFT screen simulator (`simulate_screens.py` + `test_simulator.py`) that compiles and runs the real C firmware UI code to preview source edits and generate mode screenshots |
| [`esp32/`](esp32/README.md) | **Active** | ESPHome firmware for a XIAO ESP32-C6 Wi-Fi SWD programmer, 4 MB SPI Flasher, UART bridge, Web UIs (`/`, `/studio`, `/optics`, `/settings`), and source-driven HTML preview generator (`preview_web_ui.py`) |
| [`flash_tools/`](flash_tools/README.md) | **Active** | SPI-staged UART firmware uploader (`serial_flash.py`), SRAM copier ELF auditor (`verify_sram_copier.py`), ESP32-C6 binary RPC client (`myFlasherC6.py`), and RGB565 binary patcher (`patch_flash_image.py`) |
| [`gemini_image_tool/`](gemini_image_tool/README.md) | **Active** | Firmware-guided RGB565 SPI Flash asset extractor/injector (`flash_asset_tool.py`), CGH hologram generator (`make_hologram.py`), and extracted `XD0011` flavor manifests |
| `image_tools/` | **Active** | `image_to_rgb565.py` — converts PNG/JPG images to raw 128×160 RGB565 files |
| [`bfv.parser/`](bfv.parser/README.md) | **Active** | VS Code Binary File Viewer JS parsers for `.binE`, `.binF`, `.bin`, and `.rgb565` dumps |
| [`jlink_cmds/`](jlink_cmds/README.md) | **Active / Reference** | J-Link Commander & GDB Server wrapper commands and N32G031 flash unlock/dump templates |
| `hex/` | **Active** | `search_hex.sh` — hex byte-pattern scanner over binary dumps using `xxd` |
| `FFT/` | **Analysis** | `binaryFFT.py` — FFT frequency/heatmap/spectrogram visualizer for locating periodic image strides in raw flash dumps |
| [`image_extraction/`](image_extraction/README.md) | **Legacy / Experimental** | Earlier blind heuristic image-extraction scripts (superseded by `gemini_image_tool/flash_asset_tool.py`) |
| `gdb/` | **Legacy** | Older `dump_script.gdb` / `load_script.gdb` scripts for the original ReFlasher SRAM mailbox workflow |

## Development Environment & Shared Dependencies (Ubuntu / Debian)

### 1. Shared Python Virtual Environment (Active Host Tools)

Create a single `.venv` at the repository root to satisfy all active host scripts (`serial_flash.py`, `test_fft_math.py`, `test_scope_math.py`, `test_tdr_math.py`, `screen_sim/simulate_screens.py`, `gemini_image_tool/flash_asset_tool.py`, `make_hologram.py`, `image_tools/image_to_rgb565.py`, and `esp32/preview_web_ui.py --serve`):

```bash
sudo apt-get install -y python3 python3-venv python3-pip gcc libc6-dev
python3 -m venv .venv
source .venv/bin/activate
pip install -r Tools/requirements.txt
```

### 2. Linux Serial / USB Device Permissions

To access USB-TTL adapters (`/dev/ttyACM*`, `/dev/ttyUSB*`) or a USB-connected XIAO ESP32-C6 without `sudo`:

```bash
sudo usermod -aG dialout "$USER"
# Log out and back in (or run `newgrp dialout`)
```

### 3. Subsystem-Specific / Optional Dependencies

| Tool / Folder | Extra OS Packages (`apt`) | Extra Python Packages (`pip`) |
| :--- | :--- | :--- |
| `flash_tools/verify_sram_copier.py`, `myFlasherC6.py`, `patch_flash_image.py` | None | None (Python 3 stdlib only) |
| `flash_tools/test_*_math.py`, `screen_sim/` | `gcc libc6-dev` | Covered by `Tools/requirements.txt` (`numpy`, `Pillow`) |
| `esp32/` (ESPHome + OpenOCD) | `openocd`, `gdb-multiarch` *(optional)* | `esphome` (recommended in a separate `.venv-esphome`) |
| `esp32/preview_web_ui.py` *(headless PNG capture)* | `python3-gi gir1.2-webkit2-4.1 libgtk-3-bin` | Covered by `Tools/requirements.txt` |
| `FFT/binaryFFT.py`, `image_extraction/analyze_known_images.py` | None | `matplotlib` |
| `hex/search_hex.sh` | `xxd` | None |
| `jlink_cmds/` & `reset_jlink.sh` | SEGGER J-Link `.deb`, `gdb-multiarch`, `usbutils` | None |
| `flash_tools/myFlasher.py` *(legacy USB J-Link)* | SEGGER J-Link `.deb` | `pylink-square pyswd pyusb` |
