# Flash Tools

Host-side scripts for flashing, auditing, testing, and patching N32G031K8 firmware and external 4 MB SPI Flash binaries.

## Development Environment & Prerequisites (Ubuntu / Debian)

```bash
# Host C compiler (required for test_*_math.py & screen_sim) + Python venv
sudo apt-get install -y gcc libc6-dev python3 python3-venv python3-pip
python3 -m venv .venv
source .venv/bin/activate
pip install -r Tools/requirements.txt

# Linux serial permissions for /dev/ttyACM0 and /dev/ttyUSB0 (log out & back in)
sudo usermod -aG dialout "$USER"
```

* **`verify_sram_copier.py`** & **`myFlasherC6.py`** & **`patch_flash_image.py`**: Pure Python 3 standard library only—`verify_sram_copier.py` parses `ReFlasher.axf` and decodes Thumb instructions directly without requiring `arm-none-eabi-objdump`, `llvm-objdump`, or `fromelf`.
* **`serial_flash.py`**: Requires `pyserial` (included in `Tools/requirements.txt`) and `dialout` group membership on Linux.
* **`test_fft_math.py`, `test_scope_math.py`, `test_tdr_math.py`**: Require host `gcc` + `numpy` (included in `Tools/requirements.txt`).
* **Legacy `myFlasher.py` only**: Requires `pylink-square`, `pyswd`, `pyusb`, and `Pillow` (see `Tools/flash_tools/requirements.txt`).

### Running All Host Unit Tests & Screen Simulator Checks

```bash
source .venv/bin/activate
python3 Tools/flash_tools/test_fft_math.py
python3 Tools/flash_tools/test_scope_math.py
python3 Tools/flash_tools/test_tdr_math.py
python3 Tools/flash_tools/test_homescreen_apps.py
python3 Tools/screen_sim/test_simulator.py
python3 Tools/screen_sim/simulate_screens.py --modes home dashboard scope fft tdr snake --out-dir /tmp/raz_sim
```

## Active Tools

### `serial_flash.py` — SPI-Staged UART Firmware Uploader
Uploads a compiled `ReFlasher.bin` (`15 KB – 64 KB`) to an `XD0011` board running custom firmware over a standard 3.3 V USB-TTL adapter (`PA13` RX / `PA14` TX).

1. Enter **Serial Flash Mode** on the board via **10× clicks on the Settings page** or by sending `!BOOT` over Serial RPC.
2. Run:
   ```bash
   python3 Tools/flash_tools/serial_flash.py /dev/ttyACM0 \
     Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/ReFlasher.bin --baud 57600
   ```

### `verify_sram_copier.py` — Build-Time SRAM Copier ELF Auditor
Invoked automatically by `Firmware/build.sh` on `ReFlasher.axf`. Disassembles and checks `sram_spi_to_flash_copier` to guarantee:
* Total code + literal pool fits inside the `512 B` SRAM copy window (currently `336 B`).
* Zero external branch/call instructions (`BL` / `BLX` / `BX`).
* Zero internal Flash `.rodata` or SRAM global pointers (only peripheral registers and destination `0x08000000`).

```bash
python3 Tools/flash_tools/verify_sram_copier.py \
  Firmware/keil-mdk/MDK-ARM/out/ReFlasher/RAZ/ReFlasher.axf
```

### `myFlasherC6.py` — ESP32-C6 Wi-Fi SWD Binary RPC Client (Port `3336`)
Talks to the ESP32-C6 bridge's binary TCP RPC server (`3336`) for automated MCU Flash/SRAM reads, mass erase, and internal flash programming (`ESP32SWDLink` class).

> **Note:** For 4 MB external SPI Flash dumps and uploads, prefer the ESP32-C6 Web UI (`http://<esp-ip>:8080/` or `/studio`), which uses the zero-mod 156-byte SRAM SPI loader rather than legacy ReFlasher SRAM mailbox addresses.

### `patch_flash_image.py` — Raw RGB565 Binary Patcher
Overwrites an offset inside a `.bin` / `.binF` SPI Flash dump with raw `.rgb565` pixel data (creates a `.backup` first and preserves file size):

```bash
python3 Tools/flash_tools/patch_flash_image.py image.rgb565 flash_dump.bin 0x0A000
```

## Legacy Tools (Superseded)

* `myFlasher.py` — Older USB J-Link (`pylink`) script targeting the legacy ReFlasher SRAM mailbox (`STATUS_REG_ADDR`, `CONTINUE_FLAG_ADDR`).
* `update_addresses.py` — Legacy `.map` parser that synced old ReFlasher C globals into `myFlasher.py`.
* `flash_dump.bin` — Historical sample flash dump.
