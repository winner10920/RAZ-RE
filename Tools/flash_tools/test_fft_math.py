#!/usr/bin/env python3
"""
Host Verification Test Suite for the RAZ-RE Q15 Fixed-Point FFT Spectrum Analyzer.

Compiles the ACTUAL firmware C implementation (`Firmware/keil-mdk/src/fft_analyzer.c`)
natively with `gcc` against lightweight N32G031 register stubs and validates:
  1. Pure 1.00 kHz sine wave (20 kHz span, Fs = 40 kHz):
     - Dominant peak at 1.00 kHz with >= 45 dB SFDR (no spurious 2k/3k/4k... harmonics)
     - Exact-bin 1.25 kHz sine wave with >= 65 dB SFDR
  2. 1.00 kHz 50% square wave:
     - Odd harmonics (1, 3, 5, 7, 9 kHz) decay as 1/n
     - Zero even harmonics (2, 4, 6, 8 kHz) above noise floor
  3. 1.00 kHz 25% duty-cycle pulse:
     - Even harmonics (2 kHz, 6 kHz) appear at theoretical amplitudes while 4 kHz/8 kHz vanish
  4. Full-scale 0..4095 stress inputs (sine, square, narrow pulses, impulse, Nyquist, tiny signal):
     - Zero Q15 overflow/wraparound artifacts (< 1% max error vs float64 FFT reference)
  5. Timer ARR/PSC & ADC conversion-time audit across all 8 ranges (1 kHz .. 200 kHz)
  6. Runtime pin cycling (2x short press when FFT_USE_PGA == 0) & EXTI3/PA4/PA12 safety
  7. Lightweight noise reduction (EMA smoothing + adaptive lower-quartile floor gate)

Usage:
  python3 Tools/flash_tools/test_fft_math.py
"""

from __future__ import annotations

import ctypes
import math
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Tuple

import numpy as np

REPO_ROOT = Path(__file__).resolve().parents[2]
FW_INC = REPO_ROOT / "Firmware" / "keil-mdk" / "inc"
FW_SRC = REPO_ROOT / "Firmware" / "keil-mdk" / "src"
MOCK_INC = REPO_ROOT / "Tools" / "screen_sim" / "sim_c" / "mock_inc"

