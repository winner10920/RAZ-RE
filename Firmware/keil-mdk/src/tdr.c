/**
 * @file tdr.c
 * @brief Standalone Equivalent-Time Sampling (ETS) Time Domain Reflectometer (TDR)
 *        for Nations Tech N32G031K8 (XD0011 128x160 TFT board)
 *
 * Memory Design (8 KB SRAM budget):
 *   Reuses the existing 1024-byte global `buffer[BUFFER_SIZE]` (idle whenever
 *   SPI Flash streaming / Gallery / FFT / Scope is inactive):
 *     - buffer[0..255]   : uint16_t trace[128]    (averaged 12-bit ETS trace)
 *     - buffer[256..511] : uint16_t baseline[128] (ZERO-calibrated open-lead baseline)
 *     - buffer[512..639] : uint8_t  prev_y0[128]  (previous column trace top y)
 *     - buffer[640..767] : uint8_t  prev_y1[128]  (previous column trace bot y)
 *   Total static module state: ~40 bytes SRAM.
 */

#include "tdr.h"
#include "main.h"
#include "nv3029.h"
#include "mosfet_pwm.h"
#include "settings.h"
#include "button.h"
#include "sleep_wake.h"
#include "iwdg.h"
#include "n32g031.h"
#include "n32g031_adc.h"
#include "n32g031_gpio.h"
#include "n32g031_rcc.h"
#include "n32g031_tim.h"
#include "n32g031_spi.h"
#include <stdio.h>
#include <string.h>

#ifndef GPIO_AF5_TIM1
  #define GPIO_AF5_TIM1         ((uint8_t)0x05U)
#endif

/* ============================================================================
 * Display Geometry (128 x 160 TFT — strict non-overlapping zones)
 * ============================================================================ */

#define TDR_HDR_Y               0U
#define TDR_HDR_H               10U
#define TDR_STATUS_Y            10U     /* y = 10..18: fault & distance readout */
#define TDR_SCAN_BAR_Y          19U     /* y = 19..20: 2 px live scan progress  */
#define TDR_BORDER_TOP_Y        20U
#define TDR_MARKER_Y            21U     /* y = 21..23: t0 tick + fault caret    */
#define TDR_GRAPH_Y_TOP         24U     /* Trace area top                       */
#define TDR_GRAPH_Y_BOT         135U    /* Trace area bottom (inclusive)        */
#define TDR_GRAPH_H             112U    /* 135 - 24 + 1                         */
#define TDR_REF50_Y_DEFAULT     80U     /* Default 50% matched reference y      */
#define TDR_AXIS_LINE_Y         136U
#define TDR_AXIS_TXT_Y          139U    /* y = 139..146: distance axis labels   */
#define TDR_FOOTER_LINE_Y       149U
#define TDR_FOOTER_TXT_Y        151U    /* y = 151..158: compact control hints  */

#define TDR_TIM1_EVTGEN         (*(volatile uint16_t *)((uintptr_t)TIM1 + 0x14UL))
#define TDR_TIM1_REPCNT         (*(volatile uint16_t *)((uintptr_t)TIM1 + 0x30UL))
#define TDR_DEFAULT_RANGE_IDX   1U      /* 1 tick/px (128 pts, ~247m @ VF=0.66) */

/* Detection thresholds (12-bit ADC counts) */
#define TDR_MIN_LAUNCH_STEP     180U    /* Below this -> 0 m dead short         */
#define TDR_MIN_FAULT_DELTA     180U    /* Minimum reflection deviation         */
#define TDR_DEADZONE_PTS        4U      /* Dead-zone bins after t0 launch edge  */

/* ============================================================================
 * Range & Velocity Factor Tables (const Flash)
 * ============================================================================ */

typedef struct {
    uint8_t  num_pts;           /* 64 (2x zoom) or 128                          */
    uint8_t  px_per_pt;         /* 2 (2x zoom) or 1                             */
    uint8_t  step_ticks;        /* TIM1 ticks per ETS sample (1, 2, or 4)       */
} TdrRangeCfg_t;

static const TdrRangeCfg_t k_tdr_ranges[TDR_RANGE_COUNT] = {
    {  64U, 2U, 1U }, /* Range 0: 2x Zoom, 20.83 ns/step, 1.33 us window (~115m post-t0) */
    { 128U, 1U, 1U }, /* Range 1: 1t/px,   20.83 ns/px,   2.67 us window (~247m post-t0) */
    { 128U, 1U, 2U }, /* Range 2: 2t/px,   41.67 ns/px,   5.33 us window (~495m post-t0) */
    { 128U, 1U, 4U }  /* Range 3: 4t/px,   83.33 ns/px,  10.67 us window (~989m post-t0) */
};

typedef struct {
    uint8_t     vf_pct;         /* Velocity factor in percent (e.g. 66 = 0.66)  */
    const char *lbl;            /* Compact 3-char label for header (".66")      */
} TdrVfPreset_t;

static const TdrVfPreset_t k_tdr_vfs[TDR_VF_COUNT] = {
    { 66U, ".66" }, /* RG-58 / Cat5e (default) */
    { 70U, ".70" }, /* Cat6 / THHN             */
    { 78U, ".78" }, /* Foam Coax (RG-6)        */
    { 85U, ".85" }  /* Romex / Twin-lead       */
};

/* ============================================================================
 * Shared Buffer Overlay (Zero Extra Buffer SRAM)
 * ============================================================================ */

static uint16_t *tdr_buf_trace(void)    { return (uint16_t *)(void *)(buffer + 0U);   }
static uint16_t *tdr_buf_baseline(void) { return (uint16_t *)(void *)(buffer + 256U); }
static uint8_t  *tdr_buf_prev_y0(void)  { return (uint8_t  *)(buffer + 512U);         }
static uint8_t  *tdr_buf_prev_y1(void)  { return (uint8_t  *)(buffer + 640U);         }

/* ============================================================================
 * Module State (~44 bytes SRAM)
 * ============================================================================ */

static bool     s_active         = false;
static bool     s_hw_ready       = false;
static uint8_t  s_hw_mode        = (uint8_t)TDR_DEFAULT_HW_MODE;
static uint8_t  s_range_idx      = TDR_DEFAULT_RANGE_IDX;
static uint8_t  s_vf_idx         = 0U;
static bool     s_zeroed         = false;
static uint8_t  s_zero_range_idx = 0xFFU;
static uint8_t  s_zero_hw_mode   = 0xFFU;
static uint16_t s_zero_t0_q4     = (TDR_PRE_LAUNCH_BINS << 4);
static uint16_t s_zero_v_open    = 3600U;
static uint8_t  s_prev_t0_x      = 0xFFU;
static uint8_t  s_prev_flt_x     = 0xFFU;
static uint8_t  s_ref50_y        = TDR_REF50_Y_DEFAULT;
static uint32_t s_zero_banner_ms = 0U;
static uint32_t s_last_txt_ms    = 0U;
static uint8_t  s_spin_phase     = 0U;
static uint8_t  s_scan_bar_px    = 0U;

