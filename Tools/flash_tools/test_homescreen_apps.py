#!/usr/bin/env python3
"""
Host Verification Test Suite for Home Screen, Settings Page 2, Serial RPC
(!GPIO, !FFT, !HOME), Snake Game + Persistent Top-5 High Scores, and Button
Hold-Release Suppression.

Compiles the ACTUAL firmware C sources (`settings.c`, `snake.c`, `serial_rpc.c`,
`fft_analyzer.c`, `homescreen.c`, `button.c`) natively via `Tools/screen_sim`
and validates every feature end-to-end.

Usage:
  python3 Tools/flash_tools/test_homescreen_apps.py
"""

from __future__ import annotations

import ctypes
import math
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "Tools" / "screen_sim"))
import simulate_screens as sim_mod


class SnakeScoreEntry(ctypes.Structure):
    _layout_ = "ms"
    _pack_ = 1
    _fields_ = [
        ("score", ctypes.c_uint16),
        ("month", ctypes.c_uint8),
        ("day", ctypes.c_uint8),
        ("hour", ctypes.c_uint8),
        ("minute", ctypes.c_uint8),
    ]


class SnakeHiScoreTable(ctypes.Structure):
    _layout_ = "ms"
    _pack_ = 1
    _fields_ = [
        ("magic", ctypes.c_uint32),
        ("version", ctypes.c_uint16),
        ("reserved", ctypes.c_uint16),
        ("entries", SnakeScoreEntry * 5),
    ]


def test_settings_p2_and_sector_rmw(sim: sim_mod.RazScreenSimulator) -> None:
    lib = sim.lib
    lib.Settings_IsHomeBgEnabled.restype = ctypes.c_bool
    lib.Settings_IsPadGpioEnabled.restype = ctypes.c_bool
    lib.Settings_GetPage.restype = ctypes.c_uint8
    lib.Settings_Save.argtypes = []
    lib.Settings_WriteHiScoreBlock.argtypes = [ctypes.c_char_p, ctypes.c_uint16]
    lib.sFLASH_ReadBuffer.argtypes = [ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint16]

    # 1. Backward compatibility: legacy 16-byte SET1 with bytes 16..17 == 0xFF
    lib.sim_reset_all()
    legacy_sec = bytearray(b"\xFF" * 4096)
    struct.pack_into(
        "<IHBBBBBBBBBB",
        legacy_sec,
        0,
        0x31544553,  # "SET1"
        1,           # version
        7,           # bright 70%
        2,           # main sleep 20s
        4,           # gal sleep 30s
        10,          # ser sleep NEVER
        0,           # 1W OFF
        3,           # tv1 pwm 30%
        4,           # tv2 pwm 40%
        2,           # 1 kHz
        0,           # boot 2W OFF
        0x01,        # tv1 AUTO
    )
    # Also place a Snake SNK1 high-score block at 0x3FF800
    snk_hdr = struct.pack(
        "<IHH" + "HBBBB" * 5,
        0x314B4E53, 1, 0,
        42, 1, 1, 0, 34,
        15, 12, 31, 21, 10,
        0, 0, 0, 0, 0,
        0, 0, 0, 0, 0,
        0, 0, 0, 0, 0,
    )
    legacy_sec[0x800 : 0x800 + len(snk_hdr)] = snk_hdr
    lib.sim_flash_load(bytes(legacy_sec), len(legacy_sec), 0x3FF000)

    lib.Settings_Init()
    assert lib.Settings_IsHomeBgEnabled() is True, "0xFF byte 16 must default HOME BG to ON"
    assert lib.Settings_IsPadGpioEnabled() is False, "0xFF byte 17 must default PAD GPIO to OFF"

    # 2. Navigate Page 1 -> Page 2, toggle HOME BG=OFF and PAD GPIO=ON, SAVE&EXIT
    lib.Settings_Enter()
    assert lib.Settings_GetPage() == 0
    for _ in range(12):  # Row 12 = PAGE 2 >
        lib.Settings_NextItem()
    lib.Settings_Adjust(1)
    assert lib.Settings_GetPage() == 1
    lib.Settings_Adjust(-1)  # HOME BG -> OFF
    lib.Settings_NextItem()  # Row 1 = PAD GPIO
    lib.Settings_Adjust(1)   # PAD GPIO -> ON
    lib.Settings_NextItem()  # Row 2 = < PAGE 1
    lib.Settings_NextItem()  # Row 3 = SAVE&EXIT
    lib.Settings_Adjust(1)   # Save & Exit

    # Verify Settings_Save() preserved SNK1 block at 0x3FF800!
    read_snk = ctypes.create_string_buffer(len(snk_hdr))
    lib.sFLASH_ReadBuffer(read_snk, 0x3FF800, len(snk_hdr))
    assert read_snk.raw == snk_hdr, "Settings_Save() must preserve SNK1 block at 0x3FF800!"

    # Re-init from flash and verify persisted Page 2 values
    lib.Settings_Init()
    assert lib.Settings_IsHomeBgEnabled() is False
    assert lib.Settings_IsPadGpioEnabled() is True

    # 3. Verify Settings_WriteHiScoreBlock() preserves SET1 at 0x3FF000!
    new_snk = struct.pack(
        "<IHH" + "HBBBB" * 5,
        0x314B4E53, 1, 0,
        99, 1, 2, 14, 5,
        42, 1, 1, 0, 34,
        0, 0, 0, 0, 0,
        0, 0, 0, 0, 0,
        0, 0, 0, 0, 0,
    )
    lib.Settings_WriteHiScoreBlock(new_snk, len(new_snk))
    lib.Settings_Init()
    assert lib.Settings_IsHomeBgEnabled() is False, "HiScore write clobbered SET1!"
    assert lib.Settings_IsPadGpioEnabled() is True, "HiScore write clobbered SET1!"
    read_snk2 = ctypes.create_string_buffer(len(new_snk))
    lib.sFLASH_ReadBuffer(read_snk2, 0x3FF800, len(new_snk))
    assert read_snk2.raw == new_snk
    print("[PASS] Settings Page 2 backward-compat defaults & 0x3FF000/0x3FF800 RMW preservation")


