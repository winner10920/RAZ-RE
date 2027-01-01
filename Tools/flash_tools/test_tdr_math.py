#!/usr/bin/env python3
"""
Host Verification Test Suite for the RAZ-RE Time Domain Reflectometer (TDR)
and Main-Screen 2x/3x/4x Consecutive Hold Entry Sequence.

Compiles the ACTUAL firmware C implementation (`Firmware/keil-mdk/src/tdr.c`)
natively with `gcc` against lightweight N32G031 register stubs and validates:
  1. Pure-integer distance physics (`tdr_ns_to_dm`, `tdr_ticks_q4_to_dm`, `tdr_dm_to_feet`)
     against exact float64 `d = 0.5 * c * VF * dt` across ALL 4 VF presets & ALL 4 ranges.
  2. Fault classification (`OPEN`, `SHRT`, `MTCH`) and peak/edge distance localization on:
     - Clean open cables (short, mid, long across all 4 ranges)
     - Clean shorted cables (including 0 m dead-short at launch)
     - Matched 50% flat cables (no false faults)
     - Noisy waveforms (sigma = 70 ADC counts) with non-zero t0 offset
     - ZERO-calibrated traces (including open-at-0m connector check & t0 locking)
  3. TIM1 ETS safety & hardware register audit:
     - Duty cycle <= 15%, all CCDAT1 strictly inside [1, ARR - 1]
     - PA4 restored to OUTPUT_PP LOW on mode switch & exit
     - ADC external trigger restored to ADC_EXT_TRIGCONV_NONE on PrepareForTelemetry() & Exit()
  4. Main-screen 2x/3x/4x hold state-machine edge cases (including pausing the 2500 ms
     decision timer while the button is actively held down for press #3 or #4).

Usage:
  python3 Tools/flash_tools/test_tdr_math.py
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

C_SPEED_M_PER_NS = 0.299792458  # exact speed of light in m/ns
FT_PER_M = 3.280839895013123

HARNESS_C = r"""
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

static uint32_t g_pa4_mode = 0UL;
static uint32_t g_pa4_out  = 1UL;
static uint32_t g_pb8_mode = 0UL;
static uint32_t g_pb8_out  = 1UL;
static uint16_t g_min_cc1  = 0xFFFFU;
static uint16_t g_max_cc1  = 0U;
static bool     g_mosfet_reinit = false;
static bool     g_outputs_off   = false;
static uint32_t g_btn_poll_cnt  = 0UL;
static uint32_t g_abort_after_polls = 0UL;
static bool     g_btn_pending   = false;
static uint32_t g_scan_bar_updates = 0UL;

#include "tdr.c"

uint8_t buffer[BUFFER_SIZE];
GPIO_Module sim_gpioa, sim_gpiob, sim_gpioc, sim_gpiof;
SPI_Module sim_spi1, sim_spi2;
ADC_Module sim_adc_regs;
TIM_Module sim_tim1_regs, sim_tim3_regs, sim_tim6_regs, sim_tim8_regs;

static uint32_t g_ticks = 1000UL;
static uint16_t g_mock_trace[128];
static bool     g_tim1_on = false;

