/**
 * @file oscilloscope.c
 * @brief Standalone Single-Channel Digital Storage Oscilloscope for N32G031K8 (XD0011)
 *
 * Memory Design (8 KB SRAM budget):
 *   Reuses the existing 1024-byte global `buffer[BUFFER_SIZE]` (idle whenever
 *   SPI Flash streaming / Gallery / FFT / TDR is inactive):
 *     - buffer[0..511]   : uint16_t samples[256] (raw 12-bit timed capture)
 *     - buffer[512..639] : uint8_t  prev_y0[128] (previous column segment top y)
 *     - buffer[640..767] : uint8_t  prev_y1[128] (previous column segment bot y)
 *   Total static module state: ~28 bytes SRAM.
 */

#include "oscilloscope.h"
#include "main.h"
#include "nv3029.h"
#include "mosfet_pwm.h"
#include "settings.h"
#include "button.h"
#include "sleep_wake.h"
#include "iwdg.h"
#include "voltage_monitor.h"
#include "n32g031.h"
#include "n32g031_adc.h"
#include "n32g031_gpio.h"
#include "n32g031_rcc.h"
#include "n32g031_tim.h"
#include "n32g031_spi.h"
#include "n32g031_exti.h"
#include <stdio.h>
#include <string.h>

/* ============================================================================
 * Analog Input Pin Descriptor Table (matches XD0011 hardware audit)
 * ============================================================================ */

typedef struct {
    GPIO_Module *port;
    uint16_t     pin_mask;
    uint8_t      adc_ch;
    uint8_t      div_mult;  /* 1 = direct 0..VDD, 2 = onboard 1:1 divider */
    const char  *name;
} ScopePinDesc_t;

#define SCOPE_PIN_COUNT         6U

static const ScopePinDesc_t k_scope_pins[SCOPE_PIN_COUNT] = {
    { GPIOA, GPIO_PIN_0, ADC_CH_0,  1U, "PA0" },
    { GPIOA, GPIO_PIN_1, ADC_CH_1,  2U, "PA1" },
    { GPIOA, GPIO_PIN_2, ADC_CH_2,  2U, "PA2" },
    { GPIOA, GPIO_PIN_3, ADC_CH_3,  1U, "PA3" },
    { GPIOA, GPIO_PIN_4, ADC_CH_4,  1U, "PA4" },
    { GPIOB, GPIO_PIN_2, ADC_CH_10, 2U, "PB2" }
};

/* ============================================================================
 * Display Geometry (128 x 160 TFT — strict non-overlapping zones)
 * ============================================================================ */

#define SCOPE_HDR_Y             0U
#define SCOPE_HDR_H             10U
#define SCOPE_MEAS_Y            10U     /* y = 10..19: Vpp & Freq readout      */
#define SCOPE_BORDER_TOP_Y      20U
#define SCOPE_GRAPH_Y_TOP       21U     /* Waveform plot area top              */
#define SCOPE_GRAPH_Y_BOT       136U    /* Waveform plot area bottom (incl.)   */
#define SCOPE_GRAPH_H           116U    /* 136 - 21 + 1                        */
#define SCOPE_GRID_Y_MID        79U     /* Center horizontal graticule line    */
#define SCOPE_GRID_Y_Q1         50U     /* Upper quarter graticule line        */
#define SCOPE_GRID_Y_Q3         108U    /* Lower quarter graticule line        */
#define SCOPE_AXIS_LINE_Y       137U
#define SCOPE_AXIS_TXT_Y        139U    /* y = 139..146: time axis labels      */
#define SCOPE_FOOTER_LINE_Y     149U
#define SCOPE_FOOTER_TXT_Y      151U    /* y = 151..158: control hints         */

#define SCOPE_ADC_SWSTRRCH_MSK  (1UL << 22)
#define SCOPE_TIM1_EVTGEN       (*(volatile uint16_t *)((uintptr_t)TIM1 + 0x14UL))
#define SCOPE_TIM1_REPCNT       (*(volatile uint16_t *)((uintptr_t)TIM1 + 0x30UL))
#define SCOPE_DEFAULT_RANGE     3U      /* 800us/div (Fs=40 kSPS, 3.2ms span)  */

/* Minimum peak-to-peak ADC excursion (~35 mV) to lock trigger & measure Freq */
#define SCOPE_TRIG_MIN_PP       48U

/* ============================================================================
 * Calibrated Timebase Table (Exact Integer Divisors of 48 MHz SYSCLK)
 * 4 horizontal divisions = 128 px (32 px / div)
 * ============================================================================ */

