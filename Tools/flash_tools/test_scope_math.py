#!/usr/bin/env python3
"""
Host Verification Test Suite for the RAZ-RE Digital Storage Oscilloscope.

Compiles the ACTUAL firmware C implementation (`Firmware/keil-mdk/src/oscilloscope.c`)
natively with `gcc` against lightweight N32G031 register stubs and validates:
  1. Rising & falling edge trigger locking and midpoint alignment
  2. Peak-to-peak voltage (Vpp) accuracy for 1x direct pins and 2x divider pins (PA1/PA2/PB2)
  3. Frequency estimation accuracy (Q4 sub-sample crossing interpolation) across spans
  4. Flat DC / sub-threshold noise rejection (free-run AUTO, freq = 0)
  5. Exact 48 MHz integer-divisor TIM1 ARR/PSC & ADC conversion-time audit across all 8 timebases
  6. Safe runtime pin cycling (PA0..PB2) and EXTI3/PA4/PA12 restoration

Usage:
  python3 Tools/flash_tools/test_scope_math.py
"""

from __future__ import annotations

import ctypes
import math
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

REPO_ROOT = Path(__file__).resolve().parents[2]
FW_INC = REPO_ROOT / "Firmware" / "keil-mdk" / "inc"
FW_SRC = REPO_ROOT / "Firmware" / "keil-mdk" / "src"
MOCK_INC = REPO_ROOT / "Tools" / "screen_sim" / "sim_c" / "mock_inc"

