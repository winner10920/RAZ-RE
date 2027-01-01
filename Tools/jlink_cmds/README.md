# J-Link Commander & GDB Server Scripts

Helper scripts and command templates for dumping, unlocking, and flashing Nations Tech **N32G031K8** boards with a Segger J-Link over SWD.

## Development Environment & Prerequisites (Ubuntu / Debian)

1. **SEGGER J-Link Software and Documentation Pack (Linux `x86_64` `.deb`):**
   Download and install the official `.deb` from SEGGER (`JLink_Linux_x86_64.deb`), which provides `JLinkExe`, `JLinkGDBServer`, `JLinkGDBServerCL`, and installs the `/etc/udev/rules.d/99-jlink.rules` USB permissions automatically:
   ```bash
   sudo dpkg -i JLink_Linux_*_x86_64.deb
   sudo apt-get install -f
   sudo udevadm control --reload-rules && sudo udevadm trigger
   ```
   *(Unplug and replug the J-Link after installing udev rules. Also ensure your user is in the `plugdev` / `dialout` groups if prompted for USB permissions.)*
2. **GDB Client & USB Reset Utilities:**
   ```bash
   sudo apt-get install -y gdb-multiarch usbutils
   ```
   * Use `gdb-multiarch` to attach to `JLinkGDBServerCL` on `localhost:3333` (avoids the missing `libncurses5` error from legacy `arm-none-eabi-gdb` on Ubuntu 24.04+).
   * `usbutils` provides `usbreset` if a J-Link probe locks up (see `reset_jlink.sh` / `reset_jlink_sudo.sh` at the repository root).

## Files

| File | Description |
| :--- | :--- |
| `JlinkExe` | Quick command invocation for `JLinkExe -device N32G031K8 -if swd -speed 4000` |
| `JLinkGDBServerExe` | Launches `JLinkGDBServer` on TCP port `3333` |
| `DOWNLOADBIN.cmd.jlink` | J-Link Commander script to dump 64 KB internal MCU Flash (`0x08000000`, `0x10000`) |
| `download_SRAM.cmd.jlink` | J-Link Commander script to dump 8 KB SRAM (`0x20000000`, `0x2000`) |
| `upload.cmd.jlink` | Unlocks N32G031 FMC (`0x40022004`), mass-erases (`0x40022010`), and programs `0x08000000` |
| `cmd_maker.sh` | Shell helper for generating a `DOWNLOADBIN.cmd.jlink` script |

## N32G031 Flash Unlock Sequence (Reference)

```text
Connect
WRITE4 40022004 45670123
WRITE4 40022004 CDEF89AB
MEM32 40022010 1
WRITE4 40022010 4
WRITE4 40022010 44
MEM32 40022010 1
loadfile firmware.bin 08000000
exit
```

> If a USB J-Link locks up on Linux, see `reset_jlink.sh` at the repository root. For wireless SWD flashing without a J-Link, see [Tools/esp32/README.md](../esp32/README.md).