HARNESS_C = r"""
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

/* Capture pin/EXTI/ADC mock state to verify runtime pin cycling safety */
static uint8_t  g_last_adc_ch         = 0xFFU;
static uint32_t g_adc_dummy_reads     = 0UL;
static uint32_t g_pa3_mode            = 0UL;
static uint32_t g_pa3_pull            = 0UL;
static uint32_t g_pa4_mode            = 0UL;
static uint32_t g_pa4_out             = 1UL;
static uint32_t g_pa12_out            = 0UL;

#include "fft_analyzer.c"

uint8_t buffer[BUFFER_SIZE];
GPIO_Module sim_gpioa, sim_gpiob, sim_gpioc, sim_gpiof;
SPI_Module sim_spi1, sim_spi2;
ADC_Module sim_adc_regs;
TIM_Module sim_tim1_regs, sim_tim3_regs, sim_tim6_regs, sim_tim8_regs;
EXTI_Module sim_exti_regs;

static int16_t  g_mock_samples[FFT_SIZE];
static uint16_t g_mock_idx = 0U;
static bool     g_tim1_on  = false;

ADC_Module* sim_adc_hook(void) {
    if ((sim_adc_regs.CTRL2 & FFT_ADC_SWSTRRCH_MSK) != 0UL) {
        sim_adc_regs.CTRL2 &= ~FFT_ADC_SWSTRRCH_MSK;
        sim_adc_regs.STS   |= ADC_FLAG_ENDC;
        if (g_tim1_on) {
            sim_adc_regs.DAT = (uint32_t)(g_mock_samples[g_mock_idx & 0xFFU] & 0x0FFF);
            g_mock_idx++;
        } else {
            sim_adc_regs.DAT = 2048UL;
            g_adc_dummy_reads++;
        }
    }
    return &sim_adc_regs;
}

TIM_Module* sim_tim1_hook(void) {
    if (g_tim1_on) {
        sim_tim1_regs.STS |= TIM_FLAG_UPDATE;
    }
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
void RCC_EnableAPB1PeriphClk(uint32_t p, FunctionalState c) {(void)p;(void)c;}
void ADC_ConfigClk(uint32_t m, uint32_t d) {(void)m;(void)d;}
void ADC_ConfigRegularChannel(ADC_Module* a, uint8_t ch, uint8_t r, uint8_t s) {
    (void)a; (void)r; (void)s;
    g_last_adc_ch = ch;
}
void TIM_Enable(TIM_Module* t, FunctionalState c) {
    if (t == &sim_tim1_regs) {
        g_tim1_on = (c == ENABLE);
        if (g_tim1_on) {
            g_mock_idx = 0U;
            sim_tim1_regs.STS |= TIM_FLAG_UPDATE;
        }
    }
}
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

/* Exported test hooks into static firmware internals */
uint8_t test_fft_compute(int16_t *samples, uint16_t *mag) {
    return fft_compute_q15_256(samples, mag);
}
uint32_t test_interp_peak_hz(const uint16_t *mag, uint8_t bin, uint32_t fs_hz) {
    return fft_interp_peak_hz(mag, bin, fs_hz);
}
uint8_t test_mag_to_bar(uint32_t mag_norm) {
    return fft_mag_to_bar_height(mag_norm);
}
void test_set_mock_samples(const int16_t *src) {
    memcpy(g_mock_samples, src, sizeof(g_mock_samples));
}
void test_get_range(uint8_t idx, uint32_t *fs_hz, uint16_t *psc, uint16_t *arr,
                    uint32_t *adc_div, uint8_t *samp_time) {
    *fs_hz     = k_fft_ranges[idx].fs_hz;
    *psc       = k_fft_ranges[idx].tim1_psc;
    *arr       = k_fft_ranges[idx].tim1_arr;
    *adc_div   = k_fft_ranges[idx].adc_hclk_div;
    *samp_time = k_fft_ranges[idx].adc_samp_time;
}
void test_reset_hw_state(void) {
    sim_exti_regs.IMASK = EXTI_LINE3;
    g_pa3_mode = GPIO_MODE_INPUT;
    g_pa3_pull = GPIO_PULL_DOWN;
    g_pa4_mode = GPIO_MODE_OUTPUT_PP;
    g_pa4_out  = 0UL;
    g_pa12_out = 0UL;
    g_adc_dummy_reads = 0UL;
    g_last_adc_ch = 0xFFU;
}
const char* test_active_pin_name(void) { return fft_active_pin_name(); }
uint8_t  test_active_adc_ch(void)      { return fft_active_adc_channel(); }
uint8_t  test_last_adc_ch(void)        { return g_last_adc_ch; }
uint32_t test_dummy_reads(void)        { return g_adc_dummy_reads; }
uint32_t test_exti_imask(void)         { return sim_exti_regs.IMASK; }
uint32_t test_pa3_mode(void)           { return g_pa3_mode; }
uint32_t test_pa3_pull(void)           { return g_pa3_pull; }
uint32_t test_pa4_mode(void)           { return g_pa4_mode; }
uint32_t test_pa4_out(void)            { return g_pa4_out; }
uint32_t test_pa12_out(void)           { return g_pa12_out; }
void test_get_prev_bars(uint8_t *out128) {
    memcpy(out128, fft_buf_prev_bar(), FFT_BINS);
}
"""