def _send_rpc(lib, cmd: str) -> str:
    before = len(lib.sim_srpc_get_tx_log().decode("ascii", errors="replace"))
    raw = (cmd + "\n").encode("ascii")
    lib.sim_srpc_push_rx(raw, len(raw))
    lib.SerialRPC_Poll()
    after = lib.sim_srpc_get_tx_log().decode("ascii", errors="replace")
    return after[before:]


def test_serial_rpc_gpio_fft_home(sim: sim_mod.RazScreenSimulator) -> None:
    lib = sim.lib
    lib.sim_reset_all()
    erased = b"\xFF" * 4096
    lib.sim_flash_load(erased, len(erased), 0x3FF000)
    lib.Settings_Init()
    lib.SerialRPC_Init(115200)

    # 1. !GPIO must reject when PAD GPIO is OFF
    resp = _send_rpc(lib, "!GPIO")
    assert "ERR GPIO DISABLED" in resp, f"Expected ERR GPIO DISABLED, got: {resp!r}"

    # Enable PAD GPIO via Settings Page 2
    lib.Settings_Enter()
    for _ in range(12):
        lib.Settings_NextItem()
    lib.Settings_Adjust(1)   # Page 2
    lib.Settings_NextItem()  # PAD GPIO
    lib.Settings_Adjust(1)   # ON
    lib.Settings_Exit(False)

    # 2. !GPIO read / write / aliases / invalid args
    resp = _send_rpc(lib, "!GPIO READ")
    assert "OK GPIO PC14=IN:" in resp and "PC15=IN:" in resp, f"Unexpected !GPIO READ: {resp!r}"

    resp = _send_rpc(lib, "!GPIO PC14 OUT 1")
    assert "OK GPIO PC14=OUT:1" in resp, f"Unexpected OUT 1: {resp!r}"

    resp = _send_rpc(lib, "!GPIO FSLP OUT 0")
    assert "OK GPIO PC14=OUT:0" in resp, f"Unexpected FSLP alias: {resp!r}"

    resp = _send_rpc(lib, "!GPIO VPSW IN PU")
    assert "OK GPIO PC15=IN:" in resp, f"Unexpected VPSW IN PU: {resp!r}"

    resp = _send_rpc(lib, "!GPIO BADPIN OUT 1")
    assert "ERR GPIO ARGS" in resp

    # 3. !HOME switches display mode cleanly
    resp = _send_rpc(lib, "!HOME")
    assert "OK HOME" in resp, f"Unexpected !HOME response: {resp!r}"

    # 4. !FFT one-shot capture with pure 5 kHz sine on 20 kHz span (Fs = 40 kHz)
    n = np.arange(256, dtype=np.float64)
    sig = 2048.0 + 1700.0 * np.sin(2.0 * math.pi * 5000.0 * n / 40000.0)
    samples = np.clip(np.round(sig), 0, 4095).astype(np.int16)
    lib.sim_fft_set_samples(samples.ctypes.data_as(ctypes.POINTER(ctypes.c_int16)), 256)

    resp = _send_rpc(lib, "!FFT PA0 20k")
    lines = [ln.strip() for ln in resp.strip().splitlines() if ln.strip()]
    assert lines[0].startswith("OK FFT PIN=PA0 FS=40000 MAX=20000 BINS=128 P1="), f"Bad header: {lines[0]}"
    assert "P1=5000 " in lines[0] or "P1=499" in lines[0] or "P1=500" in lines[0], f"Bad P1 freq: {lines[0]}"
    bin_lines = [ln for ln in lines if ln.startswith("BIN ")]
    assert len(bin_lines) == 8, f"Expected 8 BIN lines (128/16), got {len(bin_lines)}"
    for bl in bin_lines:
        assert len(bl) + 2 < 128, f"BIN line exceeds SERIAL_TX_DMA_SIZE (128): {len(bl)}"
    assert lines[-1] == "OK FFT END", f"Missing OK FFT END, got {lines[-1]!r}"

    # Verify bin 32 (5 kHz / 156.25 Hz) is the dominant magnitude across parsed bins
    all_bins = []
    for bl in bin_lines:
        vals = [int(v) for v in bl.split(":", 1)[1].strip().split(",")]
        all_bins.extend(vals)
    assert len(all_bins) == 128
    assert int(np.argmax(all_bins[1:]) + 1) == 32, f"Expected peak bin 32, got {int(np.argmax(all_bins[1:]) + 1)}"

    # Invalid !FFT arguments
    resp_bad = _send_rpc(lib, "!FFT PA9 999k")
    assert "ERR FFT ARGS" in resp_bad
    print("[PASS] Serial RPC !GPIO, !FFT (128 bins, 5 kHz peak @ bin 32), and !HOME verified")