typedef struct {
    const char *div_lbl;        /* Header label (<= 6 chars), e.g. "800us" */
    const char *mid_lbl;        /* Bottom axis mid label (2 div)           */
    const char *max_lbl;        /* Bottom axis full span label (4 div)     */
    uint32_t    fs_hz;          /* Exact sample rate (Hz)                  */
    uint16_t    tim1_psc;       /* TIM1 prescaler                          */
    uint16_t    tim1_arr;       /* TIM1 ARR: 48e6 / ((PSC+1)*(ARR+1)) = Fs */
    uint32_t    adc_hclk_div;   /* RCC_ADCHCLK_DIVx (<= 16 MHz)            */
    uint8_t     adc_samp_time;  /* ADC_SAMP_TIME_xCYCLES5                  */
} ScopeRangeCfg_t;

static const ScopeRangeCfg_t k_scope_ranges[SCOPE_RANGE_COUNT] = {
    /* div_lbl   mid      max      Fs (Hz)    PSC   ARR     ADCHCLK           Sample Time */
    { " 80us", "160us", "320us",  400000UL,   0U,   119U, RCC_ADCHCLK_DIV3, ADC_SAMP_TIME_6CYCLES5   },
    { "160us", "320us", "640us",  200000UL,   0U,   239U, RCC_ADCHCLK_DIV3, ADC_SAMP_TIME_14CYCLES5  },
    { "320us", "640us", "1.28m",  100000UL,   0U,   479U, RCC_ADCHCLK_DIV3, ADC_SAMP_TIME_29CYCLES5  },
    { "800us", "1.6ms", "3.2ms",   40000UL,   0U,  1199U, RCC_ADCHCLK_DIV4, ADC_SAMP_TIME_42CYCLES5  },
    { "1.6ms", "3.2ms", "6.4ms",   20000UL,   0U,  2399U, RCC_ADCHCLK_DIV4, ADC_SAMP_TIME_56CYCLES5  },
    { "3.2ms", "6.4ms", "12.8m",   10000UL,   0U,  4799U, RCC_ADCHCLK_DIV6, ADC_SAMP_TIME_88CYCLES5  },
    { "6.4ms", "12.8m", "25.6m",    5000UL,   0U,  9599U, RCC_ADCHCLK_DIV6, ADC_SAMP_TIME_120CYCLES5 },
    { " 16ms", "32ms",  "64ms",     2000UL,   0U, 23999U, RCC_ADCHCLK_DIV6, ADC_SAMP_TIME_120CYCLES5 }
};

/* ============================================================================
 * Shared Buffer Overlay (Zero Extra Buffer SRAM)
 * ============================================================================ */

static uint16_t *scope_buf_samples(void) { return (uint16_t *)(void *)(buffer + 0U);   }
static uint8_t  *scope_buf_prev_y0(void) { return (uint8_t  *)(buffer + 512U);         }
static uint8_t  *scope_buf_prev_y1(void) { return (uint8_t  *)(buffer + 640U);         }

/* ============================================================================
 * Module State (~28 bytes SRAM)
 * ============================================================================ */

static bool            s_active        = false;
static bool            s_hold          = false;
static bool            s_last_trig     = false;
static uint8_t         s_range_idx     = SCOPE_DEFAULT_RANGE;
static uint8_t         s_pin_idx       = (uint8_t)SCOPE_DEFAULT_PIN;
static ScopeTrigEdge_t s_trig_edge     = SCOPE_TRIG_RISING;
static uint8_t         s_prev_trig_y   = 0xFFU;
static uint32_t        s_last_txt_ms   = 0U;

/* ============================================================================
 * Pure Integer Trigger, Measurement & Scaling Engine (Host-Testable)
 * ============================================================================ */

static uint8_t scope_adc_to_y(uint16_t adc_val)
{
    if (adc_val > 4095U) {
        adc_val = 4095U;
    }
    /* Map 0 -> SCOPE_GRAPH_Y_BOT (136), 4095 -> SCOPE_GRAPH_Y_TOP (21) */
    uint32_t span = (uint32_t)(SCOPE_GRAPH_H - 1U);
    uint32_t dy   = ((uint32_t)adc_val * span + 2047UL) / 4095UL;
    return (uint8_t)(SCOPE_GRAPH_Y_BOT - dy);
}

/**
 * @brief Analyze a 256-sample capture: compute min/max, auto-midpoint trigger,
 *        rising/falling edge alignment, Vpp (mV), and period-averaged frequency (Hz).
 */