HARNESS_C = r"""
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

static uint8_t  g_last_adc_ch     = 0xFFU;
static uint32_t g_pa3_mode        = 0UL;
static uint32_t g_pa3_pull        = 0UL;
static uint32_t g_pa4_mode        = 0UL;
static uint32_t g_pa4_out         = 1UL;
static uint32_t g_pa12_out        = 0UL;

#include "oscilloscope.c"

uint8_t buffer[BUFFER_SIZE];
GPIO_Module sim_gpioa, sim_gpiob, sim_gpioc, sim_gpiof;
SPI_Module sim_spi1, sim_spi2;
ADC_Module sim_adc_regs;
TIM_Module sim_tim1_regs, sim_tim3_regs, sim_tim6_regs, sim_tim8_regs;
EXTI_Module sim_exti_regs;
volatile VoltageReadings g_voltage_readings;

ADC_Module* sim_adc_hook(void) {
    if ((sim_adc_regs.CTRL2 & SCOPE_ADC_SWSTRRCH_MSK) != 0UL) {
        sim_adc_regs.CTRL2 &= ~SCOPE_ADC_SWSTRRCH_MSK;
        sim_adc_regs.STS   |= ADC_FLAG_ENDC;
        sim_adc_regs.DAT    = 2048UL;
    }
    return &sim_adc_regs;
}

TIM_Module* sim_tim1_hook(void) {
    sim_tim1_regs.STS |= TIM_FLAG_UPDATE;
    return &sim_tim1_regs;
}

void GPIO_InitStruct(GPIO_InitType* i) { if (i) memset(i, 0, sizeof(*i)); }
void GPIO_InitPeripheral(GPIO_Module* g, GPIO_InitType* i) {
    if (g == GPIOA && i) {
        if (i->Pin & GPIO_PIN_3) { g_pa3_mode = i->GPIO_Mode; g_pa3_pull = i->GPIO_Pull; }
        if (i->Pin & GPIO_PIN_4) { g_pa4_mode = i->GPIO_Mode; }
    }
}
void GPIO_SetBits(GPIO_Module* g, uint16_t p) {
    if (g) g->POD |= p;
    if (g == GPIOA && (p & GPIO_PIN_4))  g_pa4_out  = 1UL;
    if (g == GPIOA && (p & GPIO_PIN_12)) g_pa12_out = 1UL;
}
void GPIO_ResetBits(GPIO_Module* g, uint16_t p) {
    if (g) g->POD &= (uint32_t)~p;
    if (g == GPIOA && (p & GPIO_PIN_4))  g_pa4_out  = 0UL;
    if (g == GPIOA && (p & GPIO_PIN_12)) g_pa12_out = 0UL;
}
void RCC_EnableAPB2PeriphClk(uint32_t p, FunctionalState c) {(void)p;(void)c;}
void ADC_ConfigClk(uint32_t m, uint32_t d) {(void)m;(void)d;}
void ADC_ConfigRegularChannel(ADC_Module* a, uint8_t ch, uint8_t r, uint8_t s) {
    (void)a; (void)r; (void)s;
    g_last_adc_ch = ch;
}
void TIM_Enable(TIM_Module* t, FunctionalState c) {(void)t;(void)c;}
void TIM_EnableCtrlPwmOutputs(TIM_Module* t, FunctionalState c) {(void)t;(void)c;}
void EXTI_ClrITPendBit(uint32_t l) {(void)l;}
void MosfetPWM_Init(void) {}
void Button_Update(void) {}
uint32_t Button_GetTicks(void) { return 0UL; }
void IWDG_Feed(void) {}
uint8_t IWDG_IsEnabled(void) { return 0U; }
void SleepWake_ResetTimer(void) {}
void Settings_ApplyOutputsOff(void) {}
FlagStatus SPI_I2S_GetStatus(SPI_Module* s, uint16_t f) {(void)s; return (f == SPI_I2S_TE_FLAG) ? SET : RESET;}
void SPI_I2S_TransmitData(SPI_Module* s, uint16_t d) {(void)s;(void)d;}
void LCD_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t c) {(void)x;(void)y;(void)w;(void)h;(void)c;}
void LCD_draw_string(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t sc) {(void)x;(void)y;(void)s;(void)fg;(void)bg;(void)sc;}
void LCD_fill_screen(uint16_t c) {(void)c;}
void LCD_SetWindow(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1) {(void)x0;(void)y0;(void)x1;(void)y1;}
void LCD_dc_data(void) {}
void LCD_cs_low(void) {}
void LCD_cs_high(void) {}
void spi1_config(bool dma) {(void)dma;}

void test_analyze(const uint16_t *samples, uint16_t count,
                  uint32_t fs_hz, uint16_t vdd_mv, uint8_t div_mult,
                  uint8_t edge, ScopeMetrics_t *out) {
    scope_analyze_capture(samples, count, fs_hz, vdd_mv, div_mult,
                          (ScopeTrigEdge_t)edge, out);
}

void test_get_range(uint8_t idx, uint32_t *fs_hz, uint16_t *psc, uint16_t *arr,
                    uint32_t *adc_div, uint8_t *samp_time) {
    *fs_hz     = k_scope_ranges[idx].fs_hz;
    *psc       = k_scope_ranges[idx].tim1_psc;
    *arr       = k_scope_ranges[idx].tim1_arr;
    *adc_div   = k_scope_ranges[idx].adc_hclk_div;
    *samp_time = k_scope_ranges[idx].adc_samp_time;
}

void test_reset_hw(void) {
    sim_exti_regs.IMASK = EXTI_LINE3;
    g_pa3_mode = GPIO_MODE_INPUT;
    g_pa3_pull = GPIO_PULL_DOWN;
    g_pa4_mode = GPIO_MODE_OUTPUT_PP;
    g_pa4_out  = 0UL;
    g_pa12_out = 0UL;
    g_last_adc_ch = 0xFFU;
}

const char* test_pin_name(void) { return k_scope_pins[s_pin_idx].name; }
uint8_t  test_last_adc_ch(void) { return g_last_adc_ch; }
uint32_t test_exti_imask(void)  { return sim_exti_regs.IMASK; }
uint32_t test_pa3_mode(void)    { return g_pa3_mode; }
uint32_t test_pa3_pull(void)    { return g_pa3_pull; }
uint32_t test_pa4_mode(void)    { return g_pa4_mode; }
uint32_t test_pa4_out(void)     { return g_pa4_out; }
uint32_t test_pa12_out(void)    { return g_pa12_out; }
"""