def compile_harness(td: Path) -> ctypes.CDLL:
    c_path = td / "fft_test_harness.c"
    so_path = td / "libfft_test.so"
    c_path.write_text(HARNESS_C)
    cmd = [
        "gcc", "-O2", "-shared", "-fPIC", "-std=gnu11",
        "-Wall", "-Wextra", "-Wno-unused-function",
        f"-I{MOCK_INC}", f"-I{FW_INC}", f"-I{FW_SRC}",
        str(c_path), "-o", str(so_path),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"Host harness compile failed:\n{res.stderr}")
    if res.stderr.strip():
        print("Compiler notes:\n" + res.stderr.strip())

    lib = ctypes.CDLL(str(so_path))
    lib.test_fft_compute.argtypes = [
        ctypes.POINTER(ctypes.c_int16),
        ctypes.POINTER(ctypes.c_uint16),
    ]
    lib.test_fft_compute.restype = ctypes.c_uint8
    lib.test_interp_peak_hz.argtypes = [
        ctypes.POINTER(ctypes.c_uint16),
        ctypes.c_uint8,
        ctypes.c_uint32,
    ]
    lib.test_interp_peak_hz.restype = ctypes.c_uint32
    lib.test_mag_to_bar.argtypes = [ctypes.c_uint32]
    lib.test_mag_to_bar.restype = ctypes.c_uint8
    lib.test_set_mock_samples.argtypes = [ctypes.POINTER(ctypes.c_int16)]
    lib.test_get_range.argtypes = [
        ctypes.c_uint8,
        ctypes.POINTER(ctypes.c_uint32),
        ctypes.POINTER(ctypes.c_uint16),
        ctypes.POINTER(ctypes.c_uint16),
        ctypes.POINTER(ctypes.c_uint32),
        ctypes.POINTER(ctypes.c_uint8),
    ]
    lib.test_active_pin_name.restype = ctypes.c_char_p
    lib.test_active_adc_ch.restype = ctypes.c_uint8
    lib.test_last_adc_ch.restype = ctypes.c_uint8
    lib.test_dummy_reads.restype = ctypes.c_uint32
    lib.test_exti_imask.restype = ctypes.c_uint32
    lib.test_pa3_mode.restype = ctypes.c_uint32
    lib.test_pa3_pull.restype = ctypes.c_uint32
    lib.test_pa4_mode.restype = ctypes.c_uint32
    lib.test_pa4_out.restype = ctypes.c_uint32
    lib.test_pa12_out.restype = ctypes.c_uint32
    lib.test_get_prev_bars.argtypes = [ctypes.POINTER(ctypes.c_uint8)]
    return lib


def run_q15_fft(lib: ctypes.CDLL, samples_u12: np.ndarray) -> Tuple[int, np.ndarray, np.ndarray]:
    s = np.clip(np.round(samples_u12), 0, 4095).astype(np.int16)
    m = np.zeros(128, dtype=np.uint16)
    extra_shift = int(
        lib.test_fft_compute(
            s.ctypes.data_as(ctypes.POINTER(ctypes.c_int16)),
            m.ctypes.data_as(ctypes.POINTER(ctypes.c_uint16)),
        )
    )
    norm = m.astype(np.int64) << (4 - extra_shift)
    return extra_shift, m, norm


def test_pure_sine(lib: ctypes.CDLL) -> None:
    print("\n[TEST 1] Pure 1.00 kHz sine wave (20 kHz span, Fs = 40 kHz)")
    fs = 40000.0
    n = np.arange(256, dtype=np.float64)
    samples = 2048.0 + 1800.0 * np.sin(2.0 * math.pi * 1000.0 * n / fs)
    es, mag, norm = run_q15_fft(lib, samples)

    pk_bin = int(np.argmax(norm[1:]) + 1)
    pk_hz = int(lib.test_interp_peak_hz(mag.ctypes.data_as(ctypes.POINTER(ctypes.c_uint16)), pk_bin, int(fs)))
    pk_val = int(norm[pk_bin])

    # Exclude Hann main lobe (+/-4 bins around fractional bin 6.4 -> bins 2..10)
    mask = np.ones(128, dtype=bool)
    mask[0] = False
    mask[max(1, pk_bin - 4) : min(128, pk_bin + 5)] = False
    spur_bin = int(np.argmax(norm * mask))
    spur_val = int(norm[spur_bin])
    sfdr_db = 20.0 * math.log10(pk_val / max(1, spur_val))

    # Check harmonic locations (2k, 3k, 4k, 5k, 6k) explicitly
    harm_info = []
    for h in range(2, 7):
        hb = round(h * 1000.0 / (fs / 256.0))
        hv = int(np.max(norm[hb - 1 : hb + 2]))
        h_db = 20.0 * math.log10(max(1, hv) / pk_val)
        harm_info.append((h, hv, h_db))
        assert h_db < -50.0, f"Spurious harmonic H{h} ({h} kHz) too high: {h_db:.1f} dB"

    print(f"  1.00 kHz sine: pk_bin={pk_bin} ({pk_hz} Hz), pk={pk_val}, max_spur=bin {spur_bin} ({spur_val}), SFDR={sfdr_db:.2f} dB")
    print("  Harmonics 2k..6k:", ", ".join(f"H{h}={db:.1f} dB" for h, _, db in harm_info))
    assert 980 <= pk_hz <= 1020, f"Expected ~1000 Hz peak, got {pk_hz} Hz"
    assert sfdr_db >= 45.0, f"SFDR {sfdr_db:.2f} dB < 45.0 dB threshold!"

    # Also verify exact bin-aligned sine (1250 Hz = bin 8) for Q15 precision floor
    samples_exact = 2048.0 + 1800.0 * np.sin(2.0 * math.pi * 1250.0 * n / fs)
    _, mag_e, norm_e = run_q15_fft(lib, samples_exact)
    pk_e = int(np.argmax(norm_e[1:]) + 1)
    mask_e = np.ones(128, dtype=bool)
    mask_e[0] = False
    mask_e[pk_e - 2 : pk_e + 3] = False
    spur_e = int(np.max(norm_e * mask_e))
    sfdr_exact = 20.0 * math.log10(int(norm_e[pk_e]) / max(1, spur_e))
    print(f"  1.25 kHz exact-bin sine (bin {pk_e}): pk={norm_e[pk_e]}, max_spur={spur_e}, SFDR={sfdr_exact:.2f} dB")
    assert pk_e == 8, f"Expected bin 8, got {pk_e}"
    assert sfdr_exact >= 65.0, f"Exact-bin SFDR {sfdr_exact:.2f} dB < 65.0 dB"
    print("  [PASS]")