static void scope_analyze_capture(const uint16_t *samples, uint16_t count,
                                  uint32_t fs_hz, uint16_t vdd_mv, uint8_t div_mult,
                                  ScopeTrigEdge_t edge, ScopeMetrics_t *out)
{
    uint16_t vmin = 4095U;
    uint16_t vmax = 0U;

    for (uint16_t i = 0U; i < count; i++) {
        uint16_t v = samples[i] & 0x0FFFU;
        if (v < vmin) vmin = v;
        if (v > vmax) vmax = v;
    }

    uint16_t vpp_adc = (vmax >= vmin) ? (uint16_t)(vmax - vmin) : 0U;
    uint16_t mid     = (uint16_t)(((uint32_t)vmin + (uint32_t)vmax) >> 1);
    uint16_t hyst    = (uint16_t)(vpp_adc >> 3); /* 12.5% hysteresis band */
    if (hyst < 16U) {
        hyst = 16U;
    }

    out->raw_min    = vmin;
    out->raw_max    = vmax;
    out->trig_level = mid;
    out->trig_idx   = 0U;
    out->triggered  = false;
    out->freq_hz    = 0UL;

    if (vdd_mv == 0U) {
        vdd_mv = 3000U;
    }
    out->vpp_mv = (uint16_t)((((uint32_t)vpp_adc * (uint32_t)vdd_mv * (uint32_t)div_mult) + 2047UL) / 4095UL);

    if (vpp_adc < SCOPE_TRIG_MIN_PP) {
        return;
    }

    /* 1. Edge-triggered window search inside [0 .. count - SCOPE_VIEW_LEN] */
    uint16_t max_start = (count > SCOPE_VIEW_LEN) ? (uint16_t)(count - SCOPE_VIEW_LEN) : 0U;
    uint16_t lo_thr    = (mid > hyst) ? (uint16_t)(mid - hyst) : 0U;
    uint16_t hi_thr    = (mid + hyst < 4095U) ? (uint16_t)(mid + hyst) : 4095U;

    bool armed = false;
    for (uint16_t i = 0U; i <= max_start; i++) {
        uint16_t v = samples[i] & 0x0FFFU;
        if (edge == SCOPE_TRIG_RISING) {
            if (!armed) {
                if (v <= lo_thr) armed = true;
            } else if (v >= mid) {
                out->trig_idx  = (uint8_t)i;
                out->triggered = true;
                break;
            }
        } else {
            if (!armed) {
                if (v >= hi_thr) armed = true;
            } else if (v <= mid) {
                out->trig_idx  = (uint8_t)i;
                out->triggered = true;
                break;
            }
        }
    }

    /* 2. Frequency estimation across all same-slope midpoint crossings with
     *    Q4 linear sub-sample interpolation at first and last crossing. */
    uint32_t first_x_q4 = 0UL;
    uint32_t last_x_q4  = 0UL;
    uint16_t cross_cnt  = 0U;
    bool     state_hi   = ((samples[0] & 0x0FFFU) >= mid);

    for (uint16_t i = 1U; i < count; i++) {
        uint16_t v0 = samples[i - 1U] & 0x0FFFU;
        uint16_t v1 = samples[i] & 0x0FFFU;

        if (!state_hi && (v1 >= hi_thr)) {
            state_hi = true;
            /* Locate exact rising crossing of mid near i */
            uint16_t k = i;
            while ((k > 1U) && ((samples[k - 1U] & 0x0FFFU) >= mid)) {
                k--;
            }
            uint16_t a = samples[k - 1U] & 0x0FFFU;
            uint16_t b = samples[k] & 0x0FFFU;
            uint32_t frac_q4 = 0UL;
            if (b > a && mid >= a) {
                frac_q4 = (((uint32_t)(mid - a) << 4) + ((uint32_t)(b - a) >> 1)) / (uint32_t)(b - a);
                if (frac_q4 > 16UL) frac_q4 = 16UL;
            }
            uint32_t pos_q4 = ((uint32_t)(k - 1U) << 4) + frac_q4;
            if (cross_cnt == 0U) {
                first_x_q4 = pos_q4;
            }
            last_x_q4 = pos_q4;
            cross_cnt++;
        } else if (state_hi && (v1 <= lo_thr)) {
            state_hi = false;
        }
        (void)v0;
    }

    if ((cross_cnt >= 2U) && (last_x_q4 > first_x_q4)) {
        uint32_t periods = (uint32_t)(cross_cnt - 1U);
        uint32_t span_q4 = last_x_q4 - first_x_q4;
        /* freq = (periods * fs_hz * 16) / span_q4; avoid 32-bit overflow cleanly */
        if (fs_hz <= 400000UL && periods <= 128U) {
            /* Split factor 16 carefully: (periods * (fs_hz / 8)) * 128 / span_q4
             * Max numerator: 128 * 50000 * 128 = 819,200,000 < 2^31 */
            uint32_t num = periods * (fs_hz >> 3) * 128UL;
            out->freq_hz = (num + (span_q4 >> 1)) / span_q4;
        } else {
            out->freq_hz = (periods * fs_hz) / ((span_q4 + 8UL) >> 4);
        }
    }
}