static void tdr_draw_scan_progress(uint8_t completed, uint8_t total)
{
    uint8_t target_px = (total > 0U)
                      ? (uint8_t)(((uint16_t)completed * NV3029_WIDTH) / total)
                      : 0U;
    if (target_px > NV3029_WIDTH) {
        target_px = NV3029_WIDTH;
    }

    if (completed == 0U || target_px < s_scan_bar_px) {
        /* Reset 2 px track: row 19 black, row 20 darkgrey baseline */
        LCD_FillRect(0U, TDR_SCAN_BAR_Y, NV3029_WIDTH, 1U, COLOR_BLACK);
        LCD_FillRect(0U, (uint8_t)(TDR_SCAN_BAR_Y + 1U), NV3029_WIDTH, 1U, COLOR_DARKGREY);
        s_scan_bar_px = 0U;
    }

    if (target_px > s_scan_bar_px) {
        LCD_FillRect(s_scan_bar_px, TDR_SCAN_BAR_Y,
                     (uint8_t)(target_px - s_scan_bar_px), 2U, COLOR_CYAN);
        s_scan_bar_px = target_px;
    }
}

static void tdr_draw_spinner(void)
{
    static const char k_spin[4] = { '|', '/', '-', '\\' };
    char s[2];
    s[0] = k_spin[s_spin_phase & 3U];
    s[1] = '\0';
    s_spin_phase++;
    LCD_draw_string(58U, 1U, s, COLOR_YELLOW, COLOR_NAVY, 1U);
}

/* ============================================================================
 * Pure Integer TDR Physics & Fault Analysis Engine (0 float/double)
 * ============================================================================ */

/**
 * @brief Convert nanoseconds round-trip time + VF% into distance in decimeters (0.1 m).
 *        Physics: d = (c / 2) * VF * dt, where c / 2 = 0.149896229 m/ns (~1499 / 10000).
 *        dist_dm = (dt_ns * vf_pct * 1499 + 50000) / 100000.
 */
static uint32_t tdr_ns_to_dm(uint32_t dt_ns, uint8_t vf_pct)
{
    /* Fits safely in uint32_t up to dt_ns = 33,000 ns (vf_pct = 85 -> 4.2e9) */
    return (dt_ns * (uint32_t)vf_pct * 1499UL + 50000UL) / 100000UL;
}

/**
 * @brief Convert TIM1 48 MHz ticks in Q4 (16 = 1 tick = 20.833 ns) to nanoseconds.
 */
static uint32_t tdr_ticks_q4_to_ns(uint32_t dt_ticks_q4)
{
    /* dt_ns = (dt_ticks_q4 / 16) * (1000 / 48) = (dt_ticks_q4 * 125) / 96 */
    return (dt_ticks_q4 * 125UL + 48UL) / 96UL;
}

/**
 * @brief Convert TIM1 48 MHz ticks in Q4 + VF% directly to decimeters (0.1 m)
 *        avoiding intermediate ns quantization rounding error.
 *        dist_dm = (dt_ticks_q4 * vf_pct * 1499 + 38400) / 76800.
 */
static uint32_t tdr_ticks_q4_to_dm(uint32_t dt_ticks_q4, uint8_t vf_pct)
{
    return (dt_ticks_q4 * (uint32_t)vf_pct * 1499UL + 38400UL) / 76800UL;
}

/**
 * @brief Convert decimeters (0.1 m) to integer feet (1 m = 3.28084 ft).
 */
static uint32_t tdr_dm_to_feet(uint32_t dist_dm)
{
    return (dist_dm * 3281UL + 5000UL) / 10000UL;
}

/**
 * @brief Inline 3-point binomial smoothing filter [1, 2, 1] / 4 (zero extra RAM).
 */
static uint16_t tdr_smooth3(const uint16_t *tr, uint8_t idx, uint8_t n)
{
    uint16_t a = (idx > 0U) ? tr[idx - 1U] : tr[0];
    uint16_t b = tr[idx];
    uint16_t c = (idx + 1U < n) ? tr[idx + 1U] : tr[n - 1U];
    return (uint16_t)(((uint32_t)a + ((uint32_t)b << 1) + (uint32_t)c + 2UL) >> 2);
}

/**
 * @brief Find Q4 sub-sample index where smoothed trace crosses `thresh` between
 *        bins [start..end] in the given direction (`rising = true` or `false`).
 */
static uint16_t tdr_find_crossing_q4(const uint16_t *tr, uint8_t n,
                                     uint8_t start, uint8_t end,
                                     uint16_t thresh, bool rising)
{
    if (start < 1U) start = 1U;
    if (end >= n)   end   = (uint8_t)(n - 1U);

    for (uint8_t i = start; i <= end; i++) {
        uint16_t v0 = tdr_smooth3(tr, (uint8_t)(i - 1U), n);
        uint16_t v1 = tdr_smooth3(tr, i, n);

        if (rising && (v0 < thresh) && (v1 >= thresh)) {
            uint32_t diff = (uint32_t)(v1 - v0);
            uint32_t frac = (diff > 0UL) ? ((((uint32_t)(thresh - v0) << 4) + (diff >> 1)) / diff) : 0UL;
            if (frac > 16UL) frac = 16UL;
            return (uint16_t)(((uint16_t)(i - 1U) << 4) + (uint16_t)frac);
        }
        if (!rising && (v0 > thresh) && (v1 <= thresh)) {
            uint32_t diff = (uint32_t)(v0 - v1);
            uint32_t frac = (diff > 0UL) ? ((((uint32_t)(v0 - thresh) << 4) + (diff >> 1)) / diff) : 0UL;
            if (frac > 16UL) frac = 16UL;
            return (uint16_t)(((uint16_t)(i - 1U) << 4) + (uint16_t)frac);
        }
    }
    return (uint16_t)((uint16_t)start << 4);
}

/**
 * @brief Analyze a TDR ETS trace to locate launch t0, classify OPEN/SHRT/MTCH,
 *        and compute fault distance in decimeters and feet.
 *
 * Works both uncalibrated (auto-estimating t0 from the initial 50% rising edge)
 * and ZERO-calibrated (using locked `cal_t0_q4` and `cal_v_open`).
 */