def test_snake_logic_and_hiscores(sim: sim_mod.RazScreenSimulator) -> None:
    lib = sim.lib
    lib.Snake_ApplyRelativeTurn.argtypes = [ctypes.c_uint8, ctypes.c_int8]
    lib.Snake_ApplyRelativeTurn.restype = ctypes.c_uint8
    lib.Snake_InsertHiScore.argtypes = [
        ctypes.POINTER(SnakeHiScoreTable),
        ctypes.c_uint16,
        ctypes.c_uint8,
        ctypes.c_uint8,
        ctypes.c_uint8,
        ctypes.c_uint8,
    ]
    lib.Snake_InsertHiScore.restype = ctypes.c_int8
    lib.Snake_FormatHiScoreRow.argtypes = [
        ctypes.c_uint8,
        ctypes.POINTER(SnakeScoreEntry),
        ctypes.c_char_p,
        ctypes.c_size_t,
    ]

    # 1. Relative turning across all 4 headings (0=UP, 1=RIGHT, 2=DOWN, 3=LEFT)
    for d in range(4):
        assert lib.Snake_ApplyRelativeTurn(d, -1) == (d + 3) % 4  # Left (CCW)
        assert lib.Snake_ApplyRelativeTurn(d, +1) == (d + 1) % 4  # Right (CW)
        assert lib.Snake_ApplyRelativeTurn(d, 0) == d

    # 2. Top-5 high-score insertion, sorting & truncation
    tbl = SnakeHiScoreTable()
    assert lib.Snake_InsertHiScore(ctypes.byref(tbl), 0, 1, 1, 0, 0) == -1
    assert lib.Snake_InsertHiScore(ctypes.byref(tbl), 12, 12, 30, 10, 5) == 0
    assert lib.Snake_InsertHiScore(ctypes.byref(tbl), 38, 1, 1, 0, 34) == 0
    assert lib.Snake_InsertHiScore(ctypes.byref(tbl), 24, 12, 31, 22, 15) == 1
    assert lib.Snake_InsertHiScore(ctypes.byref(tbl), 5, 12, 29, 8, 0) == 3
    assert lib.Snake_InsertHiScore(ctypes.byref(tbl), 19, 12, 31, 14, 2) == 2
    # 6th smaller score (4) must not displace Top 5
    assert lib.Snake_InsertHiScore(ctypes.byref(tbl), 4, 1, 1, 1, 0) == -1
    scores = [tbl.entries[i].score for i in range(5)]
    assert scores == [38, 24, 19, 12, 5], f"Unexpected sorted scores: {scores}"

    # 3. Formatted date/time rows
    buf = ctypes.create_string_buffer(32)
    lib.Snake_FormatHiScoreRow(1, ctypes.byref(tbl.entries[0]), buf, 32)
    row1 = buf.value.decode("ascii")
    assert row1 == "1.  38 01/01 00:34", f"Unexpected row1 format: {row1!r}"

    empty = SnakeScoreEntry(0, 0, 0, 0, 0)
    lib.Snake_FormatHiScoreRow(5, ctypes.byref(empty), buf, 32)
    row5 = buf.value.decode("ascii")
    assert row5 == "5. --- --/-- --:--", f"Unexpected empty row format: {row5!r}"

    # 4. 2-deep FIFO turn queue: crisp 1-cell U-turns & zigzags without 180-deg self-collision
    lib.sim_reset_all()
    lib.Snake_Enter()
    assert lib.Snake_GetDir() == 1  # Starts facing RIGHT at (6, 8)
    assert lib.Snake_GetHeadPos() == ((8 << 4) | 6)

    # Queue back-to-back Left + Left BEFORE any tick -> 1-cell U-turn (UP then LEFT)
    lib.Snake_TurnLeft()
    lib.Snake_TurnLeft()
    assert lib.Snake_GetTurnQueueLen() == 2

    # Tick 1: pops first Left -> UP, head moves (6,8) -> (6,7), 1 turn still queued
    lib.sim_advance_ticks(360)
    lib.Snake_Update()
    assert not lib.Snake_IsGameOver(), "Left+Left U-turn must not self-collide!"
    assert lib.Snake_GetDir() == 0  # UP
    assert lib.Snake_GetHeadPos() == ((7 << 4) | 6)
    assert lib.Snake_GetTurnQueueLen() == 1

    # Tick 2: pops second Left -> LEFT, head moves (6,7) -> (5,7), queue empty
    lib.sim_advance_ticks(360)
    lib.Snake_Update()
    assert not lib.Snake_IsGameOver(), "Second leg of Left+Left U-turn must not self-collide!"
    assert lib.Snake_GetDir() == 3  # LEFT
    assert lib.Snake_GetHeadPos() == ((7 << 4) | 5)
    assert lib.Snake_GetTurnQueueLen() == 0

    # Queue back-to-back Right + Right -> 1-cell U-turn (UP then RIGHT)
    lib.Snake_TurnRight()
    lib.Snake_TurnRight()
    assert lib.Snake_GetTurnQueueLen() == 2
    lib.sim_advance_ticks(360)
    lib.Snake_Update()
    assert not lib.Snake_IsGameOver() and lib.Snake_GetDir() == 0  # UP -> (5,6)
    lib.sim_advance_ticks(360)
    lib.Snake_Update()
    assert not lib.Snake_IsGameOver() and lib.Snake_GetDir() == 1  # RIGHT -> (6,6)
    assert lib.Snake_GetHeadPos() == ((6 << 4) | 6)

    # Queue Left + Right zigzag + test cap safety (3rd push overwrites oldest, len stays 2)
    lib.Snake_TurnLeft()
    lib.Snake_TurnLeft()
    lib.Snake_TurnRight()
    assert lib.Snake_GetTurnQueueLen() == 2  # Contains [Left, Right]
    lib.sim_advance_ticks(360)
    lib.Snake_Update()
    assert not lib.Snake_IsGameOver() and lib.Snake_GetDir() == 0  # UP
    lib.sim_advance_ticks(360)
    lib.Snake_Update()
    assert not lib.Snake_IsGameOver() and lib.Snake_GetDir() == 1  # RIGHT (zigzag)
    lib.Snake_Exit()

    # 5. Home Screen 1x Next wrap & 2x Prev wrap
    lib.sim_reset_all()
    lib.HomeScreen_Enter()
    assert lib.HomeScreen_GetSelected() == 0
    lib.HomeScreen_Prev()
    assert lib.HomeScreen_GetSelected() == 7, "Prev from 0 must wrap to 7 (Snake)"
    lib.HomeScreen_Next()
    assert lib.HomeScreen_GetSelected() == 0, "Next from 7 must wrap to 0 (Diagnostics)"
    lib.HomeScreen_Exit()

    print("[PASS] Snake relative turns, 2-deep FIFO U-turn/zigzag queue, Top-5 high scores & Home Next/Prev wrap")