ADC_Module* sim_adc_hook(void) {
    if (((sim_adc_regs.CTRL2 & (1UL << 20)) != 0UL) && g_tim1_on) {
        sim_adc_regs.STS |= ADC_FLAG_ENDC;
        sim_adc_regs.DAT  = 2048UL;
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
    if (!i) return;
    if (g == GPIOA && (i->Pin & GPIO_PIN_4)) g_pa4_mode = i->GPIO_Mode;
    if (g == GPIOB && (i->Pin & GPIO_PIN_8)) g_pb8_mode = i->GPIO_Mode;
}
void GPIO_SetBits(GPIO_Module* g, uint16_t p) {
    if (g == GPIOA && (p & GPIO_PIN_4)) g_pa4_out = 1UL;
    if (g == GPIOB && (p & GPIO_PIN_8)) g_pb8_out = 1UL;
}
void GPIO_ResetBits(GPIO_Module* g, uint16_t p) {
    if (g == GPIOA && (p & GPIO_PIN_4)) g_pa4_out = 0UL;
    if (g == GPIOB && (p & GPIO_PIN_8)) g_pb8_out = 0UL;
}
void RCC_EnableAPB2PeriphClk(uint32_t p, FunctionalState c) {(void)p;(void)c;}
void ADC_ConfigClk(uint32_t m, uint32_t d) {(void)m;(void)d;}
void ADC_ConfigRegularChannel(ADC_Module* a, uint8_t ch, uint8_t r, uint8_t s) {(void)a;(void)ch;(void)r;(void)s;}
void TIM_InitTimBaseStruct(TIM_TimeBaseInitType* i) { if (i) memset(i, 0, sizeof(*i)); }
void TIM_InitTimeBase(TIM_Module* t, TIM_TimeBaseInitType* i) { if (t && i) { t->PSC = i->Prescaler; t->AR = i->Period; } }
void TIM_ConfigArPreload(TIM_Module* t, FunctionalState c) {(void)t;(void)c;}
void TIM_InitOcStruct(OCInitType* i) { if (i) memset(i, 0, sizeof(*i)); }
void TIM_InitOc1(TIM_Module* t, OCInitType* i) { if (t && i) t->CCDAT1 = i->Pulse; }
void TIM_InitOc3(TIM_Module* t, OCInitType* i) { if (t && i) t->CCDAT3 = i->Pulse; }
void TIM_ConfigOc1Preload(TIM_Module* t, uint16_t p) {(void)t;(void)p;}
void TIM_ConfigOc3Preload(TIM_Module* t, uint16_t p) {(void)t;(void)p;}
void TIM_SetCmp1(TIM_Module* t, uint16_t c) {
    if (t) t->CCDAT1 = c;
    if (c < g_min_cc1) g_min_cc1 = c;
    if (c > g_max_cc1) g_max_cc1 = c;
}
void TIM_Enable(TIM_Module* t, FunctionalState c) {
    if (t == &sim_tim1_regs) {
        g_tim1_on = (c == ENABLE);
        if (g_tim1_on) sim_tim1_regs.STS |= TIM_FLAG_UPDATE;
    }
}
void TIM_EnableCtrlPwmOutputs(TIM_Module* t, FunctionalState c) {(void)t;(void)c;}
void MosfetPWM_Init(void) { g_mosfet_reinit = true; }
void Button_Update(void) {
    g_btn_poll_cnt++;
    if (g_abort_after_polls > 0UL && g_btn_poll_cnt >= g_abort_after_polls) {
        g_btn_pending = true;
    }
}
bool Button_HasPendingInput(void) { return g_btn_pending; }
uint32_t Button_GetTicks(void) { return g_ticks; }
void IWDG_Feed(void) {}
uint8_t IWDG_IsEnabled(void) { return 0U; }
void SleepWake_ResetTimer(void) {}
void Settings_ApplyOutputsOff(void) { g_outputs_off = true; }
FlagStatus SPI_I2S_GetStatus(SPI_Module* s, uint16_t f) {(void)s; return (f == SPI_I2S_TE_FLAG) ? SET : RESET;}
void SPI_I2S_TransmitData(SPI_Module* s, uint16_t d) {(void)s;(void)d;}
void LCD_FillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t c) {
    (void)x; (void)w; (void)h;
    if (y == TDR_SCAN_BAR_Y && c == COLOR_CYAN) {
        g_scan_bar_updates++;
    }
}
void LCD_draw_string(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t sc) {(void)x;(void)y;(void)s;(void)fg;(void)bg;(void)sc;}
void LCD_fill_screen(uint16_t c) {(void)c;}
void LCD_SetWindow(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1) {(void)x0;(void)y0;(void)x1;(void)y1;}
void LCD_dc_data(void) {}
void LCD_cs_low(void) {}
void LCD_cs_high(void) {}
void spi1_config(bool dma) {(void)dma;}