static void tdr_analyze_trace(const uint16_t *tr, uint8_t n,
                              uint8_t step_ticks, uint8_t vf_pct,
                              bool use_cal, uint16_t cal_t0_q4, uint16_t cal_v_open,
                              TdrResult_t *out)
{
    memset(out, 0, sizeof(*out));
    if (n < 16U) {
        return;
    }

    /* 1. Pre-launch baseline v_low (average of first 4 pre-launch samples) */
    uint32_t low_sum = 0UL;
    for (uint8_t i = 0U; i < 4U; i++) {
        low_sum += tr[i];
    }
    uint16_t v_low = (uint16_t)((low_sum + 2UL) >> 2);
    out->v_low = v_low;

    /* 2. Locate initial rising launch edge inside early window [1 .. min(28, n-4)] */
    uint8_t search_end = (n > 32U) ? 28U : (uint8_t)(n - 4U);
    uint16_t v_early_max = v_low;
    int32_t  max_slope   = 0L;
    uint8_t  slope_idx   = TDR_PRE_LAUNCH_BINS;

    for (uint8_t i = 2U; i <= search_end; i++) {
        uint16_t cur = tdr_smooth3(tr, i, n);
        if (cur > v_early_max) {
            v_early_max = cur;
        }
        int32_t s = (int32_t)tdr_smooth3(tr, (uint8_t)(i + 1U), n)
                  - (int32_t)tdr_smooth3(tr, (uint8_t)(i - 1U), n);
        if (s > max_slope) {
            max_slope = s;
            slope_idx = i;
        }
    }

    /* If voltage never rose meaningfully at launch -> dead short right at 0 m */
    if ((v_early_max <= v_low) || ((uint16_t)(v_early_max - v_low) < TDR_MIN_LAUNCH_STEP)) {
        out->fault_type = TDR_FAULT_SHORT;
        out->t0_q4      = use_cal ? cal_t0_q4 : (uint16_t)(TDR_PRE_LAUNCH_BINS << 4);
        out->fault_q4   = out->t0_q4;
        out->v_plat     = v_low;
        out->v_refl     = v_low;
        return;
    }

    /* 3. Estimate initial launch plateau v_plat just after the rising edge settles */
    uint8_t plat_start = (uint8_t)(slope_idx + 2U);
    if (plat_start + 3U >= n) {
        plat_start = (uint8_t)(n - 4U);
    }
    uint32_t plat_sum = 0UL;
    for (uint8_t i = 0U; i < 4U; i++) {
        plat_sum += tdr_smooth3(tr, (uint8_t)(plat_start + i), n);
    }
    uint16_t v_plat = (uint16_t)((plat_sum + 2UL) >> 2);
    out->v_plat = v_plat;

    /* 4. Determine t0 (Q4): use locked ZERO calibration if valid, else 50% launch edge */
    uint16_t launch_mid = (uint16_t)(v_low + ((v_plat > v_low) ? ((v_plat - v_low) >> 1) : 0U));
    uint8_t  t0_lo      = (slope_idx > 4U) ? (uint8_t)(slope_idx - 4U) : 1U;
    uint8_t  t0_hi      = (uint8_t)(slope_idx + 3U);
    uint16_t auto_t0_q4 = tdr_find_crossing_q4(tr, n, t0_lo, t0_hi, launch_mid, true);
    uint16_t t0_q4      = use_cal ? cal_t0_q4 : auto_t0_q4;
    out->t0_q4 = t0_q4;

    /* If ZERO calibrated and the launch plateau ALREADY sits near full open voltage
     * (i.e. open cable at 0 m, no incident 50% step), report OPEN at 0.0 m! */
    if (use_cal && (cal_v_open > v_low + 400U)) {
        uint16_t open_85 = (uint16_t)(v_low + (((uint32_t)(cal_v_open - v_low) * 85UL) / 100UL));
        if (v_plat >= open_85) {
            out->fault_type = TDR_FAULT_OPEN;
            out->fault_q4   = t0_q4;
            out->v_refl     = v_plat;
            return;
        }
    }

    /* 5. Post-launch reflection scan after dead zone */
    uint8_t t0_bin = (uint8_t)((t0_q4 + 8U) >> 4);
    uint8_t scan_start = (uint8_t)(t0_bin + TDR_DEADZONE_PTS);
    if (scan_start < (uint8_t)(plat_start + 2U)) {
        scan_start = (uint8_t)(plat_start + 2U);
    }
    if (scan_start >= (uint8_t)(n - 2U)) {
        out->fault_type = TDR_FAULT_MATCHED;
        out->v_refl     = v_plat;
        return;
    }

    /* Adaptive threshold: max(TDR_MIN_FAULT_DELTA, 22% of launch step) */
    uint16_t launch_amp = (v_plat > v_low) ? (uint16_t)(v_plat - v_low) : 0U;
    uint16_t thresh     = (uint16_t)((launch_amp * 22UL) / 100UL);
    if (thresh < TDR_MIN_FAULT_DELTA) {
        thresh = TDR_MIN_FAULT_DELTA;
    }

    /* Scan for FIRST sustained reflection (2 consecutive bins exceeding +/- thresh)
     * so primary discontinuity is found before secondary multi-bounce echoes. */
    uint8_t        hit_idx  = 0U;
    TdrFaultType_t hit_type = TDR_FAULT_MATCHED;

    for (uint8_t i = scan_start; i < (uint8_t)(n - 1U); i++) {
        int32_t d0 = (int32_t)tdr_smooth3(tr, i, n) - (int32_t)v_plat;
        int32_t d1 = (int32_t)tdr_smooth3(tr, (uint8_t)(i + 1U), n) - (int32_t)v_plat;

        if ((d0 >= (int32_t)thresh) && (d1 >= (int32_t)thresh)) {
            hit_idx  = i;
            hit_type = TDR_FAULT_OPEN;
            break;
        }
        if ((d0 <= -(int32_t)thresh) && (d1 <= -(int32_t)thresh)) {
            hit_idx  = i;
            hit_type = TDR_FAULT_SHORT;
            break;
        }
    }

    if (hit_type == TDR_FAULT_MATCHED) {
        out->fault_type = TDR_FAULT_MATCHED;
        out->fault_q4   = t0_q4;
        out->v_refl     = v_plat;
        return;
    }

    /* 6. Measure post-reflection settled level in window [hit_idx .. min(n-1, hit_idx+12)]
     *    and localize exact 50% midpoint crossing of the reflection step in Q4. */
    uint8_t ext_end = (uint8_t)(hit_idx + 12U);
    if (ext_end >= n) ext_end = (uint8_t)(n - 1U);

    uint16_t v_refl = tdr_smooth3(tr, hit_idx, n);
    for (uint8_t i = hit_idx; i <= ext_end; i++) {
        uint16_t v = tdr_smooth3(tr, i, n);
        if ((hit_type == TDR_FAULT_OPEN)  && (v > v_refl)) v_refl = v;
        if ((hit_type == TDR_FAULT_SHORT) && (v < v_refl)) v_refl = v;
    }

    uint16_t refl_mid   = (uint16_t)(((uint32_t)v_plat + (uint32_t)v_refl) >> 1);
    uint8_t  cross_from = (hit_idx > scan_start + 2U) ? (uint8_t)(hit_idx - 2U) : scan_start;
    uint16_t fault_q4   = tdr_find_crossing_q4(tr, n, cross_from, ext_end,
                                               refl_mid, (hit_type == TDR_FAULT_OPEN));

    uint32_t dt_pts_q4   = (fault_q4 > t0_q4) ? (uint32_t)(fault_q4 - t0_q4) : 0UL;
    uint32_t dt_ticks_q4 = dt_pts_q4 * (uint32_t)step_ticks;

    out->fault_type = hit_type;
    out->fault_q4   = fault_q4;
    out->v_refl     = v_refl;
    out->dt_ns      = tdr_ticks_q4_to_ns(dt_ticks_q4);
    out->dist_dm    = tdr_ticks_q4_to_dm(dt_ticks_q4, vf_pct);
    out->dist_ft    = tdr_dm_to_feet(out->dist_dm);
}

/* ============================================================================
 * Hardware ETS Engine: TIM1 Compare-to-ADC Zero-Jitter Triggering
 * ============================================================================ */