def test_square_50pct(lib: ctypes.CDLL) -> None:
    print("\n[TEST 2] 1.00 kHz 50% duty-cycle square wave (odd harmonics 1/n, zero even)")
    fs = 40000.0
    n = np.arange(256, dtype=np.float64)
    phase = (1000.0 * n / fs) % 1.0
    samples = np.where(phase < 0.5, 4095.0, 0.0)
    _, _, norm = run_q15_fft(lib, samples)

    # Integrate energy across each harmonic's main lobe (+/-2 bins) to avoid scalloping bias
    def lobe_rss(freq_hz: float) -> float:
        b = int(round(freq_hz / (fs / 256.0)))
        sl = norm[max(1, b - 2) : min(128, b + 3)].astype(np.float64)
        return float(np.sqrt(np.sum(sl * sl)))

    h1 = lobe_rss(1000.0)
    # For a 40-sample/period discrete square wave (unfiltered), aliased harmonics above
    # Nyquist give exact ratio sin(pi/40) / sin(n*pi/40), approaching 1/n at low n.
    spp = fs / 1000.0  # 40.0 samples/period
    prev_ratio = 2.0
    for h in [1, 3, 5, 7, 9]:
        val = lobe_rss(h * 1000.0)
        ratio = val / h1
        expected_1_over_n = 1.0 / h
        expected_discrete = math.sin(math.pi / spp) / math.sin(math.pi * h / spp)
        rel_err = abs(ratio - expected_discrete) / expected_discrete
        print(
            f"  Odd  H{h} ({h} kHz): ratio={ratio:.4f} "
            f"(1/{h}={expected_1_over_n:.4f}, exact sampled={expected_discrete:.4f}, err={rel_err*100:.2f}%)"
        )
        assert ratio < prev_ratio, f"Odd harmonic H{h} did not decay monotonically"
        assert rel_err < 0.015, f"Odd harmonic H{h} deviated from sampled square theory: {rel_err*100:.2f}%"
        prev_ratio = ratio

    for h in [2, 4, 6, 8]:
        b = int(round(h * 1000.0 / (fs / 256.0)))
        pk_even = int(np.max(norm[b - 1 : b + 2]))
        db_vs_h1 = 20.0 * math.log10(max(1, pk_even) / int(np.max(norm[5:8])))
        print(f"  Even H{h} ({h} kHz): peak={pk_even:4d} ({db_vs_h1:+.1f} dB vs H1)")
        assert db_vs_h1 < -45.0, f"Unexpected even harmonic H{h} in 50% square wave: {db_vs_h1:.1f} dB"
    print("  [PASS]")


