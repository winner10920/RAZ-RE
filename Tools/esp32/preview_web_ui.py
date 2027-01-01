#!/usr/bin/env python3
"""
Source-driven ESP32-C6 Web UI Preview Generator & Local Mock Server.

Actively extracts the embedded HTML/CSS/JS pages directly from the live ESPHome
C++ header files in Tools/esp32/esphome/components/:
  - /         <- WEB_FLASHER_HTML  (n32_swd_bridge.h)
  - /studio   <- RAZ_STUDIO_HTML   (raz_studio_html.h)
  - /optics   <- RAZ_OPTICS_HTML   (raz_optics_html.h)
  - /settings <- RAZ_SETTINGS_HTML (raz_settings_html.h)

Supports two workflows:
  1. Headless screenshot capture (default): renders every page through real
     WebKit2GTK (HTML5/CSS/JS/Canvas) against a local mock ESP32 bridge API
     server, writing individual PNGs and a 2x2 web_overview.png showcase.
  2. Live interactive preview (--serve): hosts the extracted pages and mock
     ESP32 API on localhost so edits to the .h files can be previewed in any
     browser on reload without flashing an ESP32.
"""

from __future__ import annotations

import argparse
import http.server
import json
import os
import re
import socket
import socketserver
import struct
import subprocess
import sys
import threading
import time
import urllib.parse
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Tuple

from PIL import Image, ImageDraw, ImageFont


SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parent.parent
DEFAULT_COMPONENTS_DIR = SCRIPT_DIR / "esphome" / "components"
DEFAULT_OUT_DIR = SCRIPT_DIR / "images" / "preview"
DEFAULT_FLASH_BIN = (
    REPO_ROOT
    / "Variants"
    / "XD0011"
    / "Flavors"
    / "frozen_dragonfruit_lemon"
    / "raz_spiflash_856016_4096KB.bin"
)

FLASH_SIZE = 4 * 1024 * 1024
SECTOR_SIZE = 4096
SETTINGS_ADDR = 0x3FF000
SETTINGS_MAGIC = 0x31544553  # "SET1"


@dataclass(frozen=True)
class PageSpec:
    key: str
    route: str
    header_file: str
    symbol: str
    title: str
    url_label: str
    filename: str


PAGE_SPECS: List[PageSpec] = [
    PageSpec(
        key="flasher",
        route="/",
        header_file="n32_swd_bridge.h",
        symbol="WEB_FLASHER_HTML",
        title="Main Flasher & Dumper",
        url_label="http://n32-swd-bridge.local:8080/",
        filename="web_flasher.png",
    ),
    PageSpec(
        key="studio",
        route="/studio",
        header_file="raz_studio_html.h",
        symbol="RAZ_STUDIO_HTML",
        title="RAZ Image & Animation Studio",
        url_label="http://n32-swd-bridge.local:8080/studio",
        filename="web_studio.png",
    ),
    PageSpec(
        key="optics",
        route="/optics",
        header_file="raz_optics_html.h",
        symbol="RAZ_OPTICS_HTML",
        title="RAZ SLM Optics & Hologram Lab",
        url_label="http://n32-swd-bridge.local:8080/optics",
        filename="web_optics.png",
    ),
    PageSpec(
        key="settings",
        route="/settings",
        header_file="raz_settings_html.h",
        symbol="RAZ_SETTINGS_HTML",
        title="RAZ Settings & Serial Console",
        url_label="http://n32-swd-bridge.local:8080/settings",
        filename="web_settings.png",
    ),
]

PAGE_BY_KEY = {p.key: p for p in PAGE_SPECS}
PAGE_BY_ROUTE = {p.route: p for p in PAGE_SPECS}


def extract_raw_string_literal(header_path: Path, symbol: str) -> str:
    """Extract a C++11 R\"delim(...)delim\" string literal for `symbol`."""
    if not header_path.is_file():
        raise FileNotFoundError(f"Header file not found: {header_path}")
    src = header_path.read_text(encoding="utf-8")
    pattern = re.compile(
        rf"static\s+const\s+char\s+{re.escape(symbol)}\s*\[\s*\]\s*=\s*"
        r'R"([^\s()\\]{0,16})\((.*?)\)\1"\s*;',
        re.DOTALL,
    )
    match = pattern.search(src)
    if not match:
        raise ValueError(
            f"Could not find C++ raw string literal for `{symbol}` in {header_path}"
        )
    return match.group(2).lstrip("\r\n")


def extract_all_pages(components_dir: Path) -> Dict[str, str]:
    """Extract all 4 HTML documents directly from the C++ headers."""
    pages: Dict[str, str] = {}
    for spec in PAGE_SPECS:
        pages[spec.key] = extract_raw_string_literal(
            components_dir / spec.header_file, spec.symbol
        )
    return pages


def build_default_set1_sector() -> bytes:
    """Build a realistic 4 KB SET1 settings sector (matches Firmware settings.c)."""
    sec = bytearray([0xFF] * SECTOR_SIZE)
    struct.pack_into(
        "<IHBBBBBBBBBB",
        sec,
        0,
        SETTINGS_MAGIC,  # +0: "SET1"
        1,               # +4: version 1
        6,               # +6: brightness 60%
        1,               # +7: MAIN sleep = 15s (idx 1)
        2,               # +8: GAL sleep  = 20s (idx 2)
        10,              # +9: SER sleep  = inf Never (idx 10)
        1,               # +10: 1-Wire auto-detect ON
        3,               # +11: TV1 default PWM 30%
        2,               # +12: TV2 default PWM 20%
        2,               # +13: MOSFET PWM freq = 1 kHz (idx 2)
        0,               # +14: 2-Wire boot OFF (stay SWD)
        1,               # +15: auto_mask: bit0=TV1 AUTO, bit1=TV2 OFF
    )
    return bytes(sec)