static void tdr_adc_set_ext_trig_t1_cc1(uint8_t adc_ch)
{
    ADC_ConfigClk(ADC_CTRL3_CKMOD_AHB, RCC_ADCHCLK_DIV3); /* 16 MHz ADCCLK (max valid) */
    ADC_ConfigRegularChannel(ADC, adc_ch, 1U, ADC_SAMP_TIME_6CYCLES5); /* Shortest valid */

    /* Select TIM1_CC1 as regular external trigger and enable external triggering */
    uint32_t ctrl2 = ADC->CTRL2;
    ctrl2 &= ~0x000E0000UL;                /* Clear EXTSEL[2:0] -> 0 = ADC_EXT_TRIGCONV_T1_CC1 */
    ctrl2 |= (1UL << 20);                  /* EXTTRIG = 1 */
    ADC->CTRL2 = ctrl2;
    ADC->STS   = (~(uint32_t)ADC_FLAG_ENDC) & ADC_STS_RESERVE_MASK;
}

static void tdr_adc_restore_sw_trig(void)
{
    uint32_t ctrl2 = ADC->CTRL2;
    ctrl2 &= ~(1UL << 20);                 /* EXTTRIG = 0 */
    ctrl2 |= ADC_EXT_TRIGCONV_NONE;        /* EXTSEL = SWSTART */
    ADC->CTRL2 = ctrl2;
    ADC_ConfigClk(ADC_CTRL3_CKMOD_AHB, RCC_ADCHCLK_DIV6); /* 8 MHz default for adc.c */
}

static void tdr_hw_configure(void)
{
    GPIO_InitType        gpio_init;
    TIM_TimeBaseInitType tb_init;
    OCInitType           oc_init;

    /* Force TV1 MOSFET (PA5 / TIM8) OFF first */
    TIM_EnableCtrlPwmOutputs(TIM8, DISABLE);
    TIM_Enable(TIM8, DISABLE);
    GPIO_InitStruct(&gpio_init);
    gpio_init.Pin       = GPIO_PIN_5;
    gpio_init.GPIO_Mode = GPIO_MODE_INPUT; /* High-Z on TV1 gate (pull-down on PCB keeps OFF) */
    gpio_init.GPIO_Pull = GPIO_PULL_DOWN;
    GPIO_InitPeripheral(GPIOA, &gpio_init);

    /* Ensure PA4 starts safely LOW */
    GPIO_InitStruct(&gpio_init);
    gpio_init.Pin          = GPIO_PIN_4;
    gpio_init.GPIO_Mode    = GPIO_MODE_OUTPUT_PP;
    gpio_init.GPIO_Speed   = GPIO_SPEED_HIGH;
    gpio_init.GPIO_Current = GPIO_DC_HIGH;
    gpio_init.GPIO_Pull    = GPIO_NO_PULL;
    GPIO_InitPeripheral(GPIOA, &gpio_init);
    GPIO_ResetBits(GPIOA, GPIO_PIN_4);

    /* Stop TIM1 before reconfiguring */
    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_TIM1 | RCC_APB2_PERIPH_AFIO |
                            RCC_APB2_PERIPH_GPIOA | RCC_APB2_PERIPH_GPIOB, ENABLE);
    TIM_EnableCtrlPwmOutputs(TIM1, DISABLE);
    TIM_Enable(TIM1, DISABLE);

    /* Common TIM1 timebase: PSC = 0 (48 MHz = 20.833 ns/tick), ARR = 4799 (10 kHz PRF) */
    TIM_InitTimBaseStruct(&tb_init);
    tb_init.Prescaler = 0U;
    tb_init.CntMode   = TIM_CNT_MODE_UP;
    tb_init.Period    = TDR_TIM1_ARR;
    tb_init.ClkDiv    = 0U;
    tb_init.RepetCnt  = 0U;
    TIM_InitTimeBase(TIM1, &tb_init);
    TIM_ConfigArPreload(TIM1, DISABLE);

    /* TIM1_CH1: Internal PWM2 trigger (OC1REF rises 0->1 at exact CNT == CCDAT1) */
    TIM_InitOcStruct(&oc_init);
    oc_init.OcMode       = TIM_OCMODE_PWM2;
    oc_init.OutputState  = TIM_OUTPUT_STATE_DISABLE; /* Internal ADC trigger only */
    oc_init.OutputNState = TIM_OUTPUT_NSTATE_DISABLE;
    oc_init.Pulse        = TDR_LAUNCH_TICK;
    oc_init.OcPolarity   = TIM_OC_POLARITY_HIGH;
    oc_init.OcIdleState  = TIM_OC_IDLE_STATE_RESET;
    TIM_InitOc1(TIM1, &oc_init);
    TIM_ConfigOc1Preload(TIM1, TIM_OC_PRE_LOAD_DISABLE);

    if (s_hw_mode == TDR_MODE_COIL) {
        /* COIL mode: TIM1_CH3 (PB8 / TV2) in PWM2 -> LOW for [0..4159], HIGH for [4160..4799]
         * (13.33 us pulse, 13.3% duty cycle, rising launch edge at CNT == TDR_LAUNCH_TICK) */
        oc_init.OcMode       = TIM_OCMODE_PWM2;
        oc_init.OutputState  = TIM_OUTPUT_STATE_ENABLE;
        oc_init.OutputNState = TIM_OUTPUT_NSTATE_DISABLE;
        oc_init.Pulse        = TDR_LAUNCH_TICK;
        oc_init.OcPolarity   = TIM_OC_POLARITY_HIGH;
        oc_init.OcIdleState  = TIM_OC_IDLE_STATE_RESET;
        TIM_InitOc3(TIM1, &oc_init);
        TIM_ConfigOc3Preload(TIM1, TIM_OC_PRE_LOAD_DISABLE);

        /* Route PB8 to TIM1_CH3 (AF5) */
        GPIO_InitStruct(&gpio_init);
        gpio_init.Pin            = GPIO_PIN_8;
        gpio_init.GPIO_Mode      = GPIO_MODE_AF_PP;
        gpio_init.GPIO_Speed     = GPIO_SPEED_HIGH;
        gpio_init.GPIO_Current   = GPIO_DC_HIGH;
        gpio_init.GPIO_Pull      = GPIO_NO_PULL;
        gpio_init.GPIO_Alternate = GPIO_AF5_TIM1;
        GPIO_InitPeripheral(GPIOB, &gpio_init);

        /* RX on PA1 (TV1_SENSE, ADC_CH_1) */
        tdr_adc_set_ext_trig_t1_cc1(ADC_CH_1);
    } else {
        /* FAST mode: Clamp PB8 (TV2) strictly OFF; TX on PA4, RX on PA0 (ADC_CH_0) */
        GPIO_InitStruct(&gpio_init);
        gpio_init.Pin       = GPIO_PIN_8;
        gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
        gpio_init.GPIO_Pull = GPIO_NO_PULL;
        GPIO_InitPeripheral(GPIOB, &gpio_init);
        GPIO_ResetBits(GPIOB, GPIO_PIN_8);

        tdr_adc_set_ext_trig_t1_cc1(ADC_CH_0);
    }

    s_hw_ready = true;
}

static void tdr_hw_stop_pulses(void)
{
    TIM_EnableCtrlPwmOutputs(TIM1, DISABLE);
    TIM_Enable(TIM1, DISABLE);
    GPIO_ResetBits(GPIOA, GPIO_PIN_4);
    GPIO_ResetBits(GPIOB, GPIO_PIN_8);
    s_hw_ready = false;
}