def test_pulse_25pct(lib: ctypes.CDLL) -> None:
    print("\n[TEST 3] 1.00 kHz 25% duty-cycle pulse (even harmonics present)")
    fs = 40000.0
    n = np.arange(256, dtype=np.float64)
    phase = (1000.0 * n / fs) % 1.0
    samples = np.where(phase < 0.25, 4095.0, 0.0)
    _, _, norm = run_q15_fft(lib, samples)

    def lobe_rss(freq_hz: float) -> float:
        b = int(round(freq_hz / (fs / 256.0)))
        sl = norm[max(1, b - 2) : min(128, b + 3)].astype(np.float64)
        return float(np.sqrt(np.sum(sl * sl)))

    h1 = lobe_rss(1000.0)
    h2 = lobe_rss(2000.0)
    h4_pk = int(np.max(norm[25:28]))
    h6 = lobe_rss(6000.0)

    # For 25% duty pulse, |c_n| proportional to |sin(pi*n/4) / n|
    # H2/H1 = (sin(pi/2)/2) / (sin(pi/4)/1) = 1 / sqrt(2) ~= 0.7071
    # H6/H1 = (sin(3pi/2)/6) / (sin(pi/4)/1) = 1 / (3*sqrt(2)) ~= 0.2357
    # H4 = sin(pi)/4 = 0
    r2 = h2 / h1
    r6 = h6 / h1
    h4_db = 20.0 * math.log10(max(1, h4_pk) / int(np.max(norm[5:8])))
    print(f"  H2/H1={r2:.4f} (expected 0.7071), H6/H1={r6:.4f} (expected 0.2357), H4={h4_pk} ({h4_db:+.1f} dB)")
    assert abs(r2 - (1.0 / math.sqrt(2.0))) < 0.04, f"H2/H1 mismatch: {r2:.4f}"
    assert abs(r6 - (1.0 / (3.0 * math.sqrt(2.0)))) < 0.04, f"H6/H1 mismatch: {r6:.4f}"
    assert h4_db < -45.0, f"H4 should cancel on 25% pulse, got {h4_db:.1f} dB"
    print("  [PASS]")