def load_mock_spiflash(flash_bin: Optional[Path]) -> bytearray:
    """Load a 4 MB SPI flash image (or synthesize a fallback) + valid SET1 sector."""
    chosen = flash_bin
    if chosen is None:
        if DEFAULT_FLASH_BIN.is_file():
            chosen = DEFAULT_FLASH_BIN
        else:
            candidates = sorted((REPO_ROOT / "Variants" / "XD0011").rglob("*4096KB*.bin"))
            chosen = candidates[0] if candidates else None

    buf = bytearray([0xFF] * FLASH_SIZE)
    if chosen is not None and chosen.is_file():
        raw = chosen.read_bytes()
        n = min(len(raw), FLASH_SIZE)
        buf[:n] = raw[:n]
    else:
        # Synthetic gradient fallback so preview works even without a stock dump
        for y in range(160):
            for x in range(128):
                r = (x * 31) // 127
                g = (y * 63) // 159
                b = ((127 - x) * 31) // 127
                pix = (r << 11) | (g << 5) | b
                off = 8 + (y * 128 + x) * 2
                buf[off] = (pix >> 8) & 0xFF
                buf[off + 1] = pix & 0xFF

    # Populate 0x3FF000 with realistic SET1 settings if blank/erased
    if struct.unpack_from("<I", buf, SETTINGS_ADDR)[0] != SETTINGS_MAGIC:
        buf[SETTINGS_ADDR : SETTINGS_ADDR + SECTOR_SIZE] = build_default_set1_sector()
    return buf


class MockBridgeState:
    """Mutable state backing the mock ESP32-C6 HTTP server."""

    MODE_NAMES = {
        0: "SWD",
        1: "Normal Serial",
        2: "1-Wire Serial (CC1)",
        3: "1-Wire Serial (CC2)",
    }

    def __init__(self, components_dir: Path, flash_bin: Optional[Path], live_reload: bool = False):
        self.components_dir = components_dir
        self.live_reload = live_reload
        self._pages = extract_all_pages(components_dir)
        self.spi_flash = load_mock_spiflash(flash_bin)
        self.lock = threading.Lock()
        self.bridge_code = 0
        self.uart_baud = 115200
        self.fast_mode = False
        self.spi_loader_running = False
        self.dpidr = "0x0BB11477"
        self.jedec = "0x856016"
        self.rx_queue: List[str] = []

    def get_page_html(self, key: str) -> str:
        if self.live_reload:
            spec = PAGE_BY_KEY[key]
            return extract_raw_string_literal(
                self.components_dir / spec.header_file, spec.symbol
            )
        return self._pages[key]

    def handle_serial_command(self, cmd: str) -> List[str]:
        c = cmd.strip()
        up = c.upper()
        if up == "!PING":
            return ["PONG"]
        if up == "!STAT":
            return ["VBAT=4.08V(88%) VDD=3.01V PA0=0.02V TMP=27C TV1=AUTO TV2=OFF"]
        if up.startswith("!TIME"):
            return ["RTC OK 2026-12-31 12:30:00"]
        if up == "!SWD":
            return ["SWD_RELEASED"]
        if up.startswith("!BL"):
            return [f"BL_OK {c[3:].strip() or '50'}%"]
        if up.startswith("!"):
            return [f"OK {c}"]
        return [f"ECHO: {c}"]