/**
 * @brief Acquire one averaged ETS trace across num_pts delay bins.
 *        When allow_abort is true, polls Button_Update() on every bin and
 *        immediately aborts + stops pulses if user button input is detected.
 * @return true if the full sweep completed, false if aborted for button input.
 */
static bool tdr_capture_trace(uint16_t *dst, bool allow_abort)
{
    const TdrRangeCfg_t *rcfg = &k_tdr_ranges[s_range_idx];
    uint8_t  num_pts    = rcfg->num_pts;
    uint8_t  step_ticks = rcfg->step_ticks;
    uint32_t clr_endc   = (~(uint32_t)ADC_FLAG_ENDC) & ADC_STS_RESERVE_MASK;

    if (allow_abort) {
        Button_Update();
        if (Button_HasPendingInput()) {
            tdr_hw_stop_pulses();
            return false;
        }
    }

    if (!s_hw_ready) {
        tdr_hw_configure();
    }

    tdr_draw_spinner();
    tdr_draw_scan_progress(0U, num_pts);

    if (s_hw_mode == TDR_MODE_COIL) {
        /* Hardware-timed zero-jitter ETS: TIM1_CH3 drives TV2 at CNT==4160,
         * TIM1_CH1 triggers ADC at exact CNT==cc1 (48 MHz = 20.833 ns resolution). */
        uint16_t pre_ticks = (uint16_t)(TDR_PRE_LAUNCH_BINS * step_ticks);

        TIM1->CNT       = 0U;
        TDR_TIM1_REPCNT = 0U;
        TDR_TIM1_EVTGEN = 0x0001U;
        TIM1->STS       = (uint16_t)~TIM_FLAG_UPDATE;
        TIM_Enable(TIM1, ENABLE);
        TIM_EnableCtrlPwmOutputs(TIM1, ENABLE);

        for (uint8_t i = 0U; i < num_pts; i++) {
            uint16_t cc1 = (uint16_t)(TDR_LAUNCH_TICK - pre_ticks + ((uint16_t)i * (uint16_t)step_ticks));
            if (cc1 < 1U) cc1 = 1U;
            if (cc1 >= TDR_TIM1_ARR) cc1 = (uint16_t)(TDR_TIM1_ARR - 1U);

            TIM_SetCmp1(TIM1, cc1);

            /* Wait one update cycle so any previous trigger settles cleanly */
            TIM1->STS = (uint16_t)~TIM_FLAG_UPDATE;
            uint32_t guard = 50000UL;
            while (((TIM1->STS & TIM_FLAG_UPDATE) == 0U) && --guard) {}
            ADC->STS = clr_endc;

            uint32_t acc = 0UL;
            for (uint8_t p = 0U; p < (uint8_t)TDR_AVG_PULSES; p++) {
                guard = 50000UL;
                while (((ADC->STS & ADC_FLAG_ENDC) == 0UL) && --guard) {}
                acc += (uint32_t)(ADC->DAT & 0x0FFFU);
                ADC->STS = clr_endc;
            }
            dst[i] = (uint16_t)((acc + (TDR_AVG_PULSES / 2U)) / TDR_AVG_PULSES);

            Button_Update();
            if (allow_abort && Button_HasPendingInput()) {
                tdr_hw_stop_pulses();
                return false;
            }

            if ((i & 0x0FU) == 0x0FU) {
                tdr_draw_scan_progress((uint8_t)(i + 1U), num_pts);
                if (IWDG_IsEnabled()) {
                    IWDG_Feed();
                }
            }
        }

        /* Stop pulse train between frames so idle power & thermal load stay minimal */
        TIM_EnableCtrlPwmOutputs(TIM1, DISABLE);
        TIM_Enable(TIM1, DISABLE);
    } else {
        /* FAST mode: PA4 push-pull launch synchronized to TIM1_CC1 -> ADC trigger
         * inside a microsecond IRQ-masked window for deterministic 20.833 ns steps. */
        TIM_EnableCtrlPwmOutputs(TIM1, DISABLE);
        TIM_Enable(TIM1, DISABLE);
        TIM1->AR        = TDR_TIM1_ARR;
        TDR_TIM1_REPCNT = 0U;

        for (uint8_t i = 0U; i < num_pts; i++) {
            bool     fire_pulse = (i >= TDR_PRE_LAUNCH_BINS);
            uint16_t cc1        = fire_pulse
                                ? (uint16_t)(1U + ((uint16_t)(i - TDR_PRE_LAUNCH_BINS) * (uint16_t)step_ticks))
                                : 16U;
            if (cc1 >= TDR_TIM1_ARR) cc1 = (uint16_t)(TDR_TIM1_ARR - 1U);
            TIM_SetCmp1(TIM1, cc1);

            uint32_t acc = 0UL;
            for (uint8_t p = 0U; p < (uint8_t)TDR_AVG_PULSES; p++) {
                TIM_Enable(TIM1, DISABLE);
                TIM1->CNT = 0U;
                TIM1->STS = (uint16_t)~TIM_FLAG_UPDATE;
                ADC->STS  = clr_endc;
                GPIOA->PBC = GPIO_PIN_4;

                __disable_irq();
                TIM_Enable(TIM1, ENABLE);
                if (fire_pulse) {
                    GPIOA->PBSC = GPIO_PIN_4; /* Deterministic fixed offset from TIM1 start */
                }
                uint32_t guard = 20000UL;
                while (((ADC->STS & ADC_FLAG_ENDC) == 0UL) && --guard) {}
                uint16_t raw = (uint16_t)(ADC->DAT & 0x0FFFU);
                GPIOA->PBC = GPIO_PIN_4;      /* Immediately drop PA4 LOW (< 10% duty) */
                TIM_Enable(TIM1, DISABLE);
                __enable_irq();

                ADC->STS = clr_endc;
                acc += raw;

                /* Brief line discharge settle (~15 us) before next pulse */
                for (volatile uint16_t settle = 0U; settle < 120U; settle++) {}
            }
            dst[i] = (uint16_t)((acc + (TDR_AVG_PULSES / 2U)) / TDR_AVG_PULSES);

            Button_Update();
            if (allow_abort && Button_HasPendingInput()) {
                tdr_hw_stop_pulses();
                return false;
            }

            if ((i & 0x0FU) == 0x0FU) {
                tdr_draw_scan_progress((uint8_t)(i + 1U), num_pts);
                if (IWDG_IsEnabled()) {
                    IWDG_Feed();
                }
            }
        }
        GPIOA->PBC = GPIO_PIN_4;
    }

    tdr_draw_scan_progress(num_pts, num_pts);
    return true;
}

/* ============================================================================
 * Fast Flicker-Free Incremental TFT Rendering (Polled 8-bit SPI1)
 * ============================================================================ */