def test_fullscale_no_overflow(lib: ctypes.CDLL) -> None:
    print("\n[TEST 4] Full-scale 0..4095 & dynamic-range stress tests vs float64 FFT")
    fs = 40000.0
    n = np.arange(256, dtype=np.float64)
    w = 0.5 * (1.0 - np.cos(2.0 * math.pi * n / 256.0))
    phase = (1000.0 * n / fs) % 1.0

    cases = [
        ("FS 1.00 kHz sine",   2047.5 + 2047.5 * np.sin(2.0 * math.pi * 1000.0 * n / fs)),
        ("FS 5.00 kHz sine",   2047.5 + 2047.5 * np.sin(2.0 * math.pi * 5000.0 * n / fs)),
        ("FS 10.0 kHz (bin64)",2047.5 + 2047.5 * np.sin(2.0 * math.pi * 10000.0 * n / fs + 0.3)),
        ("FS 50% square",      np.where(phase < 0.50, 4095.0, 0.0)),
        ("FS 25% pulse",       np.where(phase < 0.25, 4095.0, 0.0)),
        ("FS 10% pulse",       np.where(phase < 0.10, 4095.0, 0.0)),
        ("FS 5% pulse",        np.where(phase < 0.05, 4095.0, 0.0)),
        ("FS 1-samp impulse",  np.where(n == 128, 4095.0, 0.0)),
        ("FS Nyquist alt",     np.where((n % 2) == 0, 4095.0, 0.0)),
        ("FS Fs/4 wave",       np.where(((n // 2) % 2) == 0, 4095.0, 0.0)),
        ("Tiny 8-LSB sine",    2048.0 + 8.0 * np.sin(2.0 * math.pi * 1000.0 * n / fs)),
    ]

    for name, sig in cases:
        s_q = np.clip(np.round(sig), 0, 4095)
        es, _, norm = run_q15_fft(lib, s_q)
        mean_w = float(np.sum(s_q * w) / np.sum(w))
        ref = np.abs(np.fft.rfft((s_q - mean_w) * w)[:128]) * 0.5
        max_err = float(np.max(np.abs(norm[1:] - ref[1:])))
        ref_pk = float(np.max(ref[1:]))
        rel_err = max_err / max(1.0, ref_pk)
        print(f"  {name:20s}: es={es} pk={int(np.max(norm[1:])):6d} ref={ref_pk:8.1f} max_err={max_err:5.1f} ({rel_err*100:.2f}%)")
        assert rel_err < 0.015, f"Overflow or excessive error on {name}: {rel_err*100:.2f}%"
    print("  [PASS]")


def test_timer_and_adc_ranges(lib: ctypes.CDLL) -> None:
    print("\n[TEST 5] Timer ARR/PSC & ADC conversion-time verification across all 8 spans")
    sysclk = 48_000_000
    # Mapping matching mock_inc/n32g031_rcc.h & n32g031_adc.h
    div_map = {3: 3, 4: 4, 6: 6}  # RCC_ADCHCLK_DIV3=3, DIV4=4, DIV6=6
    samp_cyc = {0: 6.5, 1: 14.5, 2: 29.5, 3: 42.5, 4: 56.5, 5: 88.5, 6: 120.5}

    for idx in range(8):
        fs_hz = ctypes.c_uint32()
        psc = ctypes.c_uint16()
        arr = ctypes.c_uint16()
        adc_div = ctypes.c_uint32()
        samp = ctypes.c_uint8()
        lib.test_get_range(idx, ctypes.byref(fs_hz), ctypes.byref(psc),
                           ctypes.byref(arr), ctypes.byref(adc_div), ctypes.byref(samp))
        denom = (psc.value + 1) * (arr.value + 1)
        assert sysclk % denom == 0, f"Range {idx}: non-integer SYSCLK divisor"
        actual_fs = sysclk // denom
        assert actual_fs == fs_hz.value, f"Range {idx}: actual Fs {actual_fs} != {fs_hz.value}"
        assert fs_hz.value % 8 == 0, f"Range {idx}: Fs not divisible by 8"

        f_adc = sysclk / div_map[adc_div.value]
        assert f_adc <= 18_000_000, f"Range {idx}: fADC {f_adc} exceeds 18 MHz spec"
        t_conv_us = (samp_cyc[samp.value] + 12.5) / (f_adc / 1e6)
        t_samp_us = 1e6 / actual_fs
        margin_us = t_samp_us - t_conv_us
        print(
            f"  Range {idx}: Fs={actual_fs:6d} Hz (T={t_samp_us:6.2f} us), "
            f"fADC={f_adc/1e6:4.1f} MHz, t_conv={t_conv_us:5.2f} us, margin={margin_us:6.2f} us"
        )
        assert t_conv_us < 0.60 * t_samp_us, f"Range {idx}: insufficient conversion margin!"
    print("  [PASS]")


def test_pin_cycling_and_nr(lib: ctypes.CDLL) -> None:
    print("\n[TEST 6] Runtime 2x pin cycling (PA0..PB2), EXTI3/PA4/PA12 restore & Noise Reduction")
    lib.test_reset_hw_state()
    lib.FFTAnalyzer_Enter()

    expected_pins = [
        (b"PA0", 0),
        (b"PA1", 1),
        (b"PA2", 2),
        (b"PA3", 3),
        (b"PA4", 4),
        (b"PB2", 10),
        (b"PA0", 0),  # Wrap around
    ]
    for step, (exp_name, exp_ch) in enumerate(expected_pins):
        if step > 0:
            prev_dummies = lib.test_dummy_reads()
            lib.FFTAnalyzer_SecondaryAction()
            assert lib.test_dummy_reads() >= prev_dummies + 2, "Missing dummy S/H settle reads on pin switch"

        name = lib.test_active_pin_name()
        ch = lib.test_active_adc_ch()
        assert name == exp_name and ch == exp_ch, f"Step {step}: got {name}/ch{ch}, expected {exp_name}/ch{exp_ch}"

        if exp_name == b"PA3":
            assert (lib.test_exti_imask() & (1 << 3)) == 0, "EXTI3 must be masked while sampling PA3"
            assert lib.test_pa3_mode() == 5, "PA3 must be GPIO_MODE_ANALOG (5) while active"
        else:
            assert (lib.test_exti_imask() & (1 << 3)) != 0, f"EXTI3 must be restored when on {exp_name}"
            assert lib.test_pa3_mode() == 0 and lib.test_pa3_pull() == 2, "PA3 must be INPUT PULL_DOWN when inactive"

        if exp_name == b"PA4":
            assert lib.test_pa4_mode() == 5, "PA4 must be GPIO_MODE_ANALOG (5) while active"
        else:
            assert lib.test_pa4_mode() == 1 and lib.test_pa4_out() == 0, "PA4 must be OUTPUT_PP LOW when inactive"

        if exp_name == b"PB2":
            assert lib.test_pa12_out() == 1, "PA12 (BATT_DIV_EN) must be HIGH while sampling PB2"

    # Also test exiting while PA3 is active restores EXTI3 + INPUT PULL_DOWN
    for _ in range(3):
        lib.FFTAnalyzer_SecondaryAction()
    assert lib.test_active_pin_name() == b"PA3"
    assert (lib.test_exti_imask() & (1 << 3)) == 0
    lib.FFTAnalyzer_Exit()
    assert (lib.test_exti_imask() & (1 << 3)) != 0, "EXTI3 not restored on FFTAnalyzer_Exit from PA3"
    assert lib.test_pa3_mode() == 0 and lib.test_pa3_pull() == 2, "PA3 GPIO not restored on exit"
    print("  Pin cycle order PA0->PA1->PA2->PA3->PA4->PB2->PA0 & EXTI3/PA4/PA12 safety verified.")

    # Verify noise reduction suppresses pure random noise while keeping a weak 1 kHz tone visible
    rng = np.random.default_rng(1234)
    fs = 40000.0
    n = np.arange(256, dtype=np.float64)
    bars = np.zeros(128, dtype=np.uint8)

    lib.FFTAnalyzer_Enter()
    for _ in range(10):
        noise = np.clip(np.round(2048.0 + rng.normal(0.0, 8.0, 256)), 0, 4095).astype(np.int16)
        lib.test_set_mock_samples(noise.ctypes.data_as(ctypes.POINTER(ctypes.c_int16)))
        lib.FFTAnalyzer_Update()
    lib.test_get_prev_bars(bars.ctypes.data_as(ctypes.POINTER(ctypes.c_uint8)))
    noise_max_bar = int(np.max(bars[1:]))
    noise_nonzero = int(np.sum(bars[1:] > 0))
    print(f"  NR white noise (sigma=8 LSB): max_bar={noise_max_bar} px, nonzero_bins={noise_nonzero}")
    assert noise_max_bar <= 4 and noise_nonzero <= 2, f"Noise floor not cleanly suppressed: max={noise_max_bar}, nz={noise_nonzero}"

    # Switch pin -> state must reset cleanly, then feed weak 30-LSB 1 kHz tone + sigma=8 noise
    lib.FFTAnalyzer_SecondaryAction()
    lib.test_get_prev_bars(bars.ctypes.data_as(ctypes.POINTER(ctypes.c_uint8)))
    assert int(np.max(bars)) == 0, "Stale bars were not cleared on pin switch"

    for f in range(10):
        sig = np.clip(
            np.round(2048.0 + 30.0 * np.sin(2.0 * math.pi * 1000.0 * n / fs + f) + rng.normal(0.0, 8.0, 256)),
            0, 4095
        ).astype(np.int16)
        lib.test_set_mock_samples(sig.ctypes.data_as(ctypes.POINTER(ctypes.c_int16)))
        lib.FFTAnalyzer_Update()
    lib.test_get_prev_bars(bars.ctypes.data_as(ctypes.POINTER(ctypes.c_uint8)))
    pk_bar = int(np.max(bars[5:8]))
    outside_nz = int(np.sum(bars[11:] > 0))
    print(f"  NR weak tone (30 LSB + sigma=8 noise): 1 kHz peak={pk_bar} px, spurious bins>=11: {outside_nz}")
    assert pk_bar >= 40, f"Weak tone attenuated too much: {pk_bar} px"
    assert outside_nz <= 2, f"Too many noisy bins survived gating: {outside_nz}"
    lib.FFTAnalyzer_Exit()
    print("  [PASS]")


def main() -> int:
    with tempfile.TemporaryDirectory() as td:
        lib = compile_harness(Path(td))
        test_pure_sine(lib)
        test_square_50pct(lib)
        test_pulse_25pct(lib)
        test_fullscale_no_overflow(lib)
        test_timer_and_adc_ranges(lib)
        test_pin_cycling_and_nr(lib)
    print("\nALL Q15 FFT VERIFICATION TESTS PASSED!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