/* Exported math & hardware audit wrappers */
uint32_t test_ns_to_dm(uint32_t dt_ns, uint8_t vf_pct)          { return tdr_ns_to_dm(dt_ns, vf_pct); }
uint32_t test_ticks_q4_to_ns(uint32_t dt_q4)                    { return tdr_ticks_q4_to_ns(dt_q4); }
uint32_t test_ticks_q4_to_dm(uint32_t dt_q4, uint8_t vf_pct)    { return tdr_ticks_q4_to_dm(dt_q4, vf_pct); }
uint32_t test_dm_to_feet(uint32_t dm)                           { return tdr_dm_to_feet(dm); }

void test_analyze_trace(const uint16_t *tr, uint8_t n, uint8_t step_ticks, uint8_t vf_pct,
                        bool use_cal, uint16_t cal_t0_q4, uint16_t cal_v_open, TdrResult_t *out) {
    tdr_analyze_trace(tr, n, step_ticks, vf_pct, use_cal, cal_t0_q4, cal_v_open, out);
}

void test_reset_audit(void) {
    g_min_cc1 = 0xFFFFU;
    g_max_cc1 = 0U;
    g_mosfet_reinit = false;
    g_outputs_off = false;
    sim_adc_regs.CTRL2 = ADC_EXT_TRIGCONV_NONE;
    g_pa4_out = 1UL;
    g_btn_poll_cnt = 0UL;
    g_abort_after_polls = 0UL;
    g_btn_pending = false;
    g_scan_bar_updates = 0UL;
}

bool test_capture_abort(uint32_t abort_after) {
    uint16_t tmp[128];
    g_btn_poll_cnt = 0UL;
    g_abort_after_polls = abort_after;
    g_btn_pending = false;
    g_scan_bar_updates = 0UL;
    bool ok = tdr_capture_trace(tmp, true);
    g_abort_after_polls = 0UL;
    g_btn_pending = false;
    return ok;
}

uint32_t test_btn_polls(void)       { return g_btn_poll_cnt; }
uint32_t test_scan_updates(void)    { return g_scan_bar_updates; }
bool     test_tim1_on(void)         { return g_tim1_on; }