class _ThreadingHTTPServer(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def make_handler(state: MockBridgeState):
    class MockBridgeHandler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, format: str, *args) -> None:
            # Suppress noisy stdout access logs during headless capture
            pass

        def _send_bytes(self, code: int, content_type: str, data: bytes) -> None:
            self.send_response(code)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("Access-Control-Allow-Origin", "*")
            self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
            self.send_header("Access-Control-Allow-Headers", "Content-Type")
            self.send_header("Access-Control-Allow-Private-Network", "true")
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(data)

        def _send_text(self, code: int, content_type: str, text: str) -> None:
            self._send_bytes(code, content_type, text.encode("utf-8"))

        def _send_json(self, code: int, obj: object) -> None:
            self._send_text(code, "application/json", json.dumps(obj))

        def do_OPTIONS(self) -> None:
            self._send_bytes(204, "text/plain", b"")

        def do_GET(self) -> None:
            parsed = urllib.parse.urlsplit(self.path)
            path = parsed.path
            qs = urllib.parse.parse_qs(parsed.query)

            if path in ("/", "/index.html"):
                self._send_text(200, "text/html; charset=utf-8", state.get_page_html("flasher"))
                return
            if path in PAGE_BY_ROUTE:
                key = PAGE_BY_ROUTE[path].key
                self._send_text(200, "text/html; charset=utf-8", state.get_page_html(key))
                return

            if path == "/api/status":
                with state.lock:
                    spd_preset = 2 if state.fast_mode else 0
                    spd_lbl = ["500 kHz", "2 MHz", "4 MHz", "8 MHz"][spd_preset]
                    use_dedic = getattr(state, "swd_use_dedic_gpio", False)
                    use_fast_spi = getattr(state, "spi_use_fast_loader", False)
                    self._send_json(
                        200,
                        {
                            "connected": state.bridge_code == 0,
                            "dpidr": state.dpidr,
                            "fast_mode": state.fast_mode,
                            "uart_mode": state.bridge_code != 0,
                            "uart_baud": state.uart_baud,
                            "swd_speed": spd_preset,
                            "swd_speed_label": spd_lbl,
                            "swd_active_label": spd_lbl,
                            "swclk_khz": 500 if spd_preset == 0 else 1700,
                            "dedic_gpio": use_dedic,
                            "swd_use_dedic_gpio": use_dedic,
                            "swd_backend": "dedic" if use_dedic else "legacy",
                            "spi_use_fast_loader": use_fast_spi,
                            "spi_loader": "fast" if use_fast_spi else "legacy",
                        },
                    )
                return

            if path == "/api/swd_diag":
                with state.lock:
                    use_dedic = getattr(state, "swd_use_dedic_gpio", False)
                    use_fast_spi = getattr(state, "spi_use_fast_loader", False)
                    self._send_json(
                        200,
                        {
                            "connected": state.bridge_code == 0,
                            "swd_backend": "dedic" if use_dedic else "legacy",
                            "spi_loader": "fast" if use_fast_spi else "legacy",
                            "dedic_gpio": use_dedic,
                            "swclk_khz": 500,
                            "dpidr": state.dpidr,
                            "chip_id": "0x00031001",
                            "chip_id_ok": True,
                            "ack_ok": 12,
                            "ack_wait": 0,
                            "ack_fault": 0,
                            "ack_no_ack_high": 0,
                            "ack_no_ack_low": 0,
                            "ack_other": 0,
                            "parity_err": 0,
                            "dio_idle_before": 1,
                            "dio_idle_after": 1,
                            "dedic_err": "ESP_OK",
                            "out_mask": "0x01/0x02" if use_dedic else "0x00/0x00",
                            "in_mask": "0x01" if use_dedic else "0x00",
                            "oen_sel": "1/1",
                            "clk_out_sel": 28 if use_dedic else 128,
                            "dio_out_sel": 29 if use_dedic else 128,
                            "loop_checked": use_dedic,
                            "loop_ok": use_dedic,
                            "loop_lo": 0 if use_dedic else -1,
                            "loop_hi": 1 if use_dedic else -1,
                            "loop_z0": 1 if use_dedic else -1,
                            "loop_z1": 1 if use_dedic else -1,
                        },
                    )
                return

            if path == "/api/bridge_mode":
                with state.lock:
                    self._send_json(
                        200,
                        {
                            "mode": state.MODE_NAMES[state.bridge_code],
                            "baud": state.uart_baud,
                            "code": state.bridge_code,
                        },
                    )
                return

            if path == "/api/diag":
                diag = (
                    "CONN=1 DPIDR=0x0BB11477 DP_STAT=0xF0000040\n"
                    "DHCSR=OK(0x00010001) FLASH_OPT=OK(0x00FF55AA)\n"
                    "FLASH[0]=OK(0x20001FFC) RESET_VEC=OK(0x08000101)\n"
                    "SRAM[0]=OK(0x20000400) IWDG_STS=OK(0x00000000)"
                )
                self._send_text(200, "text/plain", diag)
                return

            if path == "/api/spi_read_sector":
                addr = int(qs.get("addr", ["0"])[0], 0)
                if (addr & 0xFFF) != 0 or addr < 0 or addr + SECTOR_SIZE > FLASH_SIZE:
                    self._send_text(400, "text/plain", "Unaligned or out-of-range addr")
                    return
                with state.lock:
                    chunk = bytes(state.spi_flash[addr : addr + SECTOR_SIZE])
                self._send_bytes(200, "application/octet-stream", chunk)
                return

            if path == "/api/spi_dump":
                addr = int(qs.get("addr", ["0"])[0], 0)
                length = int(qs.get("len", ["0"])[0], 0)
                if addr < 0 or addr >= FLASH_SIZE or (length > 0 and addr + length > FLASH_SIZE):
                    self._send_text(400, "text/plain", "SPI dump addr/len out of range")
                    return
                total = length if length > 0 else (FLASH_SIZE - addr)
                with state.lock:
                    data = bytes(state.spi_flash[addr : addr + total])
                    use_fast_spi = getattr(state, "spi_use_fast_loader", False)
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Length", str(len(data)))
                self.send_header("Cache-Control", "no-store")
                self.send_header("Access-Control-Allow-Origin", "*")
                self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
                self.send_header("Access-Control-Allow-Headers", "Content-Type")
                self.send_header("Access-Control-Allow-Private-Network", "true")
                self.send_header("Access-Control-Expose-Headers", "X-SPI-JEDEC, X-SPI-Size, X-SPI-Loader")
                self.send_header("X-SPI-JEDEC", state.jedec)
                self.send_header("X-SPI-Size", str(FLASH_SIZE))
                self.send_header("X-SPI-Loader", "fast" if use_fast_spi else "legacy")
                self.send_header("Connection", "close")
                self.end_headers()
                self.wfile.write(data)
                return

            if path == "/dump_spiflash.bin":
                addr = int(qs.get("addr", ["0"])[0], 0)
                length = int(qs.get("len", qs.get("size", [str(FLASH_SIZE - addr)]))[0], 0)
                if addr < 0 or addr >= FLASH_SIZE:
                    self._send_text(400, "text/plain", "SPI dump addr out of range")
                    return
                total = max(1, min(length if length > 0 else (FLASH_SIZE - addr), FLASH_SIZE - addr))
                with state.lock:
                    data = bytes(state.spi_flash[addr : addr + total])
                self._send_bytes(200, "application/octet-stream", data)
                return

            if path == "/dump_flash.bin":
                self._send_bytes(200, "application/octet-stream", bytes([0xFF] * 65536))
                return

            if path == "/dump_sram.bin":
                self._send_bytes(200, "application/octet-stream", bytes([0x00] * 8192))
                return

            if path == "/dump_custom.bin":
                length = int(qs.get("len", ["1000"])[0], 16)
                length = max(16, min(length, 65536))
                self._send_bytes(200, "application/octet-stream", bytes([0x00] * length))
                return

            if path == "/api/serial_rx":
                with state.lock:
                    lines = list(state.rx_queue)
                    state.rx_queue.clear()
                    mode = state.MODE_NAMES[state.bridge_code]
                self._send_json(200, {"mode": mode, "lines": lines})
                return

            if path == "/api/uart_rx":
                with state.lock:
                    txt = "\n".join(state.rx_queue)
                    state.rx_queue.clear()
                self._send_text(200, "text/plain", txt)
                return

            self._send_text(404, "text/plain", "Not Found")

        def do_POST(self) -> None:
            parsed = urllib.parse.urlsplit(self.path)
            path = parsed.path
            qs = urllib.parse.parse_qs(parsed.query)
            clen = int(self.headers.get("Content-Length", "0"))
            body = self.rfile.read(clen) if clen > 0 else b""

            if path == "/api/spi_init":
                with state.lock:
                    state.spi_loader_running = True
                    use_fast_spi = getattr(state, "spi_use_fast_loader", False)
                    self._send_json(
                        200,
                        {
                            "ok": True,
                            "jedec": state.jedec,
                            "size_bytes": FLASH_SIZE,
                            "swapped": False,
                            "pll_48m": use_fast_spi,
                            "hw_spi2": use_fast_spi,
                            "spi_mhz": 12 if use_fast_spi else 0,
                            "loader_v2": use_fast_spi,
                            "spi_loader": "fast" if use_fast_spi else "legacy",
                        },
                    )
                return

            if path == "/api/spi_erase_64k":
                addr = int(qs.get("addr", ["0"])[0], 0)
                preserve = int(qs.get("preserve_settings", ["1"])[0], 0) != 0
                if (addr & 0xFFFF) != 0 or addr < 0 or addr >= FLASH_SIZE:
                    self._send_text(400, "text/plain", "ERR_BAD_64K_ADDR")
                    return
                if preserve and addr == 0x3F0000:
                    self._send_text(403, "text/plain", "ERR_PRESERVED_BLOCK")
                    return
                with state.lock:
                    state.spi_flash[addr : addr + 0x10000] = b"\xff" * 0x10000
                self._send_text(200, "text/plain", "BLOCK64K_OK")
                return

            if path == "/api/spi_write_sector":
                addr = int(qs.get("addr", ["0"])[0], 0)
                if (addr & 0xFFF) != 0 or addr < 0 or addr + len(body) > FLASH_SIZE:
                    self._send_text(400, "text/plain", "ERR_BAD_ARGS")
                    return
                with state.lock:
                    state.spi_flash[addr : addr + len(body)] = body
                self._send_text(200, "text/plain", "SECTOR_OK")
                return

            if path == "/api/spi_finish":
                with state.lock:
                    state.spi_loader_running = False
                self._send_text(200, "text/plain", "SPI_DONE_REBOOTED")
                return

            if path == "/api/bridge_mode":
                mode_key = qs.get("mode", ["swd"])[0]
                baud = int(qs.get("baud", [str(state.uart_baud)])[0], 10)
                code_map = {"swd": 0, "swd_force": 0, "normal": 1, "cc1": 2, "cc2": 3}
                with state.lock:
                    state.bridge_code = code_map.get(mode_key, 0)
                    if 9600 <= baud <= 921600:
                        state.uart_baud = baud
                    self._send_json(
                        200,
                        {
                            "ok": True,
                            "mode": state.MODE_NAMES[state.bridge_code],
                            "baud": state.uart_baud,
                            "code": state.bridge_code,
                        },
                    )
                return

            if path == "/api/swd_speed":
                preset = int(qs.get("preset", ["0"])[0], 10)
                preset = max(0, min(3, preset))
                lbl = ["500 kHz", "2 MHz", "4 MHz", "8 MHz"][preset]
                with state.lock:
                    state.fast_mode = preset != 0
                    use_dedic = getattr(state, "swd_use_dedic_gpio", False)
                self._send_json(
                    200,
                    {
                        "ok": True,
                        "preset": preset,
                        "label": lbl,
                        "active": lbl,
                        "dedic_gpio": use_dedic,
                        "swd_backend": "dedic" if use_dedic else "legacy",
                    },
                )
                return

            if path == "/api/swd_backend":
                mode = qs.get("mode", ["legacy"])[0]
                use_dedic = mode in ("dedic", "1")
                with state.lock:
                    state.swd_use_dedic_gpio = use_dedic
                self._send_json(
                    200,
                    {
                        "ok": True,
                        "swd_backend": "dedic" if use_dedic else "legacy",
                        "swd_use_dedic_gpio": use_dedic,
                        "dedic_gpio": use_dedic,
                        "err": "ESP_OK",
                    },
                )
                return

            if path == "/api/spi_loader":
                mode = qs.get("mode", ["legacy"])[0]
                use_fast = mode in ("fast", "1")
                with state.lock:
                    state.spi_use_fast_loader = use_fast
                self._send_json(
                    200,
                    {
                        "ok": True,
                        "spi_loader": "fast" if use_fast else "legacy",
                        "spi_use_fast_loader": use_fast,
                    },
                )
                return

            if path == "/api/swd_probe":
                with state.lock:
                    use_dedic = getattr(state, "swd_use_dedic_gpio", False)
                    use_fast_spi = getattr(state, "spi_use_fast_loader", False)
                self._send_json(
                    200,
                    {
                        "connected": True,
                        "swd_backend": "dedic" if use_dedic else "legacy",
                        "spi_loader": "fast" if use_fast_spi else "legacy",
                        "dedic_gpio": use_dedic,
                        "swclk_khz": 500,
                        "dpidr": state.dpidr,
                        "chip_id": "0x00031001",
                        "chip_id_ok": True,
                        "ack_ok": 12,
                        "ack_wait": 0,
                        "ack_fault": 0,
                        "ack_no_ack_high": 0,
                        "ack_no_ack_low": 0,
                        "ack_other": 0,
                        "parity_err": 0,
                        "dio_idle_before": 1,
                        "dio_idle_after": 1,
                        "dedic_err": "ESP_OK",
                        "out_mask": "0x01/0x02" if use_dedic else "0x00/0x00",
                        "in_mask": "0x01" if use_dedic else "0x00",
                        "oen_sel": "1/1",
                        "clk_out_sel": 28 if use_dedic else 128,
                        "dio_out_sel": 29 if use_dedic else 128,
                        "loop_checked": use_dedic,
                        "loop_ok": use_dedic,
                        "loop_lo": 0 if use_dedic else -1,
                        "loop_hi": 1 if use_dedic else -1,
                        "loop_z0": 1 if use_dedic else -1,
                        "loop_z1": 1 if use_dedic else -1,
                    },
                )
                return

            if path == "/api/fast_mode":
                with state.lock:
                    state.fast_mode = not state.fast_mode
                    msg = (
                        "FAST (4 MHz Dedicated GPIO)"
                        if state.fast_mode
                        else "SLOW (500 kHz Safe)"
                    )
                self._send_text(200, "text/plain", msg)
                return

            if path == "/api/rtc_sync":
                yr = int(qs.get("y", ["26"])[0]) % 100
                mo = int(qs.get("mo", ["12"])[0])
                day = int(qs.get("d", ["31"])[0])
                hr = int(qs.get("h", ["12"])[0])
                mn = int(qs.get("mi", ["30"])[0])
                sc = int(qs.get("s", ["0"])[0])
                via = "SWD_MB" if state.bridge_code == 0 else "UART_TIME"
                self._send_json(
                    200,
                    {
                        "ok": True,
                        "via": via,
                        "addr": "0x20001800",
                        "time": f"20{yr:02d}-{mo:02d}-{day:02d} {hr:02d}:{mn:02d}:{sc:02d}",
                    },
                )
                return

            if path == "/api/serial_send":
                cmd = body.decode("utf-8", errors="replace")
                with state.lock:
                    if state.bridge_code == 0:
                        self._send_json(409, {"ok": False, "error": "Bridge is in SWD mode"})
                        return
                    replies = state.handle_serial_command(cmd)
                    mode = state.MODE_NAMES[state.bridge_code]
                self._send_json(200, {"ok": True, "mode": mode, "replies": replies})
                return

            if path == "/api/uart_send":
                cmd = body.decode("utf-8", errors="replace")
                replies = state.handle_serial_command(cmd)
                self._send_text(200, "text/plain", "\n".join(replies))
                return

            if path == "/api/uart_mode":
                mode_key = qs.get("mode", ["swd"])[0]
                with state.lock:
                    state.bridge_code = 1 if mode_key == "uart" else 0
                    msg = (
                        f"UART1 ACTIVE ({state.uart_baud} 8N1)"
                        if state.bridge_code == 1
                        else f"SWD ACTIVE (ONLINE, DPIDR={state.dpidr})"
                    )
                self._send_text(200, "text/plain", msg)
                return

            if path == "/api/uart_recover":
                with state.lock:
                    state.bridge_code = 0
                self._send_text(200, "text/plain", f"SWD ONLINE (DPIDR={state.dpidr}) | UART: SWD_RELEASED")
                return

            if path == "/api/halt":
                self._send_text(200, "text/plain", "HALTED (IWDG stretched to 35s + auto-fed)")
                return
            if path == "/api/go":
                self._send_text(200, "text/plain", "RUNNING")
                return
            if path == "/api/unlock":
                self._send_text(200, "text/plain", "UNLOCKED (FLASH_CTRL=0x00000000)")
                return
            if path == "/api/reset":
                self._send_text(200, "text/plain", "RESET_OK")
                return
            if path == "/api/erase":
                self._send_text(200, "text/plain", "MASS_ERASE_OK")
                return
            if path == "/api/write_chunk":
                self._send_text(200, "text/plain", "CHUNK_OK")
                return
            if path == "/api/finish_flash":
                self._send_text(200, "text/plain", "FLASH_COMPLETE")
                return

            self._send_text(404, "text/plain", "Not Found")

    return MockBridgeHandler