static void tdr_spi1_fill_pixels(uint16_t color, uint16_t count)
{
    uint8_t hi = (uint8_t)(color >> 8);
    uint8_t lo = (uint8_t)(color & 0xFFU);

    LCD_dc_data();
    while (count-- > 0U) {
        while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_TE_FLAG) == RESET) {}
        SPI_I2S_TransmitData(NV3029_SPI, hi);
        while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_TE_FLAG) == RESET) {}
        SPI_I2S_TransmitData(NV3029_SPI, lo);
    }
    while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_TE_FLAG) == RESET) {}
    while (SPI_I2S_GetStatus(NV3029_SPI, SPI_I2S_BUSY_FLAG) == SET) {}
}

static void tdr_draw_vline_fast(uint8_t x, uint8_t y0, uint8_t y1, uint16_t color)
{
    if (y0 > y1) {
        return;
    }
    LCD_SetWindow(x, y0, x, y1);
    tdr_spi1_fill_pixels(color, (uint16_t)(y1 - y0 + 1U));
}

static uint8_t tdr_adc_to_y(uint16_t adc_val)
{
    if (adc_val > 4095U) adc_val = 4095U;
    uint32_t span = (uint32_t)(TDR_GRAPH_H - 1U);
    uint32_t dy   = ((uint32_t)adc_val * span + 2047UL) / 4095UL;
    return (uint8_t)(TDR_GRAPH_Y_BOT - dy);
}

static uint32_t tdr_current_max_dist_m(void)
{
    const TdrRangeCfg_t *rcfg = &k_tdr_ranges[s_range_idx];
    uint32_t post_pts   = (uint32_t)(rcfg->num_pts - TDR_PRE_LAUNCH_BINS);
    uint32_t dt_ticks_q4 = (post_pts * (uint32_t)rcfg->step_ticks) << 4;
    uint32_t dm         = tdr_ticks_q4_to_dm(dt_ticks_q4, k_tdr_vfs[s_vf_idx].vf_pct);
    return (dm + 5UL) / 10UL;
}

static uint16_t tdr_bg_pixel_color(uint8_t x, uint8_t y, uint8_t flt_x, TdrFaultType_t flt_type)
{
    if ((flt_x < NV3029_WIDTH) && (x == flt_x) && (((y - TDR_GRAPH_Y_TOP) & 3U) < 2U)) {
        return (flt_type == TDR_FAULT_SHORT) ? COLOR_RED : COLOR_YELLOW;
    }
    if ((y == s_ref50_y) && ((x & 3U) == 0U)) {
        return COLOR_DARKCYAN;
    }
    if ((x == 32U || x == 64U || x == 96U) && (((y - TDR_GRAPH_Y_TOP) & 3U) == 0U)) {
        return COLOR_DARKGREY;
    }
    return COLOR_BLACK;
}

static void tdr_draw_grid_full(void)
{
    LCD_FillRect(0U, TDR_MARKER_Y, NV3029_WIDTH, (uint8_t)(TDR_GRAPH_H + 3U), COLOR_BLACK);

    spi1_config(false);
    LCD_cs_low();
    for (uint8_t y = TDR_GRAPH_Y_TOP; y <= TDR_GRAPH_Y_BOT; y++) {
        if (((y - TDR_GRAPH_Y_TOP) & 3U) == 0U) {
            tdr_draw_vline_fast(32U, y, y, COLOR_DARKGREY);
            tdr_draw_vline_fast(64U, y, y, COLOR_DARKGREY);
            tdr_draw_vline_fast(96U, y, y, COLOR_DARKGREY);
        }
    }
    for (uint8_t x = 0U; x < NV3029_WIDTH; x = (uint8_t)(x + 4U)) {
        tdr_draw_vline_fast(x, s_ref50_y, s_ref50_y, COLOR_DARKCYAN);
    }
    LCD_cs_high();
}

static void tdr_erase_col(uint8_t x, uint8_t y0, uint8_t y1, uint8_t flt_x, TdrFaultType_t flt_type)
{
    if (y0 > y1 || y0 < TDR_GRAPH_Y_TOP || y1 > TDR_GRAPH_Y_BOT) {
        return;
    }
    tdr_draw_vline_fast(x, y0, y1, COLOR_BLACK);

    /* Restore grid, 50% reference line, or vertical dashed fault line */
    if (x == 32U || x == 64U || x == 96U || x == flt_x) {
        for (uint8_t y = y0; y <= y1; y++) {
            uint16_t c = tdr_bg_pixel_color(x, y, flt_x, flt_type);
            if (c != COLOR_BLACK) {
                tdr_draw_vline_fast(x, y, y, c);
            }
        }
    } else if (((x & 3U) == 0U) && (y0 <= s_ref50_y) && (y1 >= s_ref50_y)) {
        tdr_draw_vline_fast(x, s_ref50_y, s_ref50_y, COLOR_DARKCYAN);
    }
}

static void tdr_draw_header(void)
{
    char left[14];
    char right[12];
    uint32_t max_m = tdr_current_max_dist_m();

    LCD_FillRect(0U, TDR_HDR_Y, NV3029_WIDTH, TDR_HDR_H, COLOR_NAVY);

    snprintf(left, sizeof(left), "TDR %um", (unsigned int)max_m);
    LCD_draw_string(2U, 1U, left, COLOR_CYAN, COLOR_NAVY, 1U);

    snprintf(right, sizeof(right), "%s %s",
             (s_hw_mode == TDR_MODE_COIL) ? "COIL" : "PA4 ",
             k_tdr_vfs[s_vf_idx].lbl);
    LCD_draw_string(68U, 1U, right,
                    (s_hw_mode == TDR_MODE_COIL) ? COLOR_GREEN : COLOR_YELLOW,
                    COLOR_NAVY, 1U);

    if (s_zeroed && (s_zero_range_idx == s_range_idx) && (s_zero_hw_mode == s_hw_mode)) {
        LCD_draw_string(120U, 1U, "Z", COLOR_CYAN, COLOR_NAVY, 1U);
    }
}

static void tdr_draw_status_line(const TdrResult_t *res)
{
    char line[28];
    uint16_t color = COLOR_CYAN;

    if (s_zero_banner_ms != 0U) {
        if ((Button_GetTicks() - s_zero_banner_ms) < 1200U) {
            LCD_draw_string(2U, TDR_STATUS_Y + 1U, "ZEROED! (t0 LOCKED)  ", COLOR_GREEN, COLOR_BLACK, 1U);
            return;
        }
        s_zero_banner_ms = 0U;
    }

    if (!res || (res->fault_type == TDR_FAULT_MATCHED)) {
        snprintf(line, sizeof(line), "MATCHED / NO FLT     ");
        color = COLOR_CYAN;
    } else {
        const char *tag = (res->fault_type == TDR_FAULT_OPEN) ? "OPEN" : "SHRT";
        color = (res->fault_type == TDR_FAULT_OPEN) ? COLOR_YELLOW : COLOR_RED;
        snprintf(line, sizeof(line), "%s %3u.%um %4uft    ",
                 tag,
                 (unsigned int)(res->dist_dm / 10UL),
                 (unsigned int)(res->dist_dm % 10UL),
                 (unsigned int)res->dist_ft);
    }

    line[21] = '\0';
    LCD_draw_string(2U, TDR_STATUS_Y + 1U, line, color, COLOR_BLACK, 1U);
}