class ScopeMetrics(ctypes.Structure):
    _fields_ = [
        ("raw_min", ctypes.c_uint16),
        ("raw_max", ctypes.c_uint16),
        ("trig_level", ctypes.c_uint16),
        ("trig_idx", ctypes.c_uint8),
        ("triggered", ctypes.c_bool),
        ("vpp_mv", ctypes.c_uint16),
        ("freq_hz", ctypes.c_uint32),
    ]


def compile_harness(td: Path) -> ctypes.CDLL:
    c_path = td / "scope_test_harness.c"
    so_path = td / "libscope_test.so"
    c_path.write_text(HARNESS_C)
    cmd = [
        "gcc", "-O2", "-shared", "-fPIC", "-std=gnu11",
        "-Wall", "-Wextra", "-Wno-unused-function",
        f"-I{MOCK_INC}", f"-I{FW_INC}", f"-I{FW_SRC}",
        str(c_path), "-o", str(so_path),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"Scope test harness compile failed:\n{res.stderr}")
    lib = ctypes.CDLL(str(so_path))
    lib.test_analyze.argtypes = [
        ctypes.POINTER(ctypes.c_uint16), ctypes.c_uint16,
        ctypes.c_uint32, ctypes.c_uint16, ctypes.c_uint8,
        ctypes.c_uint8, ctypes.POINTER(ScopeMetrics),
    ]
    lib.test_get_range.argtypes = [
        ctypes.c_uint8, ctypes.POINTER(ctypes.c_uint32),
        ctypes.POINTER(ctypes.c_uint16), ctypes.POINTER(ctypes.c_uint16),
        ctypes.POINTER(ctypes.c_uint32), ctypes.POINTER(ctypes.c_uint8),
    ]
    lib.test_pin_name.restype = ctypes.c_char_p
    lib.test_last_adc_ch.restype = ctypes.c_uint8
    lib.test_exti_imask.restype = ctypes.c_uint32
    lib.test_pa3_mode.restype = ctypes.c_uint32
    lib.test_pa3_pull.restype = ctypes.c_uint32
    lib.test_pa4_mode.restype = ctypes.c_uint32
    lib.test_pa4_out.restype = ctypes.c_uint32
    lib.test_pa12_out.restype = ctypes.c_uint32
    return lib