static void scope_format_vpp(char *dst, size_t sz, uint16_t vpp_mv)
{
    if (vpp_mv >= 1000U) {
        uint16_t v100 = (uint16_t)((vpp_mv + 5U) / 10U);
        snprintf(dst, sz, "%u.%02uV", (unsigned int)(v100 / 100U), (unsigned int)(v100 % 100U));
    } else {
        snprintf(dst, sz, "%umV", (unsigned int)vpp_mv);
    }
}

static void scope_format_freq(char *dst, size_t sz, uint32_t freq_hz)
{
    if (freq_hz == 0UL) {
        snprintf(dst, sz, "---");
    } else if (freq_hz >= 100000UL) {
        uint32_t khz = (freq_hz + 500UL) / 1000UL;
        snprintf(dst, sz, "%ukHz", (unsigned int)khz);
    } else if (freq_hz >= 10000UL) {
        uint32_t khz10 = (freq_hz + 50UL) / 100UL;
        snprintf(dst, sz, "%u.%uk", (unsigned int)(khz10 / 10UL), (unsigned int)(khz10 % 10UL));
    } else if (freq_hz >= 1000UL) {
        uint32_t khz100 = (freq_hz + 5UL) / 10UL;
        snprintf(dst, sz, "%u.%02uk", (unsigned int)(khz100 / 100UL), (unsigned int)(khz100 % 100UL));
    } else {
        snprintf(dst, sz, "%uHz", (unsigned int)freq_hz);
    }
}

/* ============================================================================
 * Hardware Configuration: Safe Pin Switching, TIM1, & ADC
 * ============================================================================ */

static void scope_adc_discard(uint8_t ch, uint8_t samp_time, uint8_t count)
{
    ADC_ConfigRegularChannel(ADC, ch, 1U, samp_time);
    for (uint8_t d = 0U; d < count; d++) {
        uint32_t guard = 50000UL;
        ADC->STS = (~(uint32_t)ADC_FLAG_ENDC) & ADC_STS_RESERVE_MASK;
        ADC->CTRL2 |= SCOPE_ADC_SWSTRRCH_MSK;
        while (((ADC->STS & ADC_FLAG_ENDC) == 0UL) && --guard) {}
        (void)ADC->DAT;
        ADC->STS = (~(uint32_t)ADC_FLAG_ENDC) & ADC_STS_RESERVE_MASK;
    }
}

static void scope_pin_activate(uint8_t pin_id)
{
    if (pin_id >= SCOPE_PIN_COUNT) {
        pin_id = SCOPE_INPUT_PA0;
    }

    GPIO_InitType gpio_init;

    if (pin_id == SCOPE_INPUT_PA3) {
        EXTI->IMASK &= ~EXTI_LINE3;
        EXTI_ClrITPendBit(EXTI_LINE3);
    } else if (pin_id == SCOPE_INPUT_PA4) {
        /* Errata 4.1: drive PA4 LOW before switching from OUTPUT_PP to ANALOG */
        GPIO_ResetBits(GPIOA, GPIO_PIN_4);
    } else if (pin_id == SCOPE_INPUT_PB2) {
        GPIO_SetBits(GPIOA, GPIO_PIN_12);
    }

    GPIO_InitStruct(&gpio_init);
    gpio_init.Pin       = k_scope_pins[pin_id].pin_mask;
    gpio_init.GPIO_Mode = GPIO_MODE_ANALOG;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    GPIO_InitPeripheral(k_scope_pins[pin_id].port, &gpio_init);

    s_pin_idx = pin_id;
    scope_adc_discard(k_scope_pins[pin_id].adc_ch,
                      k_scope_ranges[s_range_idx].adc_samp_time, 2U);
}

static void scope_pin_deactivate(uint8_t pin_id)
{
    GPIO_InitType gpio_init;

    if (pin_id == SCOPE_INPUT_PA3) {
        GPIO_InitStruct(&gpio_init);
        gpio_init.Pin       = GPIO_PIN_3;
        gpio_init.GPIO_Mode = GPIO_MODE_INPUT;
        gpio_init.GPIO_Pull = GPIO_PULL_DOWN;
        GPIO_InitPeripheral(GPIOA, &gpio_init);
        EXTI_ClrITPendBit(EXTI_LINE3);
        EXTI->IMASK |= EXTI_LINE3;
    } else if (pin_id == SCOPE_INPUT_PA4) {
        GPIO_InitStruct(&gpio_init);
        gpio_init.Pin       = GPIO_PIN_4;
        gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
        gpio_init.GPIO_Pull = GPIO_NO_PULL;
        GPIO_InitPeripheral(GPIOA, &gpio_init);
        GPIO_ResetBits(GPIOA, GPIO_PIN_4);
    }
}