def start_mock_server(
    state: MockBridgeState, host: str = "127.0.0.1", port: int = 0
) -> Tuple[_ThreadingHTTPServer, int, threading.Thread]:
    server = _ThreadingHTTPServer((host, port), make_handler(state))
    actual_port = server.server_address[1]
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    return server, actual_port, thread


# Demo state JS snippets invoke ONLY the pages' own existing JS functions so the
# captured previews show realistic connected UI states (badges, thumbnails, CGH,
# synced SET1 values) rather than blank offline placeholders.
DEMO_HOOKS: Dict[str, str] = {
    "flasher": r"""
(async () => {
  await checkStatus();
  await probeSpi();
  await runDiag();
  window.__razPreviewDone = true;
})();
""",
    "studio": r"""
(async () => {
  await detectConnectedVape();
  await pullWorkingBinFromVape();
  document.getElementById('espUrl').value = 'http://n32-swd-bridge.local:8080';
  window.__razPreviewDone = true;
})();
""",
    "optics": r"""
(async () => {
  await probeVape();
  addCurrentToPlaylist();
  document.getElementById('espUrl').value = 'http://n32-swd-bridge.local:8080';
  window.__razPreviewDone = true;
})();
""",
    "settings": r"""
(async () => {
  await refreshBridgeMode();
  await readVapeSettings();
  await syncVapeTime();
  window.__razPreviewDone = true;
})();
""",
}