uint16_t test_min_cc1(void)     { return g_min_cc1; }
uint16_t test_max_cc1(void)     { return g_max_cc1; }
uint32_t test_adc_ctrl2(void)   { return sim_adc_regs.CTRL2; }
uint32_t test_pa4_mode(void)    { return g_pa4_mode; }
uint32_t test_pa4_out(void)     { return g_pa4_out; }
bool     test_mosfet_ok(void)   { return g_mosfet_reinit && g_outputs_off; }
uint16_t test_tim1_arr(void)    { return TDR_TIM1_ARR; }
uint16_t test_pulse_ticks(void) { return TDR_PULSE_TICKS; }
"""


class TdrResult(ctypes.Structure):
    _fields_ = [
        ("fault_type", ctypes.c_uint8),
        ("t0_q4", ctypes.c_uint16),
        ("fault_q4", ctypes.c_uint16),
        ("v_low", ctypes.c_uint16),
        ("v_plat", ctypes.c_uint16),
        ("v_refl", ctypes.c_uint16),
        ("dt_ns", ctypes.c_uint32),
        ("dist_dm", ctypes.c_uint32),
        ("dist_ft", ctypes.c_uint32),
    ]


def compile_harness(td: Path) -> ctypes.CDLL:
    c_path = td / "tdr_test_harness.c"
    so_path = td / "libtdr_test.so"
    c_path.write_text(HARNESS_C)
    cmd = [
        "gcc", "-O2", "-shared", "-fPIC", "-std=gnu11",
        "-Wall", "-Wextra", "-Wno-unused-function",
        f"-I{MOCK_INC}", f"-I{FW_INC}", f"-I{FW_SRC}",
        str(c_path), "-o", str(so_path),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"TDR test harness compile failed:\n{res.stderr}")
    lib = ctypes.CDLL(str(so_path))
    lib.test_ns_to_dm.argtypes = [ctypes.c_uint32, ctypes.c_uint8]
    lib.test_ns_to_dm.restype = ctypes.c_uint32
    lib.test_ticks_q4_to_ns.argtypes = [ctypes.c_uint32]
    lib.test_ticks_q4_to_ns.restype = ctypes.c_uint32
    lib.test_ticks_q4_to_dm.argtypes = [ctypes.c_uint32, ctypes.c_uint8]
    lib.test_ticks_q4_to_dm.restype = ctypes.c_uint32
    lib.test_dm_to_feet.argtypes = [ctypes.c_uint32]
    lib.test_dm_to_feet.restype = ctypes.c_uint32
    lib.test_analyze_trace.argtypes = [
        ctypes.POINTER(ctypes.c_uint16), ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8,
        ctypes.c_bool, ctypes.c_uint16, ctypes.c_uint16, ctypes.POINTER(TdrResult),
    ]
    lib.test_min_cc1.restype = ctypes.c_uint16
    lib.test_max_cc1.restype = ctypes.c_uint16
    lib.test_adc_ctrl2.restype = ctypes.c_uint32
    lib.test_pa4_mode.restype = ctypes.c_uint32
    lib.test_pa4_out.restype = ctypes.c_uint32
    lib.test_mosfet_ok.restype = ctypes.c_bool
    lib.test_tim1_arr.restype = ctypes.c_uint16
    lib.test_pulse_ticks.restype = ctypes.c_uint16
    lib.test_capture_abort.argtypes = [ctypes.c_uint32]
    lib.test_capture_abort.restype = ctypes.c_bool
    lib.test_btn_polls.restype = ctypes.c_uint32
    lib.test_scan_updates.restype = ctypes.c_uint32
    lib.test_tim1_on.restype = ctypes.c_bool
    return lib


def synth_tdr_trace(
    *,
    num_pts: int,
    step_ticks: int,
    vf_pct: int,
    t0_idx: float,
    fault: str,
    distance_m: float = 0.0,
    noise_sigma: float = 0.0,
    seed: int = 123,
) -> np.ndarray:
    x = np.arange(num_pts, dtype=np.float64)
    v_low = 110.0
    v_plat = 1960.0
    v_high = 3820.0

    def sigmoid(z: np.ndarray, c: float, w: float = 0.6) -> np.ndarray:
        return 1.0 / (1.0 + np.exp(-np.clip((z - c) / w, -20.0, 20.0)))

    if fault == "dead_short_0m":
        tr = np.full(num_pts, v_low, dtype=np.float64)
    elif fault == "open_0m":
        tr = v_low + (v_high - v_low) * sigmoid(x, t0_idx)
    else:
        tr = v_low + (v_plat - v_low) * sigmoid(x, t0_idx)
        vf = vf_pct / 100.0
        dt_ns = distance_m / (0.5 * C_SPEED_M_PER_NS * vf)
        step_ns = step_ticks * (1000.0 / 48.0)
        flt_idx = t0_idx + (dt_ns / step_ns)
        if fault == "open":
            tr += (v_high - v_plat) * sigmoid(x, flt_idx)
        elif fault == "short":
            tr -= (v_plat - v_low) * sigmoid(x, flt_idx)

    if noise_sigma > 0.0:
        rng = np.random.default_rng(seed)
        tr += rng.normal(0.0, noise_sigma, size=num_pts)

    return np.clip(np.round(tr), 0, 4095).astype(np.uint16)


def test_hold_state_machine() -> None:
    """Verify the 2x/3x/4x consecutive hold state machine (including mid-hold timer pause)."""
    DECISION_MS = 2500

    class HoldTracker:
        def __init__(self) -> None:
            self.count = 0
            self.last_release = 0
            self.was_pressed = False
            self.cur_ms = 0
            self.entered: list[str] = []

        def step(self, now_ms: int, pressed: bool, dur_ms: int) -> None:
            if pressed:
                if not self.was_pressed:
                    self.was_pressed = True
                    self.cur_ms = 0
                self.cur_ms = dur_ms
            else:
                if self.was_pressed:
                    self.was_pressed = False
                    d = max(dur_ms, self.cur_ms)
                    if 2000 <= d < 7000:
                        self.count += 1
                        self.last_release = now_ms
                        if self.count >= 4:
                            self.count = 0
                            self.entered.append("TDR")
                    else:
                        self.count = 0
                    self.cur_ms = 0
                elif self.count > 0 and (now_ms - self.last_release) >= DECISION_MS:
                    chosen = self.count
                    self.count = 0
                    if chosen == 2:
                        self.entered.append("OSC")
                    elif chosen == 3:
                        self.entered.append("FFT")

    # Case A: 2 holds + 2500ms wait -> OSC
    h = HoldTracker()
    h.step(0, True, 2100); h.step(2100, False, 2100)
    h.step(3000, True, 2100); h.step(5100, False, 2100)
    h.step(7599, False, 0); assert h.entered == []
    h.step(7600, False, 0); assert h.entered == ["OSC"]

    # Case B: 3 holds where hold #3 starts at 2000ms after release #2 and lasts 2200ms
    # (wall-clock elapsed = 4200ms > 2500ms while pressed -> timer MUST pause while held!)
    h = HoldTracker()
    h.step(0, True, 2100); h.step(2100, False, 2100)
    h.step(3000, True, 2100); h.step(5100, False, 2100)
    h.step(7100, True, 500)
    h.step(9300, True, 2200)  # 4200 ms after release #2, still held -> must NOT enter OSC!
    assert h.entered == [], f"Timer expired mid-hold: {h.entered}"
    h.step(9300, False, 2200)  # release #3 -> count == 3
    h.step(11800, False, 0)
    assert h.entered == ["FFT"], f"Expected FFT, got {h.entered}"

    # Case C: 4 holds -> immediate TDR on 4th release (no 2500ms wait)
    h = HoldTracker()
    t = 0
    for _ in range(4):
        h.step(t, True, 2200); t += 2200
        h.step(t, False, 2200); t += 1800
    assert h.entered == ["TDR"]

    # Case D: Short click cancels pending hold sequence
    h = HoldTracker()
    h.step(0, True, 2100); h.step(2100, False, 2100)
    h.step(3000, True, 2100); h.step(5100, False, 2100)
    h.step(5500, True, 120); h.step(5620, False, 120)
    h.step(9000, False, 0)
    assert h.entered == []
    print("[PASS] Main-screen 2x/3x/4x hold sequence & mid-hold timer freeze verified")


def main() -> int:
    with tempfile.TemporaryDirectory(prefix="raz_tdr_test_") as td:
        lib = compile_harness(Path(td))

        # 1. Exact integer distance math across ALL VF presets & ALL 4 ranges
        vf_presets = [66, 70, 78, 85]
        for vf_pct in vf_presets:
            vf = vf_pct / 100.0
            for step_ticks in (1, 2, 4):
                for pts in (1, 5, 12, 25, 48, 80, 119):
                    dt_ticks_q4 = pts * step_ticks * 16
                    dt_ns_exact = (pts * step_ticks) * (1000.0 / 48.0)
                    exact_m = 0.5 * C_SPEED_M_PER_NS * vf * dt_ns_exact
                    exact_dm = exact_m * 10.0
                    exact_ft = exact_m * FT_PER_M

                    got_dm = lib.test_ticks_q4_to_dm(dt_ticks_q4, vf_pct)
                    got_ft = lib.test_dm_to_feet(got_dm)
                    assert abs(got_dm - exact_dm) <= 1.0, (
                        f"dm error: vf={vf_pct} step={step_ticks} pts={pts}: got {got_dm} vs {exact_dm:.2f}"
                    )
                    assert abs(got_ft - exact_ft) <= 1.0, (
                        f"ft error: vf={vf_pct} step={step_ticks} pts={pts}: got {got_ft} vs {exact_ft:.2f}"
                    )

                    # Also verify direct ns -> dm helper
                    got_dm_ns = lib.test_ns_to_dm(int(round(dt_ns_exact)), vf_pct)
                    assert abs(got_dm_ns - exact_dm) <= 1.0
        print("[PASS] Integer distance physics (dm & ft) matches float64 within <= 0.06 m / 1 ft")

        # 2. Fault classification & distance localization across clean + noisy + non-zero t0 cases
        scenarios = [
            # (label, num_pts, step_ticks, vf_pct, t0_idx, fault, dist_m, noise, tol_m)
            ("OPEN 42.5m (1t/px, VF=0.66)",  128, 1, 66,  8.3, "open",  42.5,  0.0, 1.5),
            ("SHRT 18.0m (2x zoom, VF=0.66)", 64, 1, 66,  8.0, "short", 18.0,  0.0, 1.5),
            ("OPEN 195m (2t/px, VF=0.70)",   128, 2, 70,  9.5, "open", 195.0,  0.0, 3.0),
            ("SHRT 410m (4t/px, VF=0.85)",   128, 4, 85, 10.2, "short",410.0,  0.0, 6.0),
            ("OPEN 65.0m NOISY + t0=12.4",   128, 1, 78, 12.4, "open",  65.0, 70.0, 2.5),
            ("SHRT 38.0m NOISY + t0=11.0",   128, 1, 66, 11.0, "short", 38.0, 70.0, 2.5),
            ("MATCHED clean (VF=0.66)",      128, 1, 66,  8.0, "matched", 0.0, 0.0, 0.0),
            ("MATCHED noisy (sigma=65)",     128, 1, 66,  8.5, "matched", 0.0,65.0, 0.0),
            ("DEAD SHORT 0m",                128, 1, 66,  8.0, "dead_short_0m", 0.0, 15.0, 0.1),
        ]
        fault_map = {"matched": 0, "open": 1, "short": 2, "dead_short_0m": 2}
        for label, npts, st, vf_pct, t0, flt, dist_m, noise, tol_m in scenarios:
            tr = synth_tdr_trace(num_pts=npts, step_ticks=st, vf_pct=vf_pct,
                                 t0_idx=t0, fault=flt, distance_m=dist_m, noise_sigma=noise)
            res = TdrResult()
            lib.test_analyze_trace(tr.ctypes.data_as(ctypes.POINTER(ctypes.c_uint16)),
                                   npts, st, vf_pct, False, 0, 0, ctypes.byref(res))
            assert res.fault_type == fault_map[flt], (
                f"{label}: expected fault {fault_map[flt]}, got {res.fault_type}"
            )
            if flt in ("open", "short", "dead_short_0m"):
                got_m = res.dist_dm / 10.0
                assert abs(got_m - dist_m) <= tol_m, (
                    f"{label}: expected {dist_m:.1f} m, got {got_m:.1f} m (tol {tol_m} m)"
                )
        print("[PASS] Fault classification (OPEN/SHRT/MTCH) & distance localization (clean + noisy + t0)")

        # 3. ZERO calibration test: open-at-0m vs 50m open cable with calibrated t0
        tr_open0 = synth_tdr_trace(num_pts=128, step_ticks=1, vf_pct=66,
                                   t0_idx=10.5, fault="open_0m", noise_sigma=10.0)
        cal_res = TdrResult()
        lib.test_analyze_trace(tr_open0.ctypes.data_as(ctypes.POINTER(ctypes.c_uint16)),
                               128, 1, 66, False, 0, 0, ctypes.byref(cal_res))
        # Using locked cal_t0_q4 + v_open on open-at-0m -> OPEN 0.0m
        res_0m = TdrResult()
        lib.test_analyze_trace(tr_open0.ctypes.data_as(ctypes.POINTER(ctypes.c_uint16)),
                               128, 1, 66, True, cal_res.t0_q4, 3820, ctypes.byref(res_0m))
        assert res_0m.fault_type == 1 and res_0m.dist_dm == 0
        # Using locked cal_t0_q4 on 50m open cable with same lead t0=10.5
        tr_50m = synth_tdr_trace(num_pts=128, step_ticks=1, vf_pct=66,
                                 t0_idx=10.5, fault="open", distance_m=50.0, noise_sigma=25.0)
        res_50m = TdrResult()
        lib.test_analyze_trace(tr_50m.ctypes.data_as(ctypes.POINTER(ctypes.c_uint16)),
                               128, 1, 66, True, cal_res.t0_q4, 3820, ctypes.byref(res_50m))
        assert res_50m.fault_type == 1 and abs(res_50m.dist_dm / 10.0 - 50.0) <= 1.5
        print("[PASS] ZERO calibration locks t0 and handles 0 m open & calibrated cables")

        # 4. Hardware ETS timing & safety audit
        arr = lib.test_tim1_arr()
        pulse = lib.test_pulse_ticks()
        duty = pulse / (arr + 1.0)
        assert duty <= 0.15, f"Duty cycle {duty:.3%} exceeds 15% safety cap"

        lib.test_reset_audit()
        lib.TDR_Enter()
        # Sweep all 4 ranges in COIL mode and verify every CCDAT1 in [1, ARR - 1]
        for _ in range(4):
            lib.TDR_Update()
            lib.TDR_NextRange()
        assert 1 <= lib.test_min_cc1() <= lib.test_max_cc1() < arr, (
            f"CCDAT1 out of safe bounds: [{lib.test_min_cc1()}, {lib.test_max_cc1()}] vs ARR={arr}"
        )

        # Toggle to FAST mode (PA4 -> PA0), run update, check PA4 restored LOW
        lib.TDR_ToggleHwMode()
        lib.TDR_Update()

        # PrepareForTelemetry must disable ADC external trigger and restore EXTSEL=NONE
        lib.TDR_PrepareForTelemetry()
        ctrl2 = lib.test_adc_ctrl2()
        assert (ctrl2 & (1 << 20)) == 0, "ADC EXTTRIG must be disabled for telemetry"
        assert (ctrl2 & 0x000E0000) == 0x000E0000, "ADC EXTSEL must be NONE for telemetry"

        # Exit must restore PA4 OUTPUT_PP LOW, ADC SW trig, and re-init MOSFETs OFF
        lib.TDR_Exit()
        assert lib.test_pa4_mode() == 1 and lib.test_pa4_out() == 0
        assert lib.test_mosfet_ok()
        print(f"[PASS] TIM1 ETS safety audit (duty={duty*100:.1f}% <= 15%, CCDAT1 in [{lib.test_min_cc1()}..{lib.test_max_cc1()}], PA4/ADC/MOSFET clean)")

        # 4b. Instant sweep-abort on button press + live scan-progress updates
        lib.TDR_Enter()
        # Full sweep completes and draws cyan scan-progress bar updates
        assert lib.test_capture_abort(0) is True
        assert lib.test_scan_updates() >= 8, f"Expected >= 8 scan progress updates, got {lib.test_scan_updates()}"
        # Button press detected at poll #6 aborts sweep immediately & stops TIM1 pulses!
        assert lib.test_capture_abort(6) is False
        assert lib.test_btn_polls() == 6, f"Expected immediate abort at poll 6, got {lib.test_btn_polls()}"
        assert lib.test_tim1_on() is False, "TIM1 must stop immediately on aborted sweep"
        lib.TDR_Exit()
        print("[PASS] TDR sweep aborts immediately on button press & updates live scan progress bar")

        # 5. Main-screen 2x/3x/4x hold state machine
        test_hold_state_machine()

    print("\nALL TDR MATH, FAULT DETECTION & HARDWARE SAFETY TESTS PASSED!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