static void scope_capture_samples(uint16_t *dst)
{
    const ScopeRangeCfg_t *cfg = &k_scope_ranges[s_range_idx];
    uint8_t ch = k_scope_pins[s_pin_idx].adc_ch;

    ADC_ConfigClk(ADC_CTRL3_CKMOD_AHB, cfg->adc_hclk_div);
    scope_adc_discard(ch, cfg->adc_samp_time, 2U);

    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_TIM1, ENABLE);
    TIM_Enable(TIM1, DISABLE);
    TIM_EnableCtrlPwmOutputs(TIM1, DISABLE);
    TIM1->CTRL1       = 0U;
    TIM1->PSC         = cfg->tim1_psc;
    TIM1->AR          = cfg->tim1_arr;
    SCOPE_TIM1_REPCNT = 0U;
    TIM1->CNT         = 0U;
    SCOPE_TIM1_EVTGEN = 0x0001U;
    TIM1->STS         = (uint16_t)~TIM_FLAG_UPDATE;
    TIM_Enable(TIM1, ENABLE);

    uint32_t adc_trig = ADC->CTRL2 | SCOPE_ADC_SWSTRRCH_MSK;
    uint32_t clr_endc = (~(uint32_t)ADC_FLAG_ENDC) & ADC_STS_RESERVE_MASK;

    if (cfg->fs_hz <= 10000UL) {
        for (uint16_t i = 0U; i < SCOPE_CAPTURE_LEN; i++) {
            uint32_t guard = 200000UL;
            while (((TIM1->STS & TIM_FLAG_UPDATE) == 0U) && --guard) {}
            TIM1->STS = (uint16_t)~TIM_FLAG_UPDATE;

            ADC->CTRL2 = adc_trig;
            guard = 50000UL;
            while (((ADC->STS & ADC_FLAG_ENDC) == 0UL) && --guard) {}
            dst[i] = (uint16_t)(ADC->DAT & 0x0FFFU);
            ADC->STS = clr_endc;

            if ((i & 0x1FU) == 0x1FU) {
                Button_Update();
                if (IWDG_IsEnabled()) {
                    IWDG_Feed();
                }
            }
        }
    } else {
        bool mask_irq = (cfg->fs_hz >= 100000UL);
        if (mask_irq) {
            __disable_irq();
        }

        uint32_t guard = 50000UL;
        while (((TIM1->STS & TIM_FLAG_UPDATE) == 0U) && --guard) {}
        TIM1->STS  = (uint16_t)~TIM_FLAG_UPDATE;
        ADC->STS   = clr_endc;
        ADC->CTRL2 = adc_trig;

        for (uint16_t i = 0U; i < (SCOPE_CAPTURE_LEN - 1U); i++) {
            guard = 50000UL;
            while (((TIM1->STS & TIM_FLAG_UPDATE) == 0U) && --guard) {}
            TIM1->STS = (uint16_t)~TIM_FLAG_UPDATE;

            guard = 50000UL;
            while (((ADC->STS & ADC_FLAG_ENDC) == 0UL) && --guard) {}
            uint16_t raw = (uint16_t)(ADC->DAT & 0x0FFFU);
            ADC->STS   = clr_endc;
            ADC->CTRL2 = adc_trig;
            dst[i]     = raw;
        }

        guard = 50000UL;
        while (((ADC->STS & ADC_FLAG_ENDC) == 0UL) && --guard) {}
        dst[SCOPE_CAPTURE_LEN - 1U] = (uint16_t)(ADC->DAT & 0x0FFFU);
        ADC->STS = clr_endc;

        if (mask_irq) {
            __enable_irq();
        }
    }

    TIM_Enable(TIM1, DISABLE);
}

/* ============================================================================
 * Fast Flicker-Free Incremental TFT Rendering (Polled 8-bit SPI1)
 * ============================================================================ */

static void scope_spi1_fill_pixels(uint16_t color, uint16_t count)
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

static void scope_draw_vline_fast(uint8_t x, uint8_t y0, uint8_t y1, uint16_t color)
{
    if (y0 > y1) {
        return;
    }
    LCD_SetWindow(x, y0, x, y1);
    scope_spi1_fill_pixels(color, (uint16_t)(y1 - y0 + 1U));
}

static bool scope_is_grid_pixel(uint8_t x, uint8_t y)
{
    /* Vertical dotted division lines at x = 32, 64, 96 */
    if ((x == 32U || x == 64U || x == 96U) && (((y - SCOPE_GRAPH_Y_TOP) & 3U) == 0U)) {
        return true;
    }
    /* Horizontal dotted division lines at Q1, MID, Q3 */
    if ((y == SCOPE_GRID_Y_Q1 || y == SCOPE_GRID_Y_MID || y == SCOPE_GRID_Y_Q3) && ((x & 3U) == 0U)) {
        return true;
    }
    return false;
}

