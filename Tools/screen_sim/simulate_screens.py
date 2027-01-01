#!/usr/bin/env python3
"""
RAZ-RE XD0011 Source-Driven 128x160 TFT Screen Simulator

Compiles and executes the ACTUAL bare-metal C firmware UI sources directly from
Firmware/keil-mdk/src/ (main.c, settings.c, fft_analyzer.c, gallery.c,
serial_rpc.c, serial_boot.c, nv3029.c) against a lightweight host N32G031 HAL
and virtual 128x160 RGB565 NV3029 display controller.

Any edit made to the firmware C source code (colors, strings, font5x8 glyphs,
coordinates, settings rows, FFT math/scaling, terminal layout, progress bars)
is automatically rebuilt and reflected pixel-for-pixel in the rendered PNGs.

Usage examples:
  python3 Tools/screen_sim/simulate_screens.py --out-dir Firmware/images/sim
  python3 Tools/screen_sim/simulate_screens.py --modes dashboard settings fft --scale 4
  python3 Tools/screen_sim/simulate_screens.py --modes fft --fft-range 5 --fft-tones 12000:0.8,31500:0.4
  python3 Tools/screen_sim/simulate_screens.py --modes fft --fft-pga --fft-pin PA1
"""

from __future__ import annotations

import argparse
import ctypes
import hashlib
import math
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple

import numpy as np
from PIL import Image, ImageDraw

LCD_W = 128
LCD_H = 160

# Exact calibrated sampling rates matching k_fft_ranges[] in fft_analyzer.c
FFT_RANGE_FS_HZ = [
    2000,    # 0:  1 kHz
    5000,    # 1:  2.5 kHz
    10000,   # 2:  5 kHz
    20000,   # 3: 10 kHz
    40000,   # 4: 20 kHz (default)
    100000,  # 5: 50 kHz
    200000,  # 6: 100 kHz
    400000,  # 7: 200 kHz
]

FFT_PIN_MACROS = {
    "PA0": "FFT_INPUT_PA0",
    "PA1": "FFT_INPUT_PA1",
    "PA2": "FFT_INPUT_PA2",
    "PA3": "FFT_INPUT_PA3",
    "PA4": "FFT_INPUT_PA4",
    "PB2": "FFT_INPUT_PB2",
}

# Exact calibrated sampling rates matching k_scope_ranges[] in oscilloscope.c
SCOPE_RANGE_FS_HZ = [
    400000,  # 0:  80 us/div (320 us span)
    200000,  # 1: 160 us/div (640 us span)
    100000,  # 2: 320 us/div (1.28 ms span)
    40000,   # 3: 800 us/div (3.20 ms span, default)
    20000,   # 4: 1.6 ms/div (6.40 ms span)
    10000,   # 5: 3.2 ms/div (12.8 ms span)
    5000,    # 6: 6.4 ms/div (25.6 ms span)
    2000,    # 7:  16 ms/div (64.0 ms span)
]

# TDR range step ticks and sample counts matching k_tdr_ranges[] in tdr.c
TDR_RANGES = [
    (64, 1),   # 0: 2x Zoom (64 pts x 2 px, 20.83 ns/step)
    (128, 1),  # 1: 1 tick/px (default, 20.83 ns/px)
    (128, 2),  # 2: 2 ticks/px (41.67 ns/px)
    (128, 4),  # 3: 4 ticks/px (83.33 ns/px)
]
TDR_VF_PRESETS = [66, 70, 78, 85]

DEFAULT_MODES = [
    "home",
    "dashboard",
    "scope",
    "fft",
    "tdr",
    "tdr_shrt",
    "settings",
    "settings_p2",
    "gallery",
    "serial_terminal",
    "serial_boot",
    "snake",
    "snake_gameover",
]

ALL_MODES = [
    "home",
    "home_dark",
    "dashboard",
    "dashboard_charging",
    "low_batt",
    "uart_mode",
    "settings",
    "settings_p2",
    "scope",
    "scope_hold",
    "fft",
    "fft_pin",
    "tdr",
    "tdr_shrt",
    "tdr_mtch",
    "tdr_fast",
    "gallery",
    "gallery_boost",
    "serial_terminal",
    "serial_boot",
    "serial_boot_wait",
    "snake",
    "snake_gameover",
    "overview",
]


def _repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def _sim_c_dir() -> Path:
    return Path(__file__).resolve().parent / "sim_c"


def _default_flash_bin() -> Optional[Path]:
    candidates = [
        _repo_root() / "Variants" / "XD0011" / "Flavors" / "strawberry_peach_gush" / "raz_spiflash_856016_4096KB.bin",
        _repo_root() / "Variants" / "XD0011" / "Flavors" / "frozen_dragonfruit_lemon" / "raz_spiflash_856016_4096KB.bin",
        _repo_root() / "Variants" / "XD0011" / "Flavors" / "blueberry_punch" / "raz_spiflash_856016_4096KB.bin",
        _repo_root() / "Variants" / "XD0011" / "Flavors" / "triple berry punch" / "triple_berry_punch_spiflash_856016_4096KB.bin",
    ]
    for cand in candidates:
        if cand.is_file():
            return cand
    return None


def _rgb565_to_rgb888(fb_u16: np.ndarray) -> np.ndarray:
    """Convert 160x128 uint16 RGB565 framebuffer to 160x128x3 uint8 RGB888."""
    r = ((fb_u16 >> 11) & 0x1F).astype(np.uint16)
    g = ((fb_u16 >> 5) & 0x3F).astype(np.uint16)
    b = (fb_u16 & 0x1F).astype(np.uint16)
    r8 = ((r << 3) | (r >> 2)).astype(np.uint8)
    g8 = ((g << 2) | (g >> 4)).astype(np.uint8)
    b8 = ((b << 3) | (b >> 2)).astype(np.uint8)
    return np.stack([r8, g8, b8], axis=-1)


def _strip_arm_asm(src: str) -> str:
    """Neutralize ARM-specific inline `__asm volatile(...)` statements for host gcc."""
    return re.sub(r"__asm\s+volatile\s*\([^;]*?\)\s*;", "((void)0);", src, flags=re.DOTALL)