def test_button_window_and_ignore_release() -> None:
    """Compile actual button.c natively and verify SetMultiClickWindow + IgnoreUntilRelease."""
    fw_inc = REPO_ROOT / "Firmware" / "keil-mdk" / "inc"
    fw_src = REPO_ROOT / "Firmware" / "keil-mdk" / "src"
    mock_inc = REPO_ROOT / "Tools" / "screen_sim" / "sim_c" / "mock_inc"

    harness = r"""
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "n32g031.h"
#include "n32g031_tim.h"
#include "n32g031_rcc.h"
#include "n32g031_gpio.h"
#include "n32g031_exti.h"

GPIO_Module sim_gpioa, sim_gpiob, sim_gpioc, sim_gpiof;
TIM_Module sim_tim1_regs, sim_tim3_regs, sim_tim6_regs, sim_tim8_regs;
static uint32_t g_rcc_cfg[4] = {0};
#undef RCC
#define RCC ((void *)g_rcc_cfg)
#ifndef RCC_APB1_PERIPH_TIM6
#define RCC_APB1_PERIPH_TIM6 (1UL << 4)
#endif
#ifndef TIM_INT_UPDATE
#define TIM_INT_UPDATE 0x0001U
#endif
static inline uint32_t __get_PRIMASK(void) { return 0UL; }
static inline void __set_PRIMASK(uint32_t v) { (void)v; }

uint8_t GPIO_ReadInputDataBit(GPIO_Module* g, uint16_t p) { return (g->PID & p) ? SET : RESET; }
void RCC_EnableAPB1PeriphClk(uint32_t p, FunctionalState c) { (void)p; (void)c; }
void TIM_Enable(TIM_Module* t, FunctionalState c) { (void)t; (void)c; }
void TIM_InitTimBaseStruct(TIM_TimeBaseInitType* i) { if (i) memset(i, 0, sizeof(*i)); }
void TIM_InitTimeBase(TIM_Module* t, TIM_TimeBaseInitType* i) { (void)t; (void)i; }
void TIM_ConfigInt(TIM_Module* t, uint16_t i, FunctionalState c) { (void)t; (void)i; (void)c; }
void TIM_ClrIntPendingBit(TIM_Module* t, uint16_t i) { (void)t; (void)i; }
static uint16_t g_tim6_cnt = 0U;
uint16_t TIM_GetCnt(TIM_Module* t) { (void)t; return g_tim6_cnt; }

#include "button.c"

void tb_set_pin(bool pressed) {
    if (pressed) sim_gpioa.PID &= ~GPIO_PIN_7;
    else         sim_gpioa.PID |= GPIO_PIN_7;
}
void tb_advance(uint16_t ms) { g_tim6_cnt = (uint16_t)(g_tim6_cnt + ms); }
"""
    with tempfile.TemporaryDirectory(prefix="raz_btn_test_") as td:
        c_path = Path(td) / "btn_harness.c"
        so_path = Path(td) / "libbtn.so"
        c_path.write_text(harness)
        res = subprocess.run(
            [
                "gcc", "-O2", "-shared", "-fPIC", "-std=gnu11",
                f"-I{mock_inc}", f"-I{fw_inc}", f"-I{fw_src}",
                "-Wno-unused-function",
                str(c_path), "-o", str(so_path),
            ],
            capture_output=True,
            text=True,
        )
        assert res.returncode == 0, f"button.c compile failed:\n{res.stderr}"

        bl = ctypes.CDLL(str(so_path))
        bl.tb_set_pin(False)
        bl.Button_Init()

        # 1. Button_SetMultiClickMax(2) + 180 ms window:
        #    - Single click waits 180 ms before finalizing
        #    - Second click finalizes IMMEDIATELY on release (0 ms extra wait!)
        bl.Button_SetMultiClickMax(2)
        bl.Button_SetMultiClickWindow(180)

        # Single click (press 50 ms, release, wait < 180 ms -> 0; wait >= 180 ms -> 1)
        bl.tb_set_pin(True)
        bl.Button_Update()
        bl.tb_advance(50)
        bl.Button_Update()
        bl.tb_set_pin(False)
        bl.Button_Update()
        bl.tb_advance(25)  # past 20 ms release debounce
        bl.Button_Update()
        bl.tb_advance(130)  # 155 ms < 180 ms
        bl.Button_Update()
        assert bl.Button_GetMultiClickCount() == 0, "1x click must not finalize before 180 ms window"
        bl.tb_advance(30)   # 185 ms >= 180 ms
        bl.Button_Update()
        assert bl.Button_GetMultiClickCount() == 1, "1x click must finalize once 180 ms window elapses"
        bl.Button_ClearMultiClickCount()

        # Rapid double-click (press 40 ms, 35 ms gap, press 40 ms, release):
        # must finalize IMMEDIATELY to 2 after the 20 ms release debounce with ZERO window wait!
        bl.tb_set_pin(True)
        bl.Button_Update()
        bl.tb_advance(40)
        bl.Button_Update()
        bl.tb_set_pin(False)
        bl.Button_Update()
        bl.tb_advance(35)  # Rapid 35 ms release gap before second tap!
        bl.tb_set_pin(True)
        bl.Button_Update() # Must finalize click #1 and begin click #2 cleanly
        bl.tb_advance(40)
        bl.Button_Update()
        bl.tb_set_pin(False)
        bl.Button_Update()
        bl.tb_advance(22)  # Release debounce completes -> instant max=2 finalization!
        bl.Button_Update()
        assert bl.Button_GetMultiClickCount() == 2, "2x click with max=2 must finalize immediately on release!"
        bl.Button_ClearMultiClickCount()

        # Restore default max=10: 2x click must NOT finalize immediately
        bl.Button_SetMultiClickMax(0)
        bl.Button_SetMultiClickWindow(0)
        for _ in range(2):
            bl.tb_set_pin(True)
            bl.Button_Update()
            bl.tb_advance(40)
            bl.Button_Update()
            bl.tb_set_pin(False)
            bl.Button_Update()
            bl.tb_advance(40)
            bl.Button_Update()
        assert bl.Button_GetMultiClickCount() == 0, "Default max=10 should wait for 500 ms window after 2 clicks"
        bl.tb_advance(510)
        bl.Button_Update()
        assert bl.Button_GetMultiClickCount() == 2
        bl.Button_ClearMultiClickCount()

        # 2. IgnoreUntilRelease prevents a 7 s hold release from emitting a 1x exit click!
        bl.tb_set_pin(True)
        bl.Button_Update()
        bl.tb_advance(7100)
        bl.Button_Update()
        bl.Button_IgnoreUntilRelease()
        bl.tb_set_pin(False)
        bl.Button_Update()
        bl.tb_advance(50)
        bl.Button_Update()
        bl.tb_advance(300)
        bl.Button_Update()
        assert bl.Button_GetMultiClickCount() == 0, "7s hold release must NOT emit a 1x click!"
        assert bl.Button_GetLastAction() == 0, "7s hold release must NOT emit a button action!"
    print("[PASS] Button_SetMultiClickMax(2), rapid double-click debounce & Button_IgnoreUntilRelease() verified")


def main() -> int:
    sim = sim_mod.RazScreenSimulator()
    test_settings_p2_and_sector_rmw(sim)
    test_serial_rpc_gpio_fft_home(sim)
    test_snake_logic_and_hiscores(sim)
    test_button_window_and_ignore_release()
    print("\nALL HOME SCREEN, SETTINGS PAGE 2, SERIAL RPC & SNAKE TESTS PASSED!")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