static void scope_draw_grid_full(void)
{
    LCD_FillRect(0U, SCOPE_GRAPH_Y_TOP, NV3029_WIDTH, SCOPE_GRAPH_H, COLOR_BLACK);

    spi1_config(false);
    LCD_cs_low();
    for (uint8_t y = SCOPE_GRAPH_Y_TOP; y <= SCOPE_GRAPH_Y_BOT; y++) {
        if (((y - SCOPE_GRAPH_Y_TOP) & 3U) == 0U) {
            scope_draw_vline_fast(32U, y, y, COLOR_DARKGREY);
            scope_draw_vline_fast(64U, y, y, COLOR_DARKGREY);
            scope_draw_vline_fast(96U, y, y, COLOR_DARKGREY);
        }
    }
    for (uint8_t x = 0U; x < NV3029_WIDTH; x = (uint8_t)(x + 4U)) {
        scope_draw_vline_fast(x, SCOPE_GRID_Y_Q1,  SCOPE_GRID_Y_Q1,  COLOR_DARKGREY);
        scope_draw_vline_fast(x, SCOPE_GRID_Y_MID, SCOPE_GRID_Y_MID, COLOR_DARKCYAN);
        scope_draw_vline_fast(x, SCOPE_GRID_Y_Q3,  SCOPE_GRID_Y_Q3,  COLOR_DARKGREY);
    }
    LCD_cs_high();
}

static void scope_erase_column_segment(uint8_t x, uint8_t y0, uint8_t y1)
{
    if (y0 > y1 || y0 < SCOPE_GRAPH_Y_TOP || y1 > SCOPE_GRAPH_Y_BOT) {
        return;
    }
    scope_draw_vline_fast(x, y0, y1, COLOR_BLACK);

    /* Restore any graticule dots inside [y0..y1] */
    if (x == 32U || x == 64U || x == 96U) {
        for (uint8_t y = y0; y <= y1; y++) {
            if (((y - SCOPE_GRAPH_Y_TOP) & 3U) == 0U) {
                uint16_t c = (y == SCOPE_GRID_Y_MID && ((x & 3U) == 0U)) ? COLOR_DARKCYAN : COLOR_DARKGREY;
                scope_draw_vline_fast(x, y, y, c);
            }
        }
    } else if ((x & 3U) == 0U) {
        if (y0 <= SCOPE_GRID_Y_Q1  && y1 >= SCOPE_GRID_Y_Q1)  scope_draw_vline_fast(x, SCOPE_GRID_Y_Q1,  SCOPE_GRID_Y_Q1,  COLOR_DARKGREY);
        if (y0 <= SCOPE_GRID_Y_MID && y1 >= SCOPE_GRID_Y_MID) scope_draw_vline_fast(x, SCOPE_GRID_Y_MID, SCOPE_GRID_Y_MID, COLOR_DARKCYAN);
        if (y0 <= SCOPE_GRID_Y_Q3  && y1 >= SCOPE_GRID_Y_Q3)  scope_draw_vline_fast(x, SCOPE_GRID_Y_Q3,  SCOPE_GRID_Y_Q3,  COLOR_DARKGREY);
    }
    (void)scope_is_grid_pixel;
}

static void scope_draw_header(void)
{
    char hdr[14];

    LCD_FillRect(0U, SCOPE_HDR_Y, NV3029_WIDTH, SCOPE_HDR_H, COLOR_NAVY);

    snprintf(hdr, sizeof(hdr), "OSC %s", k_scope_ranges[s_range_idx].div_lbl);
    LCD_draw_string(2U, 1U, hdr, COLOR_CYAN, COLOR_NAVY, 1U);

    LCD_draw_string(74U, 1U, k_scope_pins[s_pin_idx].name, COLOR_GREEN, COLOR_NAVY, 1U);

    if (s_hold) {
        LCD_draw_string(98U, 1U, "HOLD", COLOR_YELLOW, COLOR_NAVY, 1U);
    } else if (s_last_trig) {
        LCD_draw_string(98U, 1U, "TRG ", COLOR_GREEN, COLOR_NAVY, 1U);
    } else {
        LCD_draw_string(98U, 1U, "AUTO", COLOR_ORANGE, COLOR_NAVY, 1U);
    }
}

static void scope_draw_meas_bar(const ScopeMetrics_t *m)
{
    char vstr[8], fstr[10], line[28];
    scope_format_vpp(vstr, sizeof(vstr), m ? m->vpp_mv : 0U);
    scope_format_freq(fstr, sizeof(fstr), m ? m->freq_hz : 0UL);
    snprintf(line, sizeof(line), "Vpp:%-5s F:%-7s%c",
             vstr, fstr, (s_trig_edge == SCOPE_TRIG_RISING) ? '^' : 'v');
    line[21] = '\0';
    LCD_draw_string(2U, SCOPE_MEAS_Y + 1U, line, COLOR_WHITE, COLOR_BLACK, 1U);
}