def _patch_dma_ptr_casts(src: str) -> str:
    """Widen 32-bit pointer casts passed to mock DMA calls to uintptr_t on 64-bit hosts."""
    patterns = [
        (r"\(uint32_t\)\s*&\s*\(NV3029_SPI->DAT\)", "(uintptr_t)&(NV3029_SPI->DAT)"),
        (r"\(uint32_t\)\s*&sFLASH_SPI->DAT", "(uintptr_t)&sFLASH_SPI->DAT"),
        (r"\(uint32_t\)\s*&SRPC_USART->DAT", "(uintptr_t)&SRPC_USART->DAT"),
        (r"\(uint32_t\)\s*&spi2_dummy_tx", "(uintptr_t)&spi2_dummy_tx"),
        (r"\(uint32_t\)\s*(buff|pattern|buffer|dest_buffer|src_buffer|s_rx_dma_buf|s_tx_dma_buf)\b",
         r"(uintptr_t)\1"),
        (r"\(uint32_t\)\s*\(flash_write_buffer_start\s*\+\s*flash_write_bytes_written\)",
         "(uintptr_t)(flash_write_buffer_start + flash_write_bytes_written)"),
    ]
    out = src
    for pat, repl in patterns:
        out = re.sub(pat, repl, out)
    return out


def _replace_c_function_body(src: str, signature_regex: str, replacement: str) -> str:
    """Brace-balanced replacement of a C function definition matching signature_regex."""
    m = re.search(signature_regex, src)
    if not m:
        return src
    brace_start = src.find("{", m.end() - 1)
    if brace_start < 0:
        return src
    depth = 0
    idx = brace_start
    while idx < len(src):
        ch = src[idx]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return src[: m.start()] + replacement + src[idx + 1 :]
        idx += 1
    return src


def _patch_serial_boot_host(src: str) -> str:
    """Make serial_boot.c safe to execute on x86-64 host without jumping into ARM code."""
    out = _strip_arm_asm(src)
    out = "extern void sim_sboot_intercept_exit(void);\n" + out
    out = _replace_c_function_body(
        out,
        r"static\s+void\s+sboot_reset_mcu\s*\(\s*void\s*\)\s*\{",
        "static void sboot_reset_mcu(void) { sim_sboot_intercept_exit(); }",
    )
    out = _replace_c_function_body(
        out,
        r"static\s+void\s+sram_spi_to_flash_copier\s*\([^)]*\)\s*\{",
        "static void sram_spi_to_flash_copier(uint32_t spi_addr, uint32_t img_len) { (void)spi_addr; (void)img_len; }",
    )
    out = re.sub(
        r"run_in_sram\s*\([^;]*\)\s*;",
        "sim_sboot_intercept_exit();",
        out,
    )
    out = out.replace('section(".text.sram_copier")', "unused")
    return out


def _crc16_ccitt(data: bytes, seed: int = 0xFFFF) -> int:
    crc = seed
    for byte in data:
        crc ^= (byte << 8) & 0xFFFF
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def _build_sboot_packet(cmd: int, payload: bytes = b"") -> bytes:
    body = bytes([cmd]) + payload
    crc = _crc16_ccitt(body)
    return bytes([0xAA, 0x55]) + body + struct.pack("<H", crc)


def _compute_build_hash(fw_dir: Path, extra_cflags: Sequence[str]) -> str:
    h = hashlib.sha256()
    h.update("v1:".encode())
    h.update(" ".join(extra_cflags).encode())

    watch_files = [
        fw_dir / "src" / "main.c",
        fw_dir / "src" / "nv3029.c",
        fw_dir / "src" / "homescreen.c",
        fw_dir / "src" / "settings.c",
        fw_dir / "src" / "oscilloscope.c",
        fw_dir / "src" / "fft_analyzer.c",
        fw_dir / "src" / "tdr.c",
        fw_dir / "src" / "snake.c",
        fw_dir / "src" / "gallery.c",
        fw_dir / "src" / "serial_rpc.c",
        fw_dir / "src" / "serial_boot.c",
        _sim_c_dir() / "sim_hal.c",
    ]
    for inc_dir in (fw_dir / "inc", _sim_c_dir() / "mock_inc"):
        if inc_dir.is_dir():
            watch_files.extend(sorted(inc_dir.glob("*.h")))

    for path in watch_files:
        if path.is_file():
            h.update(str(path).encode())
            h.update(path.read_bytes())
    return h.hexdigest()[:16]


def compile_firmware_sim_lib(
    fw_dir: Path,
    extra_cflags: Sequence[str] = (),
    cache_root: Optional[Path] = None,
    force_rebuild: bool = False,
) -> Path:
    """Compile actual firmware C sources + host HAL mock into a cached shared library."""
    build_hash = _compute_build_hash(fw_dir, extra_cflags)
    if cache_root is None:
        cache_root = Path(tempfile.gettempdir()) / "raz_screen_sim_cache"
    build_dir = cache_root / build_hash
    so_path = build_dir / "libraz_sim.so"

    if so_path.is_file() and not force_rebuild:
        return so_path

    build_dir.mkdir(parents=True, exist_ok=True)
    sim_c = _sim_c_dir()
    mock_inc = sim_c / "mock_inc"
    fw_inc = fw_dir / "inc"
    fw_src = fw_dir / "src"

    # Stage only the 3 files that need 64-bit pointer-cast or ARM-asm neutralization
    nv3029_staged = build_dir / "nv3029_host.c"
    nv3029_staged.write_text(_patch_dma_ptr_casts((fw_src / "nv3029.c").read_text()))

    srpc_staged = build_dir / "serial_rpc_host.c"
    srpc_staged.write_text(
        _strip_arm_asm(_patch_dma_ptr_casts((fw_src / "serial_rpc.c").read_text()))
    )

    sboot_staged = build_dir / "serial_boot_host.c"
    sboot_staged.write_text(_patch_serial_boot_host((fw_src / "serial_boot.c").read_text()))

    # Rename only the Delay() definition in main.c so Delay(...) calls invoke sim_hal.c's hook
    main_src = (fw_src / "main.c").read_text()
    main_src = re.sub(
        r"void\s+Delay\s*\(\s*volatile\s+uint32_t\s+count\s*\)\s*\{",
        "void fw_Delay(volatile uint32_t count) {",
        main_src,
        count=1,
    )
    main_staged = build_dir / "main_host.c"
    main_staged.write_text(main_src)

    base_flags = [
        "gcc",
        "-O2",
        "-fPIC",
        "-std=gnu11",
        f"-I{mock_inc}",
        f"-I{fw_inc}",
        "-Wno-unused-function",
        "-Wno-unused-parameter",
        "-Wno-unused-variable",
        *extra_cflags,
    ]

    # Compile each translation unit separately so exact firmware file boundaries match Keil AC6
    compile_units = [
        (sim_c / "sim_hal.c", build_dir / "sim_hal.o", []),
        (nv3029_staged, build_dir / "nv3029.o", []),
        (fw_src / "homescreen.c", build_dir / "homescreen.o", []),
        (fw_src / "settings.c", build_dir / "settings.o", []),
        (fw_src / "oscilloscope.c", build_dir / "oscilloscope.o", []),
        (fw_src / "fft_analyzer.c", build_dir / "fft_analyzer.o", []),
        (fw_src / "tdr.c", build_dir / "tdr.o", []),
        (fw_src / "snake.c", build_dir / "snake.o", []),
        (fw_src / "gallery.c", build_dir / "gallery.o", []),
        (srpc_staged, build_dir / "serial_rpc.o", []),
        (sboot_staged, build_dir / "serial_boot.o", []),
        (main_staged, build_dir / "main.o", ["-Dmain=fw_main"]),
    ]

    objs: List[str] = []
    for src_file, obj_file, unit_flags in compile_units:
        cmd = base_flags + unit_flags + ["-c", str(src_file), "-o", str(obj_file)]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(
                f"Failed to compile {src_file.name}:\nCMD: {' '.join(cmd)}\n{res.stderr}"
            )
        objs.append(str(obj_file))

    link_cmd = ["gcc", "-shared", "-o", str(so_path), *objs]
    res = subprocess.run(link_cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"Failed to link simulator library:\n{res.stderr}")

    return so_path