static void tdr_draw_axis_and_footer(void)
{
    uint32_t max_m = tdr_current_max_dist_m();
    uint32_t mid_m = max_m / 2UL;
    char mid_lbl[10], max_lbl[10];

    snprintf(mid_lbl, sizeof(mid_lbl), "%um", (unsigned int)mid_m);
    snprintf(max_lbl, sizeof(max_lbl), "%um", (unsigned int)max_m);

    LCD_FillRect(0U, TDR_BORDER_TOP_Y, NV3029_WIDTH, 1U, COLOR_DARKGREY);
    LCD_FillRect(0U, TDR_AXIS_LINE_Y,  NV3029_WIDTH, 1U, COLOR_LIGHTGREY);

    LCD_FillRect(0U, (uint8_t)(TDR_AXIS_LINE_Y + 1U), NV3029_WIDTH, 11U, COLOR_BLACK);
    LCD_FillRect(0U,   (uint8_t)(TDR_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_LIGHTGREY);
    LCD_FillRect(32U,  (uint8_t)(TDR_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_DARKGREY);
    LCD_FillRect(64U,  (uint8_t)(TDR_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_LIGHTGREY);
    LCD_FillRect(96U,  (uint8_t)(TDR_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_DARKGREY);
    LCD_FillRect(127U, (uint8_t)(TDR_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_LIGHTGREY);

    LCD_draw_string(0U, TDR_AXIS_TXT_Y, "0", COLOR_LIGHTGREY, COLOR_BLACK, 1U);

    uint16_t mid_px = (uint16_t)(strlen(mid_lbl) * 6U);
    uint16_t mid_x  = (mid_px < 128U) ? (uint16_t)(64U - (mid_px / 2U)) : 44U;
    LCD_draw_string(mid_x, TDR_AXIS_TXT_Y, mid_lbl, COLOR_LIGHTGREY, COLOR_BLACK, 1U);

    uint16_t max_px = (uint16_t)(strlen(max_lbl) * 6U);
    uint16_t max_x  = (max_px < 128U) ? (uint16_t)(128U - max_px) : 96U;
    LCD_draw_string(max_x, TDR_AXIS_TXT_Y, max_lbl, COLOR_LIGHTGREY, COLOR_BLACK, 1U);

    LCD_FillRect(0U, TDR_FOOTER_LINE_Y, NV3029_WIDTH, 1U, COLOR_DARKGREY);
    LCD_draw_string(4U, TDR_FOOTER_TXT_Y, "1:Rng 2:VF 3:Ex L:Zr", COLOR_DARKGREY, COLOR_BLACK, 1U);
}

static void tdr_update_markers(uint8_t t0_x, uint8_t flt_x, TdrFaultType_t flt_type)
{
    if ((s_prev_t0_x == t0_x) && (s_prev_flt_x == flt_x)) {
        return;
    }

    spi1_config(false);
    LCD_cs_low();

    /* Erase previous vertical dashed fault line if fault position moved */
    if ((s_prev_flt_x < NV3029_WIDTH) && (s_prev_flt_x != flt_x)) {
        uint8_t ox = s_prev_flt_x;
        for (uint8_t y = TDR_GRAPH_Y_TOP; y <= TDR_GRAPH_Y_BOT; y++) {
            uint16_t c = tdr_bg_pixel_color(ox, y, 0xFFU, TDR_FAULT_MATCHED);
            tdr_draw_vline_fast(ox, y, y, c);
        }
    }

    /* Clear 3 px marker strip (y = 21..23) cleanly */
    LCD_SetWindow(0U, TDR_MARKER_Y, NV3029_WIDTH - 1U, (uint8_t)(TDR_MARKER_Y + 2U));
    tdr_spi1_fill_pixels(COLOR_BLACK, (uint16_t)(NV3029_WIDTH * 3U));

    /* Draw small cyan t0 launch tick */
    if (t0_x < NV3029_WIDTH) {
        tdr_draw_vline_fast(t0_x, TDR_MARKER_Y, (uint8_t)(TDR_MARKER_Y + 2U), COLOR_CYAN);
    }

    /* Draw bright fault caret + vertical dashed marker line */
    if ((flt_x < NV3029_WIDTH) && (flt_type != TDR_FAULT_MATCHED)) {
        uint16_t mc = (flt_type == TDR_FAULT_SHORT) ? COLOR_RED : COLOR_YELLOW;
        uint8_t x0  = (flt_x > 0U) ? (uint8_t)(flt_x - 1U) : 0U;
        uint8_t x1  = (flt_x < 127U) ? (uint8_t)(flt_x + 1U) : 127U;
        LCD_SetWindow(x0, TDR_MARKER_Y, x1, TDR_MARKER_Y);
        tdr_spi1_fill_pixels(mc, (uint16_t)(x1 - x0 + 1U));
        tdr_draw_vline_fast(flt_x, (uint8_t)(TDR_MARKER_Y + 1U), (uint8_t)(TDR_MARKER_Y + 2U), mc);

        for (uint8_t y = TDR_GRAPH_Y_TOP; y <= TDR_GRAPH_Y_BOT; y++) {
            if (((y - TDR_GRAPH_Y_TOP) & 3U) < 2U) {
                tdr_draw_vline_fast(flt_x, y, y, mc);
            }
        }
    }

    LCD_cs_high();

    s_prev_t0_x  = t0_x;
    s_prev_flt_x = flt_x;
}

static void tdr_clear_trace_display(void)
{
    memset(tdr_buf_prev_y0(), 0xFF, NV3029_WIDTH);
    memset(tdr_buf_prev_y1(), 0xFF, NV3029_WIDTH);
    s_prev_t0_x  = 0xFFU;
    s_prev_flt_x = 0xFFU;
    tdr_draw_grid_full();
}

/* ============================================================================
 * Public Control & Frame Loop
 * ============================================================================ */

void TDR_Enter(void)
{
    if (s_active) {
        return;
    }

    Settings_ApplyOutputsOff();

    s_active         = true;
    s_hw_ready       = false;
    s_zero_banner_ms = 0U;
    s_last_txt_ms    = 0U;
    s_ref50_y        = TDR_REF50_Y_DEFAULT;

    memset(tdr_buf_trace(),    0, TDR_TRACE_MAX_PTS * sizeof(uint16_t));
    memset(tdr_buf_baseline(), 0, TDR_TRACE_MAX_PTS * sizeof(uint16_t));

    tdr_hw_configure();

    LCD_fill_screen(COLOR_BLACK);
    tdr_draw_header();
    tdr_draw_status_line(NULL);
    tdr_clear_trace_display();
    tdr_draw_axis_and_footer();

    SleepWake_ResetTimer();
}

void TDR_Exit(void)
{
    if (!s_active) {
        return;
    }

    tdr_hw_stop_pulses();
    tdr_adc_restore_sw_trig();

    /* Restore PA4 to OUTPUT_PP LOW and restore dual MOSFET PWM (both OFF) */
    GPIO_InitType gpio_init;
    GPIO_InitStruct(&gpio_init);
    gpio_init.Pin       = GPIO_PIN_4;
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    GPIO_InitPeripheral(GPIOA, &gpio_init);
    GPIO_ResetBits(GPIOA, GPIO_PIN_4);

    MosfetPWM_Init();
    Settings_ApplyOutputsOff();

    s_active = false;

    LCD_fill_screen(COLOR_BLACK);
    SleepWake_ResetTimer();
}

bool TDR_IsActive(void)
{
    return s_active;
}

void TDR_NextRange(void)
{
    if (!s_active) {
        return;
    }
    s_range_idx   = (uint8_t)((s_range_idx + 1U) % TDR_RANGE_COUNT);
    s_last_txt_ms = 0U;
    tdr_draw_header();
    tdr_clear_trace_display();
    tdr_draw_axis_and_footer();
    SleepWake_ResetTimer();
}

void TDR_NextVF(void)
{
    if (!s_active) {
        return;
    }
    s_vf_idx      = (uint8_t)((s_vf_idx + 1U) % TDR_VF_COUNT);
    s_last_txt_ms = 0U;
    tdr_draw_header();
    tdr_draw_axis_and_footer();
    SleepWake_ResetTimer();
}

void TDR_ToggleHwMode(void)
{
    if (!s_active) {
        return;
    }
    tdr_hw_stop_pulses();
    s_hw_mode     = (s_hw_mode == TDR_MODE_COIL) ? TDR_MODE_FAST : TDR_MODE_COIL;
    s_last_txt_ms = 0U;
    tdr_hw_configure();
    tdr_draw_header();
    tdr_clear_trace_display();
    SleepWake_ResetTimer();
}

void TDR_ZeroCalibrate(void)
{
    if (!s_active) {
        return;
    }

    uint16_t *trace    = tdr_buf_trace();
    uint16_t *baseline = tdr_buf_baseline();
    const TdrRangeCfg_t *rcfg = &k_tdr_ranges[s_range_idx];

    /* Capture fresh open-lead trace and store as baseline[] (never abort during cal) */
    (void)tdr_capture_trace(trace, false);
    memcpy(baseline, trace, (size_t)rcfg->num_pts * sizeof(uint16_t));

    /* Estimate exact open-lead t0 and full-scale V_open */
    TdrResult_t cal_res;
    tdr_analyze_trace(baseline, rcfg->num_pts, rcfg->step_ticks,
                      k_tdr_vfs[s_vf_idx].vf_pct,
                      false, 0U, 0U, &cal_res);

    uint16_t v_open = cal_res.v_plat;
    for (uint8_t i = (uint8_t)(TDR_PRE_LAUNCH_BINS + 2U); i < rcfg->num_pts; i++) {
        if (baseline[i] > v_open) {
            v_open = baseline[i];
        }
    }

    s_zeroed         = true;
    s_zero_range_idx = s_range_idx;
    s_zero_hw_mode   = s_hw_mode;
    s_zero_t0_q4     = cal_res.t0_q4;
    s_zero_v_open    = v_open;
    s_ref50_y        = tdr_adc_to_y((uint16_t)(((uint32_t)cal_res.v_low + (uint32_t)v_open) >> 1));
    s_zero_banner_ms = Button_GetTicks();
    if (s_zero_banner_ms == 0U) {
        s_zero_banner_ms = 1U;
    }

    tdr_draw_header();
    tdr_draw_status_line(NULL);
    tdr_clear_trace_display();
    SleepWake_ResetTimer();
}

void TDR_PrepareForTelemetry(void)
{
    if (!s_active) {
        return;
    }
    tdr_hw_stop_pulses();
    tdr_adc_restore_sw_trig();
}

void TDR_Update(void)
{
    if (!s_active) {
        return;
    }

    uint16_t *trace   = tdr_buf_trace();
    uint8_t  *prev_y0 = tdr_buf_prev_y0();
    uint8_t  *prev_y1 = tdr_buf_prev_y1();
    const TdrRangeCfg_t *rcfg = &k_tdr_ranges[s_range_idx];

    /* 1. Acquire averaged ETS trace (aborts immediately on button input) */
    if (!tdr_capture_trace(trace, true)) {
        return;
    }

    /* 2. Analyze launch t0, fault type (OPEN/SHRT/MTCH), and distance */
    bool use_cal = s_zeroed && (s_zero_range_idx == s_range_idx) && (s_zero_hw_mode == s_hw_mode);
    TdrResult_t res;
    tdr_analyze_trace(trace, rcfg->num_pts, rcfg->step_ticks,
                      k_tdr_vfs[s_vf_idx].vf_pct,
                      use_cal, s_zero_t0_q4, s_zero_v_open, &res);

    /* Convert Q4 point indices to horizontal TFT pixels [0..127] */
    uint16_t t0_pt  = (uint16_t)((res.t0_q4 + 8U) >> 4);
    uint16_t flt_pt = (uint16_t)((res.fault_q4 + 8U) >> 4);
    uint8_t  t0_x   = (uint8_t)((t0_pt * rcfg->px_per_pt < NV3029_WIDTH)
                              ? (t0_pt * rcfg->px_per_pt) : (NV3029_WIDTH - 1U));
    uint8_t  flt_x  = (res.fault_type != TDR_FAULT_MATCHED)
                    ? (uint8_t)((flt_pt * rcfg->px_per_pt < NV3029_WIDTH)
                              ? (flt_pt * rcfg->px_per_pt) : (NV3029_WIDTH - 1U))
                    : 0xFFU;

    /* 3. Update t0 tick and fault marker */
    tdr_update_markers(t0_x, flt_x, res.fault_type);

    /* 4. Differential column-by-column connected trace rendering */
    uint16_t trace_color = (res.fault_type == TDR_FAULT_SHORT) ? COLOR_ORANGE : COLOR_GREEN;
    uint8_t  prev_sample_y = tdr_adc_to_y(trace[0]);

    spi1_config(false);
    LCD_cs_low();

    for (uint8_t i = 0U; i < rcfg->num_pts; i++) {
        uint8_t cur_y = tdr_adc_to_y(trace[i]);
        uint8_t ny0   = (cur_y < prev_sample_y) ? cur_y : prev_sample_y;
        uint8_t ny1   = (cur_y > prev_sample_y) ? cur_y : prev_sample_y;
        prev_sample_y = cur_y;

        for (uint8_t sub = 0U; sub < rcfg->px_per_pt; sub++) {
            uint8_t x = (uint8_t)(i * rcfg->px_per_pt + sub);
            if (x >= NV3029_WIDTH) break;

            uint8_t seg_y0 = (sub == 0U) ? ny0 : cur_y;
            uint8_t seg_y1 = (sub == 0U) ? ny1 : cur_y;
            uint8_t oy0    = prev_y0[x];
            uint8_t oy1    = prev_y1[x];

            if ((oy0 != seg_y0) || (oy1 != seg_y1)) {
                if (oy0 != 0xFFU) {
                    tdr_erase_col(x, oy0, oy1, flt_x, res.fault_type);
                }
                tdr_draw_vline_fast(x, seg_y0, seg_y1, trace_color);
                prev_y0[x] = seg_y0;
                prev_y1[x] = seg_y1;
            }
        }
    }

    LCD_cs_high();

    /* 5. Update status readout (~150 ms throttle) */
    uint32_t now_ms = Button_GetTicks();
    if ((s_last_txt_ms == 0U) || ((now_ms - s_last_txt_ms) >= 150U) || (s_zero_banner_ms != 0U)) {
        s_last_txt_ms = now_ms;
        tdr_draw_status_line(&res);
    }
}