static void scope_draw_axis_and_footer(void)
{
    const ScopeRangeCfg_t *cfg = &k_scope_ranges[s_range_idx];

    LCD_FillRect(0U, SCOPE_BORDER_TOP_Y, NV3029_WIDTH, 1U, COLOR_DARKGREY);
    LCD_FillRect(0U, SCOPE_AXIS_LINE_Y,  NV3029_WIDTH, 1U, COLOR_LIGHTGREY);

    LCD_FillRect(0U, (uint8_t)(SCOPE_AXIS_LINE_Y + 1U), NV3029_WIDTH, 11U, COLOR_BLACK);
    LCD_FillRect(0U,   (uint8_t)(SCOPE_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_LIGHTGREY);
    LCD_FillRect(32U,  (uint8_t)(SCOPE_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_DARKGREY);
    LCD_FillRect(64U,  (uint8_t)(SCOPE_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_LIGHTGREY);
    LCD_FillRect(96U,  (uint8_t)(SCOPE_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_DARKGREY);
    LCD_FillRect(127U, (uint8_t)(SCOPE_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_LIGHTGREY);

    LCD_draw_string(0U, SCOPE_AXIS_TXT_Y, "0", COLOR_LIGHTGREY, COLOR_BLACK, 1U);

    uint16_t mid_px = (uint16_t)(strlen(cfg->mid_lbl) * 6U);
    uint16_t mid_x  = (mid_px < 128U) ? (uint16_t)(64U - (mid_px / 2U)) : 40U;
    LCD_draw_string(mid_x, SCOPE_AXIS_TXT_Y, cfg->mid_lbl, COLOR_LIGHTGREY, COLOR_BLACK, 1U);

    uint16_t max_px = (uint16_t)(strlen(cfg->max_lbl) * 6U);
    uint16_t max_x  = (max_px < 128U) ? (uint16_t)(128U - max_px) : 96U;
    LCD_draw_string(max_x, SCOPE_AXIS_TXT_Y, cfg->max_lbl, COLOR_LIGHTGREY, COLOR_BLACK, 1U);

    LCD_FillRect(0U, SCOPE_FOOTER_LINE_Y, NV3029_WIDTH, 1U, COLOR_DARKGREY);
    LCD_draw_string(4U, SCOPE_FOOTER_TXT_Y, "1:Tb 2:Pin 3:Ex L:Hl", COLOR_DARKGREY, COLOR_BLACK, 1U);
}

static void scope_clear_trace_state(void)
{
    memset(scope_buf_prev_y0(), 0xFF, SCOPE_VIEW_LEN);
    memset(scope_buf_prev_y1(), 0xFF, SCOPE_VIEW_LEN);
    s_prev_trig_y = 0xFFU;
    scope_draw_grid_full();
}

/* ============================================================================
 * Public Control & Frame Loop
 * ============================================================================ */

void Oscilloscope_Enter(void)
{
    if (s_active) {
        return;
    }

    Settings_ApplyOutputsOff();

    /* Clamp PB8 (TV2 MOSFET) to GPIO OUTPUT_PP LOW while borrowing TIM1 */
    TIM_EnableCtrlPwmOutputs(TIM1, DISABLE);
    TIM_Enable(TIM1, DISABLE);
    GPIO_InitType gpio_init;
    GPIO_InitStruct(&gpio_init);
    gpio_init.Pin       = GPIO_PIN_8;
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    GPIO_InitPeripheral(GPIOB, &gpio_init);
    GPIO_ResetBits(GPIOB, GPIO_PIN_8);

    s_active      = true;
    s_hold        = false;
    s_last_trig   = false;
    s_last_txt_ms = 0U;

    scope_pin_activate(s_pin_idx);

    LCD_fill_screen(COLOR_BLACK);
    scope_draw_header();
    scope_draw_meas_bar(NULL);
    scope_clear_trace_state();
    scope_draw_axis_and_footer();

    SleepWake_ResetTimer();
}

void Oscilloscope_Exit(void)
{
    if (!s_active) {
        return;
    }

    TIM_Enable(TIM1, DISABLE);
    MosfetPWM_Init();
    scope_pin_deactivate(s_pin_idx);
    ADC_ConfigClk(ADC_CTRL3_CKMOD_AHB, RCC_ADCHCLK_DIV6);

    s_active = false;
    s_hold   = false;

    LCD_fill_screen(COLOR_BLACK);
    SleepWake_ResetTimer();
}

bool Oscilloscope_IsActive(void)
{
    return s_active;
}

void Oscilloscope_NextTimebase(void)
{
    if (!s_active) {
        return;
    }
    s_range_idx   = (uint8_t)((s_range_idx + 1U) % SCOPE_RANGE_COUNT);
    s_hold        = false;
    s_last_txt_ms = 0U;
    scope_draw_header();
    scope_clear_trace_state();
    scope_draw_axis_and_footer();
    SleepWake_ResetTimer();
}

void Oscilloscope_NextPin(void)
{
    if (!s_active) {
        return;
    }
    scope_pin_deactivate(s_pin_idx);
    uint8_t next_pin = (uint8_t)((s_pin_idx + 1U) % SCOPE_PIN_COUNT);
    scope_pin_activate(next_pin);
    s_hold        = false;
    s_last_txt_ms = 0U;
    scope_draw_header();
    scope_clear_trace_state();
    SleepWake_ResetTimer();
}

void Oscilloscope_ToggleTrigEdge(void)
{
    if (!s_active) {
        return;
    }
    s_trig_edge   = (s_trig_edge == SCOPE_TRIG_RISING) ? SCOPE_TRIG_FALLING : SCOPE_TRIG_RISING;
    s_last_txt_ms = 0U;
    SleepWake_ResetTimer();
}

void Oscilloscope_ToggleHold(void)
{
    if (!s_active) {
        return;
    }
    s_hold = !s_hold;
    scope_draw_header();
    SleepWake_ResetTimer();
}

void Oscilloscope_PrepareForTelemetry(void)
{
    if (!s_active) {
        return;
    }
    ADC_ConfigClk(ADC_CTRL3_CKMOD_AHB, RCC_ADCHCLK_DIV6);
}

void Oscilloscope_Update(void)
{
    if (!s_active || s_hold) {
        return;
    }

    uint16_t *samples = scope_buf_samples();
    uint8_t  *prev_y0 = scope_buf_prev_y0();
    uint8_t  *prev_y1 = scope_buf_prev_y1();

    /* 1. Capture 256 timed ADC samples */
    scope_capture_samples(samples);

    /* 2. Analyze trigger point, Vpp, and frequency */
    ScopeMetrics_t metrics;
    uint16_t vdd_mv = g_voltage_readings.vdd_mv ? g_voltage_readings.vdd_mv : 3000U;
    scope_analyze_capture(samples, SCOPE_CAPTURE_LEN,
                          k_scope_ranges[s_range_idx].fs_hz,
                          vdd_mv,
                          k_scope_pins[s_pin_idx].div_mult,
                          s_trig_edge,
                          &metrics);

    if (metrics.triggered != s_last_trig) {
        s_last_trig = metrics.triggered;
        scope_draw_header();
    }

    /* 3. Differential column-by-column connected waveform redraw */
    uint8_t trig_y = scope_adc_to_y(metrics.trig_level);
    uint8_t prev_sample_y = scope_adc_to_y(samples[metrics.trig_idx]);

    spi1_config(false);
    LCD_cs_low();

    /* Update yellow trigger-level tick at left edge (x = 0..2) */
    if (s_prev_trig_y != trig_y) {
        if (s_prev_trig_y >= SCOPE_GRAPH_Y_TOP && s_prev_trig_y <= SCOPE_GRAPH_Y_BOT) {
            scope_erase_column_segment(0U, s_prev_trig_y, s_prev_trig_y);
            scope_erase_column_segment(1U, s_prev_trig_y, s_prev_trig_y);
            scope_erase_column_segment(2U, s_prev_trig_y, s_prev_trig_y);
        }
        s_prev_trig_y = trig_y;
    }

    for (uint8_t x = 0U; x < SCOPE_VIEW_LEN; x++) {
        uint8_t cur_y = scope_adc_to_y(samples[metrics.trig_idx + x]);
        uint8_t ny0   = (cur_y < prev_sample_y) ? cur_y : prev_sample_y;
        uint8_t ny1   = (cur_y > prev_sample_y) ? cur_y : prev_sample_y;
        prev_sample_y = cur_y;

        uint8_t oy0 = prev_y0[x];
        uint8_t oy1 = prev_y1[x];

        if ((oy0 != ny0) || (oy1 != ny1)) {
            if (oy0 != 0xFFU) {
                scope_erase_column_segment(x, oy0, oy1);
            }
            scope_draw_vline_fast(x, ny0, ny1, COLOR_GREEN);
            prev_y0[x] = ny0;
            prev_y1[x] = ny1;
        }
    }

    /* Draw left-edge trigger tick on top */
    LCD_SetWindow(0U, trig_y, 2U, trig_y);
    scope_spi1_fill_pixels(COLOR_YELLOW, 3U);

    LCD_cs_high();

    /* 4. Throttled measurement text update (~150 ms) */
    uint32_t now_ms = Button_GetTicks();
    if ((s_last_txt_ms == 0U) || ((now_ms - s_last_txt_ms) >= 150U)) {
        s_last_txt_ms = now_ms;
        scope_draw_meas_bar(&metrics);
    }
}