class RazScreenSimulator:
    """High-level Python interface to the compiled native RAZ-RE firmware UI."""

    def __init__(
        self,
        fw_dir: Optional[Path] = None,
        flash_bin: Optional[Path] = None,
        extra_cflags: Sequence[str] = (),
        force_rebuild: bool = False,
    ) -> None:
        self.fw_dir = Path(fw_dir) if fw_dir else (_repo_root() / "Firmware" / "keil-mdk")
        self.so_path = compile_firmware_sim_lib(
            self.fw_dir, extra_cflags=extra_cflags, force_rebuild=force_rebuild
        )
        self.lib = ctypes.CDLL(str(self.so_path))
        self._bind_signatures()
        self.lib.sim_reset_all()

        self.flash_loaded = False
        if flash_bin is None:
            flash_bin = _default_flash_bin()
        if flash_bin is not None and Path(flash_bin).is_file():
            self.load_flash_binary(Path(flash_bin))

    def _bind_signatures(self) -> None:
        lib = self.lib
        lib.sim_reset_all.argtypes = []
        lib.sim_get_framebuffer.restype = ctypes.POINTER(ctypes.c_uint16)
        lib.sim_get_lcd_oob_count.restype = ctypes.c_uint32
        lib.sim_tdr_set_trace.argtypes = [
            ctypes.POINTER(ctypes.c_uint16), ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8
        ]
        lib.sim_flash_clear.argtypes = []
        lib.sim_flash_load.argtypes = [ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32]
        lib.sim_set_ticks.argtypes = [ctypes.c_uint32]
        lib.sim_advance_ticks.argtypes = [ctypes.c_uint32]
        lib.sim_set_telemetry.argtypes = [
            ctypes.c_uint16, ctypes.c_uint8, ctypes.c_uint16,
            ctypes.c_uint16, ctypes.c_uint16, ctypes.c_uint16, ctypes.c_int16,
        ]
        lib.sim_set_rtc.argtypes = [
            ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8,
            ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8,
        ]
        lib.sim_set_lcd_id.argtypes = [ctypes.c_uint8] * 6
        lib.sim_set_board_state.argtypes = [
            ctypes.c_bool, ctypes.c_bool, ctypes.c_bool, ctypes.c_bool, ctypes.c_uint32
        ]
        lib.sim_set_button_hold.argtypes = [ctypes.c_bool, ctypes.c_uint32]
        lib.sim_run_main_dashboard.argtypes = [ctypes.c_int]
        lib.sim_fft_set_samples.argtypes = [ctypes.POINTER(ctypes.c_int16), ctypes.c_uint16]
        lib.sim_srpc_push_rx.argtypes = [ctypes.c_char_p, ctypes.c_uint32]
        lib.sim_srpc_get_tx_log.restype = ctypes.c_char_p
        lib.sim_sboot_run_scenario.argtypes = [
            ctypes.c_uint32, ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32
        ]

        # Firmware functions called directly
        lib.Settings_Init.argtypes = []
        lib.Settings_Enter.argtypes = []
        lib.Settings_Exit.argtypes = [ctypes.c_bool]
        lib.Settings_NextItem.argtypes = []
        lib.Settings_Adjust.argtypes = [ctypes.c_int8]

        lib.Oscilloscope_Enter.argtypes = []
        lib.Oscilloscope_Exit.argtypes = []
        lib.Oscilloscope_Update.argtypes = []
        lib.Oscilloscope_NextTimebase.argtypes = []
        lib.Oscilloscope_NextPin.argtypes = []
        lib.Oscilloscope_ToggleTrigEdge.argtypes = []
        lib.Oscilloscope_ToggleHold.argtypes = []

        lib.FFTAnalyzer_Enter.argtypes = []
        lib.FFTAnalyzer_Exit.argtypes = []
        lib.FFTAnalyzer_Update.argtypes = []
        lib.FFTAnalyzer_NextRange.argtypes = []
        lib.FFTAnalyzer_SecondaryAction.argtypes = []

        lib.TDR_Enter.argtypes = []
        lib.TDR_Exit.argtypes = []
        lib.TDR_Update.argtypes = []
        lib.TDR_NextRange.argtypes = []
        lib.TDR_NextVF.argtypes = []
        lib.TDR_ToggleHwMode.argtypes = []
        lib.TDR_ZeroCalibrate.argtypes = []

        lib.HomeScreen_Enter.argtypes = []
        lib.HomeScreen_Exit.argtypes = []
        lib.HomeScreen_Next.argtypes = []
        lib.HomeScreen_Prev.argtypes = []
        lib.HomeScreen_GetSelected.restype = ctypes.c_uint8
        lib.HomeScreen_SetSelected.argtypes = [ctypes.c_uint8]
        lib.HomeScreen_Update.argtypes = [ctypes.c_bool]

        lib.Snake_Enter.argtypes = []
        lib.Snake_Exit.argtypes = []
        lib.Snake_TurnLeft.argtypes = []
        lib.Snake_TurnRight.argtypes = []
        lib.Snake_Update.argtypes = []
        lib.Snake_IsGameOver.restype = ctypes.c_bool
        lib.Snake_GetTurnQueueLen.restype = ctypes.c_uint8
        lib.Snake_GetDir.restype = ctypes.c_uint8
        lib.Snake_GetHeadPos.restype = ctypes.c_uint8

        lib.Gallery_Enter.argtypes = []
        lib.Gallery_Exit.argtypes = []
        lib.Gallery_Next.argtypes = []
        lib.Gallery_Prev.argtypes = []
        lib.Gallery_Update.argtypes = []

        lib.SerialRPC_Init.argtypes = [ctypes.c_uint32]
        lib.SerialRPC_TermClear.argtypes = [ctypes.c_uint16]
        lib.SerialRPC_TermSetColors.argtypes = [ctypes.c_uint16, ctypes.c_uint16]
        lib.SerialRPC_TermPrintLine.argtypes = [ctypes.c_char_p]
        lib.SerialRPC_Poll.restype = ctypes.c_bool

    def load_flash_binary(self, path: Path) -> None:
        data = path.read_bytes()
        self.lib.sim_flash_clear()
        self.lib.sim_flash_load(data, len(data), 0)
        self.flash_loaded = True

    def lcd_oob_count(self) -> int:
        return int(self.lib.sim_get_lcd_oob_count())

    def framebuffer_rgb565(self) -> np.ndarray:
        ptr = self.lib.sim_get_framebuffer()
        arr = np.ctypeslib.as_array(ptr, shape=(LCD_H, LCD_W))
        return arr.copy()

    def framebuffer_image(self) -> Image.Image:
        rgb = _rgb565_to_rgb888(self.framebuffer_rgb565())
        return Image.fromarray(rgb, mode="RGB")

    # ------------------------------------------------------------------
    # Mode Renderers (executing real firmware C functions)
    # ------------------------------------------------------------------

    def render_home(
        self,
        *,
        selected_app: int = 2,
        wallpaper: bool = True,
        charging: bool = False,
        batt_pct: int = 84,
        hold_ms: int = 0,
        rtc: Tuple[int, int, int, int, int, int] = (27, 1, 1, 12, 34, 0),
    ) -> Image.Image:
        self.lib.sim_reset_all()
        erased = b"\xFF" * 4096
        self.lib.sim_flash_load(erased, len(erased), 0x3FF000)
        self.lib.Settings_Init()
        if not wallpaper:
            # Toggle HOME BG OFF via Page 2
            self.lib.Settings_Enter()
            for _ in range(12):
                self.lib.Settings_NextItem()
            self.lib.Settings_Adjust(1)   # Enter Page 2
            self.lib.Settings_Adjust(-1)  # HOME BG -> OFF
            self.lib.Settings_Exit(False)
        self.lib.sim_set_telemetry(3960, batt_pct, 3010, 1500, 0, 0, 2740)
        self.lib.sim_set_rtc(*rtc)
        self.lib.sim_set_board_state(charging, False, True, True, 10)
        self.lib.HomeScreen_Enter()
        for _ in range(selected_app % 8):
            self.lib.HomeScreen_Next()
        if hold_ms > 0:
            self.lib.sim_set_button_hold(True, hold_ms)
            self.lib.HomeScreen_Update(False)
            self.lib.sim_set_button_hold(False, 0)
        return self.framebuffer_image()

    def render_settings_p2(self, *, pad_gpio_on: bool = True, cursor_row: int = 1) -> Image.Image:
        self.lib.sim_reset_all()
        erased = b"\xFF" * 4096
        self.lib.sim_flash_load(erased, len(erased), 0x3FF000)
        self.lib.Settings_Init()
        self.lib.Settings_Enter()
        for _ in range(12):
            self.lib.Settings_NextItem()
        self.lib.Settings_Adjust(1)  # PAGE 2 >
        if pad_gpio_on:
            self.lib.Settings_NextItem()
            self.lib.Settings_Adjust(1)  # PAD GPIO -> ON
        cur = 1 if pad_gpio_on else 0
        while cur != (cursor_row % 4):
            self.lib.Settings_NextItem()
            cur = (cur + 1) % 4
        return self.framebuffer_image()

    def render_snake(self, *, game_over: bool = False) -> Image.Image:
        self.lib.sim_reset_all()
        # Seed realistic persistent Top-5 high scores in 0x3FF800 ("SNK1")
        tbl = struct.pack(
            "<IHH" + "HBBBB" * 5,
            0x314B4E53, 1, 0,
            38, 1, 1, 0, 34,
            24, 12, 31, 22, 15,
            19, 12, 30, 18, 42,
            11, 12, 29, 9, 5,
            0, 0, 0, 0, 0,
        )
        self.lib.sim_flash_load(tbl, len(tbl), 0x3FF800)
        self.lib.sim_set_rtc(27, 1, 1, 0, 45, 0)
        self.lib.Snake_Enter()

        if not game_over:
            # Advance several steps with turns to showcase directional head, scaly body,
            # tapered tail tip, and red apple with stem/leaf/highlight
            self.lib.sim_advance_ticks(370)
            self.lib.Snake_Update()
            self.lib.Snake_TurnLeft()
            self.lib.sim_advance_ticks(370)
            self.lib.Snake_Update()
            self.lib.sim_advance_ticks(370)
            self.lib.Snake_Update()
            self.lib.Snake_TurnRight()
            self.lib.sim_advance_ticks(370)
            self.lib.Snake_Update()
            return self.framebuffer_image()

        # Run straight into right wall to trigger Game Over + Top-5 table
        for _ in range(25):
            if self.lib.Snake_IsGameOver():
                break
            self.lib.sim_advance_ticks(370)
            self.lib.Snake_Update()
        return self.framebuffer_image()

    def render_dashboard(
        self,
        *,
        batt_mv: int = 3920,
        batt_pct: int = 78,
        vdd_mv: int = 3012,
        pa0_mv: int = 1495,
        tv1_mv: int = 0,
        tv2_mv: int = 0,
        temp_c: float = 27.45,
        rtc: Tuple[int, int, int, int, int, int] = (26, 12, 31, 11, 30, 0),
        charging: bool = False,
        mic_high: bool = False,
        swd_connected: bool = True,
        timeout_enabled: bool = True,
        sleep_remaining_sec: int = 8,
    ) -> Image.Image:
        self.lib.sim_reset_all()
        self.lib.sim_set_telemetry(
            batt_mv, batt_pct, vdd_mv, pa0_mv, tv1_mv, tv2_mv, int(round(temp_c * 100))
        )
        self.lib.sim_set_rtc(*rtc)
        self.lib.sim_set_board_state(
            charging, mic_high, swd_connected, timeout_enabled, sleep_remaining_sec
        )
        self.lib.sim_run_main_dashboard(0)
        return self.framebuffer_image()

    def render_dashboard_charging(self) -> Image.Image:
        return self.render_dashboard(
            batt_mv=4120,
            batt_pct=94,
            vdd_mv=3008,
            pa0_mv=1502,
            temp_c=31.20,
            charging=True,
            mic_high=False,
            swd_connected=True,
            timeout_enabled=True,
            sleep_remaining_sec=10,
        )

    def render_dashboard_fft_hold(self) -> Image.Image:
        self.lib.sim_reset_all()
        self.lib.sim_set_telemetry(3920, 78, 3012, 1495, 0, 0, 2745)
        self.lib.sim_set_rtc(26, 12, 31, 11, 30, 12)
        self.lib.sim_set_board_state(False, False, True, True, 9)
        self.lib.sim_run_main_dashboard(3)
        return self.framebuffer_image()

    def render_low_batt(self) -> Image.Image:
        self.lib.sim_reset_all()
        self.lib.sim_set_telemetry(3040, 1, 2995, 0, 0, 0, 2510)
        self.lib.sim_set_board_state(False, False, False, True, 3)
        self.lib.sim_run_main_dashboard(1)
        return self.framebuffer_image()

    def render_uart_mode(self) -> Image.Image:
        self.lib.sim_reset_all()
        self.lib.sim_set_board_state(False, False, False, True, 10)
        self.lib.sim_run_main_dashboard(2)
        return self.framebuffer_image()

    def render_settings(
        self,
        *,
        cursor_row: int = 5,
        tv1_auto: bool = True,
        bright_steps: int = 2,
    ) -> Image.Image:
        self.lib.sim_reset_all()
        # Erase settings sector in virtual flash so Settings_Init() loads clean firmware defaults
        # (unless flash already had a valid SET1 header; clearing 0x3FF000 guarantees predictable UI)
        erased = b"\xFF" * 4096
        self.lib.sim_flash_load(erased, len(erased), 0x3FF000)

        self.lib.Settings_Init()
        self.lib.Settings_Enter()

        # Adjust brightness slightly if requested (default 50% -> +2 = 70%)
        for _ in range(abs(bright_steps)):
            self.lib.Settings_Adjust(1 if bright_steps > 0 else -1)

        # Navigate to TV1 (row 5) and optionally set to AUTO (cyan) to showcase 3-state color UI
        for _ in range(5):
            self.lib.Settings_NextItem()
        if tv1_auto:
            self.lib.Settings_Adjust(1)  # OFF -> AUTO

        # Move cursor to desired row (wraps around 13 items)
        cur = 5
        while cur != (cursor_row % 13):
            self.lib.Settings_NextItem()
            cur = (cur + 1) % 13

        return self.framebuffer_image()

    def render_scope(
        self,
        *,
        range_idx: int = 3,
        freq_hz: float = 1000.0,
        vpp_v: float = 2.40,
        waveform: str = "sine",
        pin_steps: int = 0,
        hold_mode: bool = False,
        falling_edge: bool = False,
        frames: int = 2,
    ) -> Image.Image:
        """Run the actual Oscilloscope engine in oscilloscope.c on synthetic ADC samples."""
        self.lib.sim_reset_all()
        self.lib.sim_set_telemetry(3920, 78, 3000, 1500, 0, 0, 2745)
        self.lib.Oscilloscope_Enter()

        steps = (range_idx - 3) % len(SCOPE_RANGE_FS_HZ)
        for _ in range(steps):
            self.lib.Oscilloscope_NextTimebase()
        for _ in range(pin_steps):
            self.lib.Oscilloscope_NextPin()
        if falling_edge:
            self.lib.Oscilloscope_ToggleTrigEdge()

        fs = SCOPE_RANGE_FS_HZ[range_idx % len(SCOPE_RANGE_FS_HZ)]
        n = np.arange(256, dtype=np.float64)
        amp_adc = (vpp_v / 2.0) * (4095.0 / 3.0)

        for f_idx in range(max(1, frames)):
            self.lib.sim_advance_ticks(160)
            phase = 0.9 + f_idx * 0.4
            if waveform == "square":
                sig = 2048.0 + amp_adc * np.sign(np.sin(2.0 * math.pi * freq_hz * n / fs + phase))
            else:
                sig = 2048.0 + amp_adc * np.sin(2.0 * math.pi * freq_hz * n / fs + phase)
            samples = np.clip(np.round(sig), 0, 4095).astype(np.int16)
            self.lib.sim_fft_set_samples(
                samples.ctypes.data_as(ctypes.POINTER(ctypes.c_int16)), 256
            )
            self.lib.Oscilloscope_Update()

        if hold_mode:
            self.lib.Oscilloscope_ToggleHold()

        return self.framebuffer_image()

    def render_tdr(
        self,
        *,
        fault: str = "open",
        distance_m: float = 42.5,
        range_idx: int = 1,
        vf_idx: int = 0,
        fast_mode: bool = False,
        zero_cal: bool = False,
        noise_adc: float = 12.0,
        seed: int = 7,
    ) -> Image.Image:
        """Run the actual TDR ETS engine in tdr.c on a synthetic physical cable waveform."""
        self.lib.sim_reset_all()
        self.lib.TDR_Enter()

        # Default range_idx on entry is 1 (1 tick/px); step to target range
        for _ in range((range_idx - 1) % len(TDR_RANGES)):
            self.lib.TDR_NextRange()
        for _ in range(vf_idx % len(TDR_VF_PRESETS)):
            self.lib.TDR_NextVF()
        if fast_mode:
            self.lib.TDR_ToggleHwMode()

        num_pts, step_ticks = TDR_RANGES[range_idx % len(TDR_RANGES)]
        vf = TDR_VF_PRESETS[vf_idx % len(TDR_VF_PRESETS)] / 100.0
        hw_mode = 1 if fast_mode else 0
        rng = np.random.default_rng(seed)

        # Physical step-response builder with smooth ~2-bin ADC aperture edge
        t0_idx = 8.0
        v_low = 120.0
        v_plat = 1980.0
        v_high = 3840.0

        def _sigmoid(x: np.ndarray, center: float, width: float = 0.65) -> np.ndarray:
            return 1.0 / (1.0 + np.exp(-np.clip((x - center) / width, -20.0, 20.0)))

        x = np.arange(num_pts, dtype=np.float64)

        if zero_cal:
            # Open-lead calibration trace rises directly to v_high at t0_idx
            cal_tr = v_low + (v_high - v_low) * _sigmoid(x, t0_idx)
            cal_u16 = np.clip(np.round(cal_tr), 0, 4095).astype(np.uint16)
            self.lib.sim_tdr_set_trace(
                cal_u16.ctypes.data_as(ctypes.POINTER(ctypes.c_uint16)),
                num_pts, step_ticks, hw_mode,
            )
            self.lib.TDR_ZeroCalibrate()
            # Advance past 1.2s banner so normal fault readout is shown on the subsequent capture
            self.lib.sim_advance_ticks(1500)

        # Round-trip time dt_ns = distance_m / (0.149896229 * vf)
        dt_ns = distance_m / (0.149896229 * vf)
        step_ns = step_ticks * (1000.0 / 48.0)
        flt_idx = t0_idx + (dt_ns / step_ns)

        tr = v_low + (v_plat - v_low) * _sigmoid(x, t0_idx)
        if fault == "open":
            tr += (v_high - v_plat) * _sigmoid(x, flt_idx)
        elif fault == "short":
            tr -= (v_plat - v_low) * _sigmoid(x, flt_idx)
        # else "matched": stays flat at v_plat

        if noise_adc > 0.0:
            tr += rng.normal(0.0, noise_adc, size=num_pts)

        tr_u16 = np.clip(np.round(tr), 0, 4095).astype(np.uint16)
        self.lib.sim_tdr_set_trace(
            tr_u16.ctypes.data_as(ctypes.POINTER(ctypes.c_uint16)),
            num_pts, step_ticks, hw_mode,
        )
        self.lib.sim_advance_ticks(200)
        self.lib.TDR_Update()
        return self.framebuffer_image()

    def render_fft(
        self,
        *,
        range_idx: int = 4,
        tones_hz_amp: Optional[Sequence[Tuple[float, float]]] = None,
        noise_amp: float = 0.008,
        frames: int = 5,
        hold_mode: bool = False,
        pga_steps: int = 0,
        seed: int = 42,
    ) -> Image.Image:
        """Run the actual 256-point Q15 FFT engine in fft_analyzer.c on synthetic ADC samples."""
        self.lib.sim_reset_all()
        self.lib.FFTAnalyzer_Enter()

        # Default entry range is index 4 (20 kHz); step via FFTAnalyzer_NextRange() to target
        steps = (range_idx - 4) % len(FFT_RANGE_FS_HZ)
        for _ in range(steps):
            self.lib.FFTAnalyzer_NextRange()

        for _ in range(pga_steps):
            self.lib.FFTAnalyzer_SecondaryAction()

        fs = FFT_RANGE_FS_HZ[range_idx % len(FFT_RANGE_FS_HZ)]
        if tones_hz_amp is None:
            # Default 1 kHz 50% square-wave harmonics on 20 kHz span (or scaled to active span):
            # Clean odd harmonics (1, 3, 5, 7, 9, 11...) decaying as 1/n
            nyq = fs / 2.0
            f0 = nyq * 0.05  # 1.00 kHz on 20 kHz span
            tones_hz_amp = [
                (f0 * h, 0.85 / h) for h in (1, 3, 5, 7, 9, 11, 13, 15) if f0 * h < nyq * 0.95
            ]

        rng = np.random.default_rng(seed)
        n = np.arange(256, dtype=np.float64)

        # Render several consecutive frames with slight amplitude dip on the last frame so
        # decaying white peak-hold dots visibly float just above the live bars!
        for f_idx in range(max(1, frames)):
            self.lib.sim_advance_ticks(55)
            # Peak on early frames, slight natural settle on final frame -> visible peak-hold caps
            env = 1.0 if f_idx < (frames - 2) else (0.82 if f_idx == frames - 2 else 0.68)
            sig = np.full(256, 2048.0, dtype=np.float64)  # VDD/2 mid-rail bias
            phase_off = f_idx * 0.73
            for freq_hz, amp in tones_hz_amp:
                sig += (amp * env * 1900.0) * np.sin(2.0 * math.pi * freq_hz * n / fs + phase_off)
            if noise_amp > 0.0:
                sig += rng.normal(0.0, noise_amp * 1900.0, size=256)
            samples = np.clip(np.round(sig), 0, 4095).astype(np.int16)
            self.lib.sim_fft_set_samples(
                samples.ctypes.data_as(ctypes.POINTER(ctypes.c_int16)), 256
            )
            self.lib.FFTAnalyzer_Update()

        if hold_mode:
            self.lib.FFTAnalyzer_SecondaryAction()

        return self.framebuffer_image()

    def render_gallery(self, entry_index: int = 0) -> Image.Image:
        self.lib.sim_reset_all()
        if not self.flash_loaded:
            # Generate a clean synthetic RGB565 gradient fallback at stock address 0x000008
            yy, xx = np.mgrid[0:LCD_H, 0:LCD_W]
            r = ((xx * 31) // (LCD_W - 1)).astype(np.uint16)
            g = ((yy * 63) // (LCD_H - 1)).astype(np.uint16)
            b = (((LCD_W - 1 - xx) * 31) // (LCD_W - 1)).astype(np.uint16)
            px = ((r << 11) | (g << 5) | b).astype(">u2").tobytes()
            self.lib.sim_flash_load(px, len(px), 0x000008)
            self.lib.sim_flash_load(px, len(px), 0x00A008)

        self.lib.Gallery_Enter()
        for _ in range(entry_index):
            self.lib.Gallery_Next()
        return self.framebuffer_image()

    def render_serial_terminal(self, commands: Optional[Sequence[str]] = None) -> Image.Image:
        self.lib.sim_reset_all()
        self.lib.SerialRPC_Init(115200)
        self.lib.SerialRPC_TermClear(0x0000)

        if commands is None:
            commands = [
                "!COLOR 07FF 0000",
                "RAZ-RE SERIAL RPC",
                "!COLOR 7BEF 0000",
                "---------------------",
                "!COLOR 07E0 0000",
                "> !PING",
                "OK PONG",
                "> !STAT",
                "BAT=3920mV 78% 27.4C",
                "> !TIME",
                "2026-12-31 11:30:00",
                "!COLOR FFE0 0000",
                "> !RECT / !TXT DEMO:",
                "!RECT 4 108 120 46 000F",
                "!RECT 4 108 120 1 07FF",
                "!RECT 4 153 120 1 07FF",
                "!TXT 10 116 1 FFFF 000F 115200 8N1 USART1",
                "!TXT 10 128 1 07E0 000F 2-Wire & 1-Wire CC",
                "!TXT 10 140 1 FFE0 000F DMA CH1/CH2 Active",
            ]

        for line in commands:
            raw = (line + "\n").encode("ascii")
            self.lib.sim_srpc_push_rx(raw, len(raw))
            self.lib.SerialRPC_Poll()

        return self.framebuffer_image()

    def render_serial_boot(
        self,
        *,
        baud: int = 57600,
        total_size: int = 43792,
        progress_pct: int = 65,
        waiting_only: bool = False,
    ) -> Image.Image:
        self.lib.sim_reset_all()
        self.lib.sim_set_telemetry(3950, 82, 3010, 0, 0, 0, 2600)

        if waiting_only:
            # No packets -> displays WAITING FOR HOST... + AUTO-RESET IN 59s
            self.lib.sim_sboot_run_scenario(baud, b"", 0, 10000)
            return self.framebuffer_image()

        # Build authentic CRC16-framed HELLO + DATA packets up to progress_pct
        dummy_fw = bytes((i * 37 + 13) & 0xFF for i in range(total_size))
        crc32_val = zlib.crc32(dummy_fw) & 0xFFFFFFFF

        stream = bytearray()
        stream += _build_sboot_packet(0x01, struct.pack("<II", total_size, crc32_val))

        target_bytes = min(total_size, max(512, int((total_size * progress_pct) / 100)))
        seq = 0
        off = 0
        while off < target_bytes:
            chunk = dummy_fw[off : min(off + 512, total_size)]
            stream += _build_sboot_packet(0x02, struct.pack("<HH", seq, len(chunk)) + chunk)
            seq += 1
            off += len(chunk)

        raw = bytes(stream)
        self.lib.sim_sboot_run_scenario(baud, raw, len(raw), 10000)
        return self.framebuffer_image()


def scale_image(img: Image.Image, scale: int, bezel: bool = False) -> Image.Image:
    """Nearest-neighbor integer upscale with optional clean TFT bezel."""
    out = img.resize((img.width * scale, img.height * scale), Image.Resampling.NEAREST)
    if not bezel:
        return out

    pad = max(8, 4 * scale)
    framed = Image.new("RGB", (out.width + pad * 2, out.height + pad * 2), (24, 26, 32))
    draw = ImageDraw.Draw(framed)
    draw.rounded_rectangle(
        [0, 0, framed.width - 1, framed.height - 1],
        radius=max(6, 3 * scale),
        fill=(24, 26, 32),
        outline=(70, 76, 88),
        width=2,
    )
    draw.rectangle(
        [pad - 2, pad - 2, pad + out.width + 1, pad + out.height + 1],
        outline=(45, 50, 60),
        width=2,
    )
    framed.paste(out, (pad, pad))
    return framed


def make_overview_grid(
    screens: Sequence[Tuple[str, Image.Image]],
    scale: int = 2,
    cols: int = 3,
) -> Image.Image:
    """Arrange rendered screens into a clean labeled showcase grid."""
    tile_w = LCD_W * scale
    tile_h = LCD_H * scale
    pad_x = 18
    pad_y = 18
    label_h = 24
    border = 4

    rows = (len(screens) + cols - 1) // cols
    grid_w = pad_x + cols * (tile_w + border * 2 + pad_x)
    grid_h = pad_y + rows * (tile_h + border * 2 + label_h + pad_y)

    canvas = Image.new("RGB", (grid_w, grid_h), (18, 20, 26))
    draw = ImageDraw.Draw(canvas)

    for idx, (label, img) in enumerate(screens):
        r = idx // cols
        c = idx % cols
        x = pad_x + c * (tile_w + border * 2 + pad_x)
        y = pad_y + r * (tile_h + border * 2 + label_h + pad_y)

        # Panel bezel
        draw.rounded_rectangle(
            [x, y, x + tile_w + border * 2 - 1, y + tile_h + border * 2 - 1],
            radius=6,
            fill=(30, 34, 44),
            outline=(78, 86, 102),
            width=2,
        )
        up = img.resize((tile_w, tile_h), Image.Resampling.NEAREST)
        canvas.paste(up, (x + border, y + border))

        # Centered caption under each panel
        bbox = draw.textbbox((0, 0), label)
        tw = bbox[2] - bbox[0]
        tx = x + (tile_w + border * 2 - tw) // 2
        ty = y + tile_h + border * 2 + 6
        draw.text((tx, ty), label, fill=(220, 226, 236))

    return canvas


def _parse_tones(spec: Optional[str]) -> Optional[List[Tuple[float, float]]]:
    if not spec:
        return None
    out: List[Tuple[float, float]] = []
    for item in spec.split(","):
        item = item.strip()
        if not item:
            continue
        if ":" in item:
            f_str, a_str = item.split(":", 1)
            out.append((float(f_str), float(a_str)))
        else:
            out.append((float(item), 0.7))
    return out


def generate_mode_images(
    sim: RazScreenSimulator,
    modes: Sequence[str],
    *,
    fft_range: int = 4,
    fft_tones: Optional[Sequence[Tuple[float, float]]] = None,
    fft_pga_steps: int = 0,
) -> Dict[str, Image.Image]:
    results: Dict[str, Image.Image] = {}

    dispatch = {
        "home": lambda: sim.render_home(selected_app=2, wallpaper=True),
        "home_dark": lambda: sim.render_home(selected_app=7, wallpaper=False, charging=True, hold_ms=730),
        "dashboard": lambda: sim.render_dashboard(),
        "dashboard_charging": lambda: sim.render_dashboard_charging(),
        "low_batt": lambda: sim.render_low_batt(),
        "uart_mode": lambda: sim.render_uart_mode(),
        "settings": lambda: sim.render_settings(),
        "settings_p2": lambda: sim.render_settings_p2(),
        "scope": lambda: sim.render_scope(range_idx=3, freq_hz=1000.0, vpp_v=2.40, waveform="sine"),
        "scope_hold": lambda: sim.render_scope(range_idx=3, freq_hz=1000.0, vpp_v=2.40, hold_mode=True),
        "fft": lambda: sim.render_fft(
            range_idx=fft_range, tones_hz_amp=fft_tones, pga_steps=fft_pga_steps
        ),
        "fft_pin": lambda: sim.render_fft(
            range_idx=fft_range, tones_hz_amp=fft_tones, hold_mode=True
        ),
        "tdr": lambda: sim.render_tdr(fault="open", distance_m=42.5, range_idx=1, vf_idx=0, zero_cal=True),
        "tdr_shrt": lambda: sim.render_tdr(fault="short", distance_m=18.0, range_idx=0, vf_idx=0, zero_cal=True),
        "tdr_mtch": lambda: sim.render_tdr(fault="matched", range_idx=1, vf_idx=0, zero_cal=True),
        "tdr_fast": lambda: sim.render_tdr(fault="open", distance_m=28.0, range_idx=0, vf_idx=1, fast_mode=True),
        "gallery": lambda: sim.render_gallery(entry_index=0),
        "gallery_boost": lambda: sim.render_gallery(entry_index=1),
        "serial_terminal": lambda: sim.render_serial_terminal(),
        "serial_boot": lambda: sim.render_serial_boot(progress_pct=65),
        "serial_boot_wait": lambda: sim.render_serial_boot(waiting_only=True),
        "snake": lambda: sim.render_snake(game_over=False),
        "snake_gameover": lambda: sim.render_snake(game_over=True),
    }

    for mode in modes:
        if mode == "overview":
            continue
        if mode not in dispatch:
            raise ValueError(f"Unknown mode '{mode}'. Valid modes: {', '.join(ALL_MODES)}")
        results[mode] = dispatch[mode]()

    return results


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        description="Generate pixel-accurate RAZ-RE XD0011 TFT screen simulations from live C firmware source."
    )
    parser.add_argument(
        "--modes",
        nargs="+",
        default=DEFAULT_MODES + ["overview"],
        choices=ALL_MODES + ["all"],
        help="Screen modes to render (default: 6 primary modes + overview grid).",
    )
    parser.add_argument(
        "--out-dir",
        type=Path,
        default=Path("Firmware/images/sim"),
        help="Output directory for generated PNG images.",
    )
    parser.add_argument(
        "--scale",
        type=int,
        default=3,
        help="Integer pixel upscale factor (1 = native 128x160, 3 = 384x480).",
    )
    parser.add_argument(
        "--bezel",
        action="store_true",
        help="Add a subtle dark TFT bezel around individual screen PNGs.",
    )
    parser.add_argument(
        "--fw-dir",
        type=Path,
        default=None,
        help="Path to Firmware/keil-mdk directory (defaults to repo Firmware/keil-mdk).",
    )
    parser.add_argument(
        "--flash-bin",
        type=Path,
        default=None,
        help="4 MB SPI Flash binary dump for Gallery mode (auto-detects stock XD0011 dump).",
    )
    parser.add_argument(
        "--fft-range",
        type=int,
        default=4,
        choices=range(8),
        help="FFT frequency span index 0..7 (0=1kHz, 4=20kHz default, 7=200kHz).",
    )
    parser.add_argument(
        "--fft-tones",
        type=str,
        default=None,
        help="Custom FFT sine tones as 'freq_hz:amp,...' (e.g. '3200:0.75,9600:0.3').",
    )
    parser.add_argument(
        "--fft-pin",
        type=str,
        default="PA0",
        choices=sorted(FFT_PIN_MACROS.keys()),
        help="Compile-time FFT_INPUT_PIN_SELECT override (default: PA0).",
    )
    parser.add_argument(
        "--fft-pga",
        action="store_true",
        help="Compile with -DFFT_USE_PGA=1 to preview PA6-mod PGA gain header/footer.",
    )
    parser.add_argument(
        "--rebuild",
        action="store_true",
        help="Force recompilation of the native firmware shared library.",
    )
    args = parser.parse_args(argv)

    modes = list(ALL_MODES) if "all" in args.modes else list(args.modes)

    extra_cflags: List[str] = []
    if args.fft_pin != "PA0":
        extra_cflags.append(f"-DFFT_INPUT_PIN_SELECT={FFT_PIN_MACROS[args.fft_pin]}")
    if args.fft_pga:
        extra_cflags.append("-DFFT_USE_PGA=1")

    sim = RazScreenSimulator(
        fw_dir=args.fw_dir,
        flash_bin=args.flash_bin,
        extra_cflags=extra_cflags,
        force_rebuild=args.rebuild,
    )

    want_overview = "overview" in modes
    render_list = [m for m in modes if m != "overview"]
    if want_overview:
        for req in DEFAULT_MODES:
            if req not in render_list:
                render_list.append(req)

    tones = _parse_tones(args.fft_tones)
    raw_images = generate_mode_images(
        sim,
        render_list,
        fft_range=args.fft_range,
        fft_tones=tones,
        fft_pga_steps=2 if args.fft_pga else 0,
    )

    args.out_dir.mkdir(parents=True, exist_ok=True)
    for mode in modes:
        if mode == "overview":
            continue
        out_img = scale_image(raw_images[mode], max(1, args.scale), bezel=args.bezel)
        out_path = args.out_dir / f"screen_{mode}.png"
        out_img.save(out_path)
        print(f"[OK] {out_path} ({out_img.width}x{out_img.height})")

    if want_overview:
        overview_panels = [
            ("Home Screen", raw_images["home"]),
            ("Diagnostics", raw_images["dashboard"]),
            ("Oscilloscope", raw_images["scope"]),
            ("Q15 FFT Analyzer", raw_images["fft"]),
            ("TDR Reflectometer", raw_images["tdr"]),
            ("Settings Page 1", raw_images["settings"]),
            ("Settings Page 2", raw_images["settings_p2"]),
            ("Snake Game", raw_images["snake"]),
        ]
        grid_img = make_overview_grid(overview_panels, scale=max(2, args.scale - 1), cols=4)
        grid_path = args.out_dir / "screen_overview.png"
        grid_img.save(grid_path)
        print(f"[OK] {grid_path} ({grid_img.width}x{grid_img.height})")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