def _find_free_broadway_display() -> int:
    """Find an unused broadwayd display number (:N -> TCP port 8080 + N)."""
    for disp in range(20, 90):
        port = 8080 + disp
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
            if sock.connect_ex(("127.0.0.1", port)) != 0:
                return disp
    raise RuntimeError("Could not find a free broadwayd display port")


def _capture_pages_webkit_inproc(
    base_url: str,
    page_keys: List[str],
    raw_dir: Path,
    viewport_width: int,
    demo_state: bool,
) -> Dict[str, Path]:
    """Render each requested page via headless WebKit2GTK on broadwayd (single GTK lifecycle)."""
    raw_dir.mkdir(parents=True, exist_ok=True)

    # Always spin up an isolated broadwayd display so rendering works reliably
    # whether run over SSH, in CI, or on a desktop session.
    disp_num = _find_free_broadway_display()
    broadway_proc = subprocess.Popen(
        ["broadwayd", f":{disp_num}"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    time.sleep(0.35)

    # Configure environment BEFORE importing GTK/WebKit2 so child WebKitWebProcess
    # inherits the dark theme and sandbox/compositing settings.
    os.environ["GDK_BACKEND"] = "broadway"
    os.environ["BROADWAY_DISPLAY"] = f":{disp_num}"
    os.environ["GTK_THEME"] = "Yaru-dark"
    os.environ["WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS"] = "1"
    os.environ["WEBKIT_DISABLE_COMPOSITING_MODE"] = "1"

    try:
        import gi

        gi.require_version("Gdk", "3.0")
        gi.require_version("Gtk", "3.0")
        gi.require_version("WebKit2", "4.1")
        from gi.repository import Gdk, GLib, Gtk, WebKit2

        # Broadway reports -1 DPI by default unless explicitly initialized.
        screen = Gdk.Screen.get_default()
        if screen is not None:
            screen.set_resolution(96.0)
        gtk_settings = Gtk.Settings.get_default()
        if gtk_settings is not None:
            gtk_settings.set_property("gtk-xft-dpi", 96 * 1024)
            gtk_settings.set_property("gtk-theme-name", "Yaru-dark")
            gtk_settings.set_property("gtk-application-prefer-dark-theme", True)

        ucm = WebKit2.UserContentManager()
        ucm.add_style_sheet(
            WebKit2.UserStyleSheet(
                ":root { color-scheme: dark; }",
                WebKit2.UserContentInjectedFrames.ALL_FRAMES,
                WebKit2.UserStyleLevel.USER,
                None,
                None,
            )
        )

        win = Gtk.Window()
        win.set_decorated(False)
        win.set_default_size(viewport_width, 1200)
        wv = WebKit2.WebView.new_with_user_content_manager(ucm)
        wv.set_size_request(viewport_width, 1200)
        win.add(wv)
        win.show_all()

        results: Dict[str, Path] = {}
        queue = list(page_keys)
        current: Dict[str, object] = {"spec": None, "timed_out": False, "poll_count": 0}

        def start_next() -> bool:
            if not queue:
                Gtk.main_quit()
                return False
            key = queue.pop(0)
            spec = PAGE_BY_KEY[key]
            current["spec"] = spec
            current["poll_count"] = 0
            wv.load_uri(f"{base_url}{spec.route}")
            return False

        def on_snapshot(view, res) -> None:
            spec: PageSpec = current["spec"]  # type: ignore[assignment]
            surf = view.get_snapshot_finish(res)
            out_path = raw_dir / f"raw_{spec.filename}"
            surf.write_to_png(str(out_path))
            results[spec.key] = out_path
            GLib.idle_add(start_next)

        def take_snapshot() -> bool:
            wv.get_snapshot(
                WebKit2.SnapshotRegion.FULL_DOCUMENT,
                WebKit2.SnapshotOptions.NONE,
                None,
                on_snapshot,
            )
            return False

        def poll_demo_done() -> bool:
            def on_check(view, res):
                try:
                    val = view.evaluate_javascript_finish(res)
                    done = val is not None and val.to_boolean()
                except Exception:
                    done = False
                current["poll_count"] = int(current["poll_count"]) + 1
                if done or int(current["poll_count"]) >= 40:
                    # Short settle for final canvas/layout repaint
                    GLib.timeout_add(200, take_snapshot)
                else:
                    GLib.timeout_add(150, poll_demo_done)

            wv.evaluate_javascript(
                "Boolean(window.__razPreviewDone)", -1, None, None, None, on_check
            )
            return False

        def run_demo_hook() -> bool:
            spec: PageSpec = current["spec"]  # type: ignore[assignment]
            hook = DEMO_HOOKS.get(spec.key) if demo_state else None
            if hook:
                wv.evaluate_javascript(
                    "window.__razPreviewDone = false; " + hook,
                    -1,
                    None,
                    None,
                    None,
                    None,
                )
                GLib.timeout_add(200, poll_demo_done)
            else:
                GLib.timeout_add(350, take_snapshot)
            return False

        def on_load_changed(view, load_event) -> None:
            if load_event == WebKit2.LoadEvent.FINISHED:
                # Let initial on-load scripts (e.g. optics computeHologram) settle
                GLib.timeout_add(250, run_demo_hook)

        def on_global_timeout() -> bool:
            current["timed_out"] = True
            Gtk.main_quit()
            return False

        wv.connect("load-changed", on_load_changed)
        GLib.timeout_add(45000, on_global_timeout)
        GLib.idle_add(start_next)
        Gtk.main()

        if current["timed_out"]:
            raise TimeoutError("Timed out while rendering ESP32 Web UI pages")
        return results
    finally:
        broadway_proc.terminate()
        try:
            broadway_proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            broadway_proc.kill()


def _capture_pages_webkit(
    base_url: str,
    page_keys: List[str],
    raw_dir: Path,
    viewport_width: int,
    demo_state: bool,
) -> Dict[str, Path]:
    """Run WebKit2GTK capture in an isolated child process so GTK display state stays clean."""
    cmd = [
        sys.executable,
        str(Path(__file__).resolve()),
        "--_capture-worker",
        base_url,
        str(raw_dir),
        str(viewport_width),
        "1" if demo_state else "0",
        ",".join(page_keys),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(
            f"WebKit2 capture worker failed (rc={res.returncode}):\n{res.stderr.strip()}"
        )
    return {key: raw_dir / f"raw_{PAGE_BY_KEY[key].filename}" for key in page_keys}


def _load_font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    candidates = [
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf" if bold else "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/ubuntu/Ubuntu-B.ttf" if bold else "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf" if bold else "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
    ]
    for path in candidates:
        if os.path.isfile(path):
            return ImageFont.truetype(path, size=size)
    return ImageFont.load_default()


def _load_mono_font(size: int) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    candidates = [
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        "/usr/share/fonts/truetype/ubuntu/UbuntuMono-R.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
    ]
    for path in candidates:
        if os.path.isfile(path):
            return ImageFont.truetype(path, size=size)
    return ImageFont.load_default()


def add_browser_chrome(page_img: Image.Image, url_label: str) -> Image.Image:
    """Wrap a rendered page screenshot in a clean dark browser window frame."""
    w, h = page_img.size
    bar_h = 38
    border = 2
    out_w = w + border * 2
    out_h = h + bar_h + border * 2

    canvas = Image.new("RGB", (out_w, out_h), (15, 23, 42))
    draw = ImageDraw.Draw(canvas)

    # Outer border + top bar
    draw.rectangle([0, 0, out_w - 1, out_h - 1], fill=(30, 41, 59), outline=(71, 85, 105), width=1)
    draw.rectangle([border, border, out_w - border - 1, bar_h + border - 1], fill=(22, 32, 50))
    draw.line([(border, bar_h + border), (out_w - border - 1, bar_h + border)], fill=(51, 65, 85), width=1)

    # Window traffic-light dots
    dot_y = border + bar_h // 2
    for idx, col in enumerate(((239, 68, 68), (245, 158, 11), (34, 197, 94))):
        cx = border + 16 + idx * 16
        draw.ellipse([cx - 5, dot_y - 5, cx + 5, dot_y + 5], fill=col)

    # URL pill
    pill_l = border + 68
    pill_r = out_w - border - 14
    pill_t = border + 7
    pill_b = border + bar_h - 7
    draw.rounded_rectangle(
        [pill_l, pill_t, pill_r, pill_b],
        radius=6,
        fill=(15, 23, 42),
        outline=(51, 65, 85),
        width=1,
    )
    font = _load_mono_font(12)
    draw.text((pill_l + 10, pill_t + 5), url_label, fill=(148, 163, 184), font=font)

    canvas.paste(page_img, (border, bar_h + border))
    return canvas


def build_overview_grid(
    framed_images: Dict[str, Image.Image],
    out_path: Path,
    tile_w: int = 500,
    tile_max_h: int = 700,
) -> Path:
    """Create a labeled 2x2 showcase image of all 4 ESP32 Web UIs."""
    order = ["flasher", "studio", "optics", "settings"]
    present = [k for k in order if k in framed_images]
    if not present:
        raise ValueError("No images available to build overview grid")

    pad = 24
    header_h = 68
    label_h = 30
    cols = 2
    rows = (len(present) + 1) // 2

    scaled_tiles: List[Tuple[PageSpec, Image.Image]] = []
    actual_tile_h = 0
    for key in present:
        im = framed_images[key]
        scale = tile_w / im.width
        new_h = int(round(im.height * scale))
        resized = im.resize((tile_w, new_h), Image.Resampling.LANCZOS)
        if new_h > tile_max_h:
            cropped = resized.crop((0, 0, tile_w, tile_max_h))
            # Subtle bottom fade to indicate scrollable full page below
            fade_h = 44
            overlay = Image.new("RGBA", (tile_w, tile_max_h), (0, 0, 0, 0))
            odraw = ImageDraw.Draw(overlay)
            for dy in range(fade_h):
                alpha = int(215 * (dy / fade_h) ** 1.6)
                y = tile_max_h - fade_h + dy
                odraw.line([(0, y), (tile_w, y)], fill=(11, 17, 32, alpha))
            cropped = Image.alpha_composite(cropped.convert("RGBA"), overlay).convert("RGB")
            resized = cropped
        actual_tile_h = max(actual_tile_h, resized.height)
        scaled_tiles.append((PAGE_BY_KEY[key], resized))

    grid_w = pad + cols * tile_w + (cols - 1) * pad + pad
    grid_h = header_h + rows * (label_h + actual_tile_h) + (rows + 1) * pad

    bg = Image.new("RGB", (grid_w, grid_h), (11, 17, 32))
    draw = ImageDraw.Draw(bg)

    title_font = _load_font(22, bold=True)
    sub_font = _load_font(13, bold=False)
    lbl_font = _load_font(15, bold=True)
    route_font = _load_mono_font(13)

    draw.text(
        (pad, 16),
        "ESP32-C6 Wi-Fi SWD Bridge — Live Web Suite (Port 8080)",
        fill=(241, 245, 249),
        font=title_font,
    )
    draw.text(
        (pad, 44),
        "Rendered directly from esphome/components/{n32_swd_bridge,raz_studio_html,raz_optics_html,raz_settings_html}.h",
        fill=(148, 163, 184),
        font=sub_font,
    )

    for idx, (spec, tile) in enumerate(scaled_tiles):
        r, c = divmod(idx, cols)
        x = pad + c * (tile_w + pad)
        y = header_h + pad + r * (label_h + actual_tile_h + pad)
        draw.text((x + 2, y + 4), spec.title, fill=(56, 189, 248), font=lbl_font)
        route_txt = spec.route
        rbbox = draw.textbbox((0, 0), route_txt, font=route_font)
        rw = rbbox[2] - rbbox[0]
        draw.text((x + tile_w - rw - 4, y + 6), route_txt, fill=(148, 163, 184), font=route_font)
        bg.paste(tile, (x, y + label_h))
        draw.rectangle(
            [x, y + label_h, x + tile.width - 1, y + label_h + tile.height - 1],
            outline=(51, 65, 85),
            width=1,
        )

    out_path.parent.mkdir(parents=True, exist_ok=True)
    bg.save(out_path, optimize=True)
    return out_path


def render_previews(
    components_dir: Path = DEFAULT_COMPONENTS_DIR,
    out_dir: Path = DEFAULT_OUT_DIR,
    pages: Optional[List[str]] = None,
    flash_bin: Optional[Path] = None,
    viewport_width: int = 600,
    demo_state: bool = True,
    chrome: bool = True,
    overview: bool = True,
) -> Dict[str, Path]:
    """Extract live HTML from C++ headers and render PNG previews."""
    page_keys = pages or [p.key for p in PAGE_SPECS]
    for k in page_keys:
        if k not in PAGE_BY_KEY:
            raise ValueError(f"Unknown page key: {k!r}. Choose from {list(PAGE_BY_KEY)}")

    state = MockBridgeState(components_dir=components_dir, flash_bin=flash_bin, live_reload=False)
    server, port, _ = start_mock_server(state)
    base_url = f"http://127.0.0.1:{port}"

    out_dir.mkdir(parents=True, exist_ok=True)
    tmp_raw_dir = out_dir / ".tmp_raw"
    saved: Dict[str, Path] = {}
    framed_imgs: Dict[str, Image.Image] = {}

    try:
        raw_paths = _capture_pages_webkit(
            base_url=base_url,
            page_keys=page_keys,
            raw_dir=tmp_raw_dir,
            viewport_width=viewport_width,
            demo_state=demo_state,
        )
        for key in page_keys:
            spec = PAGE_BY_KEY[key]
            with Image.open(raw_paths[key]) as raw_im:
                im = raw_im.convert("RGB")
            if chrome:
                im = add_browser_chrome(im, spec.url_label)
            dest = out_dir / spec.filename
            im.save(dest, optimize=True)
            saved[key] = dest
            framed_imgs[key] = im

        if overview and len(framed_imgs) >= 2:
            ov_path = out_dir / "web_overview.png"
            build_overview_grid(framed_imgs, ov_path)
            saved["overview"] = ov_path
    finally:
        server.shutdown()
        server.server_close()
        if tmp_raw_dir.exists():
            for f in tmp_raw_dir.iterdir():
                try:
                    f.unlink()
                except OSError:
                    pass
            try:
                tmp_raw_dir.rmdir()
            except OSError:
                pass

    return saved


def serve_interactive(
    components_dir: Path,
    flash_bin: Optional[Path],
    host: str,
    port: int,
) -> None:
    """Serve live HTML directly from C++ headers + mock API for browser preview."""
    state = MockBridgeState(components_dir=components_dir, flash_bin=flash_bin, live_reload=True)
    server, actual_port, _ = start_mock_server(state, host=host, port=port)
    print(f"Serving live ESP32 Web UIs from {components_dir} (auto-reloads headers on refresh):")
    for spec in PAGE_SPECS:
        print(f"  {spec.title:30s} -> http://{host}:{actual_port}{spec.route}")
    print("Press Ctrl+C to stop.")
    try:
        while True:
            time.sleep(0.5)
    except KeyboardInterrupt:
        print("\nStopping mock bridge server.")
    finally:
        server.shutdown()
        server.server_close()


def parse_args(argv: Optional[List[str]] = None) -> argparse.Namespace:
    ap = argparse.ArgumentParser(
        description="Render or serve live previews of the ESP32 Web UIs directly from the C++ headers."
    )
    ap.add_argument(
        "--components-dir",
        type=Path,
        default=DEFAULT_COMPONENTS_DIR,
        help=f"Directory containing the ESPHome HTML headers (default: {DEFAULT_COMPONENTS_DIR})",
    )
    ap.add_argument(
        "--out-dir",
        type=Path,
        default=DEFAULT_OUT_DIR,
        help=f"Output directory for rendered PNGs (default: {DEFAULT_OUT_DIR})",
    )
    ap.add_argument(
        "--pages",
        nargs="+",
        choices=list(PAGE_BY_KEY.keys()) + ["all"],
        default=["all"],
        help="Pages to render (default: all)",
    )
    ap.add_argument(
        "--flash-bin",
        type=Path,
        default=None,
        help="4 MB SPI flash dump for Studio thumbnails & mock SPI reads",
    )
    ap.add_argument(
        "--width",
        type=int,
        default=600,
        help="Browser viewport width in CSS pixels (default: 600)",
    )
    ap.add_argument(
        "--raw",
        action="store_true",
        help="Skip connected-state demo hooks (capture initial page load only)",
    )
    ap.add_argument(
        "--no-chrome",
        action="store_true",
        help="Do not add the dark browser title/URL bar frame around individual PNGs",
    )
    ap.add_argument(
        "--no-overview",
        action="store_true",
        help="Skip generating the 2x2 web_overview.png composite",
    )
    ap.add_argument(
        "--serve",
        action="store_true",
        help="Run a live local HTTP server serving the extracted HTML + mock API (no screenshots)",
    )
    ap.add_argument("--host", default="127.0.0.1", help="Bind host for --serve (default: 127.0.0.1)")
    ap.add_argument("--port", type=int, default=8080, help="Bind port for --serve (default: 8080)")
    ap.add_argument("--_capture-worker", nargs=5, metavar=("URL", "RAW_DIR", "WIDTH", "DEMO", "PAGES"), help=argparse.SUPPRESS)
    return ap.parse_args(argv)


def main(argv: Optional[List[str]] = None) -> int:
    args = parse_args(argv)
    if args._capture_worker:
        base_url, raw_dir_s, width_s, demo_s, pages_csv = args._capture_worker
        _capture_pages_webkit_inproc(
            base_url=base_url,
            page_keys=[p for p in pages_csv.split(",") if p],
            raw_dir=Path(raw_dir_s),
            viewport_width=int(width_s),
            demo_state=(demo_s == "1"),
        )
        return 0
    if args.serve:
        serve_interactive(
            components_dir=args.components_dir,
            flash_bin=args.flash_bin,
            host=args.host,
            port=args.port,
        )
        return 0

    page_keys = [p.key for p in PAGE_SPECS] if "all" in args.pages else args.pages
    saved = render_previews(
        components_dir=args.components_dir,
        out_dir=args.out_dir,
        pages=page_keys,
        flash_bin=args.flash_bin,
        viewport_width=args.width,
        demo_state=not args.raw,
        chrome=not args.no_chrome,
        overview=not args.no_overview,
    )
    for key, path in saved.items():
        with Image.open(path) as im:
            print(f"Wrote {path} ({im.width}x{im.height})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