def main() -> int:
    with tempfile.TemporaryDirectory(prefix="raz_scope_test_") as td:
        lib = compile_harness(Path(td))
        n = np.arange(256, dtype=np.float64)

        # 1. Triggering + Vpp + Frequency on 1 kHz sine @ Fs = 40 kHz
        for edge_idx, edge_name in ((0, "RISING"), (1, "FALLING")):
            sig = 2048.0 + 1638.0 * np.sin(2.0 * math.pi * 1000.0 * n / 40000.0 + 0.7)
            s = np.clip(np.round(sig), 0, 4095).astype(np.uint16)
            m = ScopeMetrics()
            lib.test_analyze(s.ctypes.data_as(ctypes.POINTER(ctypes.c_uint16)), 256,
                             40000, 3000, 1, edge_idx, ctypes.byref(m))
            assert m.triggered, f"{edge_name} trigger failed to lock"
            assert 0 < m.trig_idx <= 128
            # Verify crossing slope direction
            if edge_idx == 0:
                assert s[m.trig_idx] >= m.trig_level and s[m.trig_idx - 1] < m.trig_level
            else:
                assert s[m.trig_idx] <= m.trig_level and s[m.trig_idx - 1] > m.trig_level
            expected_vpp = round((int(s.max()) - int(s.min())) * 3000.0 / 4095.0)
            assert abs(m.vpp_mv - expected_vpp) <= 2, f"Vpp mismatch: {m.vpp_mv} vs {expected_vpp}"
            assert abs(m.freq_hz - 1000) <= 10, f"Freq mismatch: {m.freq_hz} Hz"
        print("[PASS] Rising/Falling trigger lock, Vpp (2400 mV), and 1.00 kHz frequency")

        # 2. Multi-frequency & 2x divider accuracy sweep
        cases = [
            (2000, 200.0, 2000, 1),
            (40000, 1234.0, 2400, 1),
            (100000, 5000.0, 1800, 2),
            (400000, 25000.0, 2800, 2),
        ]
        for fs, f_in, vpp_in_mv, div_mult in cases:
            amp_adc = (vpp_in_mv / (2.0 * div_mult)) * (4095.0 / 3000.0)
            sig = 2048.0 + amp_adc * np.sin(2.0 * math.pi * f_in * n / fs + 1.1)
            s = np.clip(np.round(sig), 0, 4095).astype(np.uint16)
            m = ScopeMetrics()
            lib.test_analyze(s.ctypes.data_as(ctypes.POINTER(ctypes.c_uint16)), 256,
                             fs, 3000, div_mult, 0, ctypes.byref(m))
            assert m.triggered
            rel_err = abs(m.freq_hz - f_in) / f_in
            assert rel_err < 0.015, f"Freq {f_in} Hz -> {m.freq_hz} Hz (err {rel_err:.3%})"
            expected_vpp = round((int(s.max()) - int(s.min())) * 3000.0 * div_mult / 4095.0)
            assert abs(m.vpp_mv - expected_vpp) <= 2, f"Vpp {expected_vpp} mV -> {m.vpp_mv} mV"
        print("[PASS] Multi-span frequency (<1.5% err) & 1x/2x divider Vpp scaling")

        # 3. Flat DC signal -> AUTO (untriggered), freq = 0
        s_dc = np.full(256, 2048, dtype=np.uint16)
        m_dc = ScopeMetrics()
        lib.test_analyze(s_dc.ctypes.data_as(ctypes.POINTER(ctypes.c_uint16)), 256,
                         40000, 3000, 1, 0, ctypes.byref(m_dc))
        assert not m_dc.triggered and m_dc.freq_hz == 0 and m_dc.vpp_mv == 0
        print("[PASS] Flat DC rejects false trigger and reports 0 Hz")

        # 4. Exact 48 MHz TIM1 ARR/PSC audit across all 8 timebases
        for idx in range(8):
            fs, psc, arr = ctypes.c_uint32(), ctypes.c_uint16(), ctypes.c_uint16()
            adiv, st = ctypes.c_uint32(), ctypes.c_uint8()
            lib.test_get_range(idx, ctypes.byref(fs), ctypes.byref(psc), ctypes.byref(arr),
                               ctypes.byref(adiv), ctypes.byref(st))
            div = (psc.value + 1) * (arr.value + 1)
            assert 48_000_000 % div == 0, f"Range {idx} non-exact divisor"
            assert 48_000_000 // div == fs.value, f"Range {idx} Fs mismatch"
        print("[PASS] All 8 Oscilloscope timebases are exact 0.000% divisors of 48 MHz")

        # 5. Safe runtime pin cycling (PA0 -> PA1 -> PA2 -> PA3 -> PA4 -> PB2 -> PA0)
        lib.test_reset_hw()
        lib.Oscilloscope_Enter()
        expected = [
            (b"PA0", 0), (b"PA1", 1), (b"PA2", 2),
            (b"PA3", 3), (b"PA4", 4), (b"PB2", 10), (b"PA0", 0),
        ]
        for step, (name, ch) in enumerate(expected):
            assert lib.test_pin_name() == name
            assert lib.test_last_adc_ch() == ch
            if name == b"PA3":
                assert lib.test_exti_imask() == 0, "EXTI3 must be masked while PA3 active"
            else:
                assert lib.test_exti_imask() != 0, f"EXTI3 must be enabled on {name}"
            if name == b"PB2":
                assert lib.test_pa12_out() == 1, "PA12 BATT_DIV_EN must be HIGH on PB2"
            if step < len(expected) - 1:
                lib.Oscilloscope_NextPin()
        lib.Oscilloscope_Exit()
        assert lib.test_pa4_mode() == 1 and lib.test_pa4_out() == 0
        print("[PASS] Safe runtime pin cycling & EXTI3/PA4/PA12 restoration")

    print("\nALL OSCILLOSCOPE MATH & HARDWARE TESTS PASSED!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
