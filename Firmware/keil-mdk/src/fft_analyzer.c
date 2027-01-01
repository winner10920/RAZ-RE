/**
 * @file fft_analyzer.c
 * @brief Standalone 256-point Real-Packed Q15 Fixed-Point FFT Spectrum Analyzer
 *        for Nations Tech N32G031K8 (XD0011 128x160 TFT board)
 *
 * Memory Design (8 KB SRAM budget):
 *   Reuses the existing 1024-byte global `buffer[BUFFER_SIZE]` (idle whenever
 *   SPI Flash streaming / Gallery is inactive) as:
 *     - buffer[0..511]   : int16_t  samples[256] (raw capture -> windowed -> in-place 128-pt CFFT)
 *     - buffer[512..767] : uint16_t mag[128]     (unpacked 256-pt real FFT bin magnitudes)
 *     - buffer[768..895] : uint8_t  prev_bar[128](previous frame bar heights for differential draw)
 *     - buffer[896..1023]: uint8_t  peak_bar[128](decaying peak-hold heights)
 *   All lookup tables (Q15 sine 512 B, bitrev 128 B; periodic Hann derived inline
 *   from Q15 sine) reside in `const` Flash (0 bytes SRAM).
 *   Optional noise reduction (FFT_NR_ENABLE == 1) adds 256 B SRAM for temporal
 *   EMA state (`s_smooth_mag[128]`). Total static SRAM added: ~276 bytes (~20 B if NR off).
 *
 * Timing Design (48 MHz SYSCLK):
 *   Uses idle TIM1 (PB8 MOSFET is forced OFF via Settings_ApplyOutputsOff() and
 *   PB8 is clamped to GPIO OUTPUT_PP LOW during FFT mode) with exact integer
 *   divisors of 48 MHz (0.00% timer frequency error across all 8 spans).
 *   Zero conflict with TIM3 (PA6 backlight), TIM6 (1 ms button), LPTIM, or DMA_CH1-5.
 */

#include "fft_analyzer.h"
#include "main.h"
#include "nv3029.h"
#include "pwm.h"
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
#include "n32g031_exti.h"
#if FFT_USE_PGA
#include "n32g031_opamp.h"
#endif
#include <stdio.h>
#include <string.h>

/* ============================================================================
 * Analog Input Pin Descriptor Table & Compile-Time PGA Mapping
 * ============================================================================ */

typedef struct {
    GPIO_Module *port;
    uint16_t     pin_mask;
    uint8_t      adc_ch;
    const char  *name;
} FftPinDesc_t;

#define FFT_PIN_DESC_COUNT      6U

static const FftPinDesc_t k_fft_pins[FFT_PIN_DESC_COUNT] = {
    { GPIOA, GPIO_PIN_0, ADC_CH_0,  "PA0" }, /* FFT_INPUT_PA0 */
    { GPIOA, GPIO_PIN_1, ADC_CH_1,  "PA1" }, /* FFT_INPUT_PA1 */
    { GPIOA, GPIO_PIN_2, ADC_CH_2,  "PA2" }, /* FFT_INPUT_PA2 */
    { GPIOA, GPIO_PIN_3, ADC_CH_3,  "PA3" }, /* FFT_INPUT_PA3 */
    { GPIOA, GPIO_PIN_4, ADC_CH_4,  "PA4" }, /* FFT_INPUT_PA4 */
    { GPIOB, GPIO_PIN_2, ADC_CH_10, "PB2" }  /* FFT_INPUT_PB2 */
};

#if (FFT_INPUT_PIN_SELECT < 0) || (FFT_INPUT_PIN_SELECT >= 6)
  #error "Unsupported FFT_INPUT_PIN_SELECT value in fft_analyzer.h"
#endif

#if FFT_USE_PGA
  #if FFT_INPUT_PIN_SELECT == FFT_INPUT_PA0
    #define FFT_OPAMP_VPSEL     OPAMP_CS_VPSEL_PA0
  #elif FFT_INPUT_PIN_SELECT == FFT_INPUT_PA1
    #define FFT_OPAMP_VPSEL     OPAMP_CS_VPSEL_PA1
  #elif FFT_INPUT_PIN_SELECT == FFT_INPUT_PA4
    #define FFT_OPAMP_VPSEL     OPAMP_CS_VPSEL_PA4
  #endif
#else
  static const uint8_t k_fft_pin_cycle[] = { FFT_PIN_CYCLE_LIST };
  #define FFT_PIN_CYCLE_COUNT   ((uint8_t)(sizeof(k_fft_pin_cycle) / sizeof(k_fft_pin_cycle[0])))
#endif

/* ============================================================================
 * Display Geometry (128 x 160 TFT)
 * ============================================================================ */

#define FFT_HDR_Y               0U
#define FFT_HDR_H               10U
#define FFT_PEAK_TXT_Y          10U
#define FFT_BORDER_TOP_Y        20U
#define FFT_CARET_Y             21U     /* 3 px tall dominant-peak caret strip (y = 21..23) */
#define FFT_GRAPH_Y_TOP         24U     /* Spectrum bar area top */
#define FFT_GRAPH_Y_BOT         135U    /* Spectrum bar area bottom (inclusive) */
#define FFT_GRAPH_H             112U    /* FFT_GRAPH_Y_BOT - FFT_GRAPH_Y_TOP + 1 */
#define FFT_AXIS_LINE_Y         136U
#define FFT_AXIS_TXT_Y          139U
#define FFT_FOOTER_LINE_Y       149U
#define FFT_FOOTER_TXT_Y        151U

/* Color thresholds in bar height (0..112 px) */
#define FFT_ZONE_YELLOW_H       66U     /* >= 66 px (~59%): yellow */
#define FFT_ZONE_RED_H          92U     /* >= 92 px (~82%): red */

/* Minimum normalized magnitude to report a valid peak (~-54 dBFS) */
#define FFT_PEAK_MIN_MAG        96UL
/* Minimum separation (in bins) between primary and secondary peaks */
#define FFT_PEAK2_MIN_SEP       5U

/* Direct register masks for fast deterministic capture */
#define FFT_ADC_SWSTRRCH_MSK    (1UL << 22)
#define FFT_TIM1_EVTGEN         (*(volatile uint16_t *)((uintptr_t)TIM1 + 0x14UL))
#define FFT_TIM1_REPCNT         (*(volatile uint16_t *)((uintptr_t)TIM1 + 0x30UL))
#define FFT_DEFAULT_RANGE_IDX   4U      /* 20 kHz (Fs = 40 kHz, audio spectrum) */

/* Exact sum of Q12 periodic Hann weights: sum_{n=0}^{255} (((32768 - cos256[n]) >> 1) >> 3) */
#define FFT_HANN_W12_SUM        524161UL

/* ============================================================================
 * Frequency Range Table (Exact Integer Divisors of 48 MHz SYSCLK)
 * ============================================================================ */

typedef struct {
    const char *span_lbl;       /* Header span string, e.g. "20kHz" */
    const char *mid_lbl;        /* Bottom axis Fmax/2 label */
    const char *max_lbl;        /* Bottom axis Fmax label */
    uint32_t    fs_hz;          /* Exact sampling frequency (Hz), multiple of 8 */
    uint16_t    tim1_psc;       /* TIM1 prescaler (0 = 48 MHz tick) */
    uint16_t    tim1_arr;       /* TIM1 auto-reload: 48e6 / ((PSC+1)*(ARR+1)) == fs_hz */
    uint32_t    adc_hclk_div;   /* RCC_ADCHCLK_DIVx (max 16 MHz <= 18 MHz spec) */
    uint8_t     adc_samp_time;  /* ADC_SAMP_TIME_xCYCLES5 */
} FftRangeCfg_t;

static const FftRangeCfg_t k_fft_ranges[FFT_RANGE_COUNT] = {
    /* span     mid      max      Fs (Hz)   PSC   ARR     ADCHCLK (fADC)     Sample Time */
    { " 1kHz", "500",   "1k",      2000UL,   0U, 23999U, RCC_ADCHCLK_DIV6,  ADC_SAMP_TIME_120CYCLES5 }, /* 8 MHz, 16.6 us */
    { "2.5k ", "1.25k", "2.5k",    5000UL,   0U,  9599U, RCC_ADCHCLK_DIV6,  ADC_SAMP_TIME_120CYCLES5 }, /* 8 MHz, 16.6 us */
    { " 5kHz", "2.5k",  "5k",     10000UL,   0U,  4799U, RCC_ADCHCLK_DIV6,  ADC_SAMP_TIME_88CYCLES5  }, /* 8 MHz, 12.6 us */
    { "10kHz", "5k",    "10k",    20000UL,   0U,  2399U, RCC_ADCHCLK_DIV4,  ADC_SAMP_TIME_56CYCLES5  }, /* 12 MHz, 5.7 us */
    { "20kHz", "10k",   "20k",    40000UL,   0U,  1199U, RCC_ADCHCLK_DIV4,  ADC_SAMP_TIME_42CYCLES5  }, /* 12 MHz, 4.5 us */
    { "50kHz", "25k",   "50k",   100000UL,   0U,   479U, RCC_ADCHCLK_DIV3,  ADC_SAMP_TIME_29CYCLES5  }, /* 16 MHz, 2.6 us */
    { "100k ", "50k",   "100k",  200000UL,   0U,   239U, RCC_ADCHCLK_DIV3,  ADC_SAMP_TIME_14CYCLES5  }, /* 16 MHz, 1.7 us */
    { "200k ", "100k",  "200k",  400000UL,   0U,   119U, RCC_ADCHCLK_DIV3,  ADC_SAMP_TIME_6CYCLES5   }  /* 16 MHz, 1.2 us */
};

#if FFT_USE_PGA
static const uint8_t k_pga_gains[6] = { 1U, 2U, 4U, 8U, 16U, 32U };
#endif

/* ============================================================================
 * Flash-Resident Q15 Lookup Tables (0 bytes SRAM, 640 bytes Flash total)
 * Periodic Q15 Hann window is derived directly from k_fft_sin256:
 *   w[n] = (32768 - k_fft_sin256[(n + 64) & 255]) >> 1
 * ============================================================================ */

/* Full-cycle Q15 sine table for N=256: sin(2*pi*k/256), cos(k) = sin[(k+64)&255] */
static const int16_t k_fft_sin256[256] = {
         0,    804,   1608,   2410,   3212,   4011,   4808,   5602,
      6393,   7179,   7962,   8739,   9512,  10278,  11039,  11793,
     12539,  13279,  14010,  14732,  15446,  16151,  16846,  17530,
     18204,  18868,  19519,  20159,  20787,  21403,  22005,  22594,
     23170,  23731,  24279,  24811,  25329,  25832,  26319,  26790,
     27245,  27683,  28105,  28510,  28898,  29268,  29621,  29956,
     30273,  30571,  30852,  31113,  31356,  31580,  31785,  31971,
     32137,  32285,  32412,  32521,  32609,  32678,  32728,  32757,
     32767,  32757,  32728,  32678,  32609,  32521,  32412,  32285,
     32137,  31971,  31785,  31580,  31356,  31113,  30852,  30571,
     30273,  29956,  29621,  29268,  28898,  28510,  28105,  27683,
     27245,  26790,  26319,  25832,  25329,  24811,  24279,  23731,
     23170,  22594,  22005,  21403,  20787,  20159,  19519,  18868,
     18204,  17530,  16846,  16151,  15446,  14732,  14010,  13279,
     12539,  11793,  11039,  10278,   9512,   8739,   7962,   7179,
      6393,   5602,   4808,   4011,   3212,   2410,   1608,    804,
         0,   -804,  -1608,  -2410,  -3212,  -4011,  -4808,  -5602,
     -6393,  -7179,  -7962,  -8739,  -9512, -10278, -11039, -11793,
    -12539, -13279, -14010, -14732, -15446, -16151, -16846, -17530,
    -18204, -18868, -19519, -20159, -20787, -21403, -22005, -22594,
    -23170, -23731, -24279, -24811, -25329, -25832, -26319, -26790,
    -27245, -27683, -28105, -28510, -28898, -29268, -29621, -29956,
    -30273, -30571, -30852, -31113, -31356, -31580, -31785, -31971,
    -32137, -32285, -32412, -32521, -32609, -32678, -32728, -32757,
    -32767, -32757, -32728, -32678, -32609, -32521, -32412, -32285,
    -32137, -31971, -31785, -31580, -31356, -31113, -30852, -30571,
    -30273, -29956, -29621, -29268, -28898, -28510, -28105, -27683,
    -27245, -26790, -26319, -25832, -25329, -24811, -24279, -23731,
    -23170, -22594, -22005, -21403, -20787, -20159, -19519, -18868,
    -18204, -17530, -16846, -16151, -15446, -14732, -14010, -13279,
    -12539, -11793, -11039, -10278,  -9512,  -8739,  -7962,  -7179,
     -6393,  -5602,  -4808,  -4011,  -3212,  -2410,  -1608,   -804
};

/* 7-bit bit-reversal table for 128-point complex FFT */
static const uint8_t k_fft_bitrev128[128] = {
      0,  64,  32,  96,  16,  80,  48, 112,   8,  72,  40, 104,  24,  88,  56, 120,
      4,  68,  36, 100,  20,  84,  52, 116,  12,  76,  44, 108,  28,  92,  60, 124,
      2,  66,  34,  98,  18,  82,  50, 114,  10,  74,  42, 106,  26,  90,  58, 122,
      6,  70,  38, 102,  22,  86,  54, 118,  14,  78,  46, 110,  30,  94,  62, 126,
      1,  65,  33,  97,  17,  81,  49, 113,   9,  73,  41, 105,  25,  89,  57, 121,
      5,  69,  37, 101,  21,  85,  53, 117,  13,  77,  45, 109,  29,  93,  61, 125,
      3,  67,  35,  99,  19,  83,  51, 115,  11,  75,  43, 107,  27,  91,  59, 123,
      7,  71,  39, 103,  23,  87,  55, 119,  15,  79,  47, 111,  31,  95,  63, 127
};

/* ============================================================================
 * Shared Buffer Overlay (Zero Additional Buffer SRAM)
 * ============================================================================ */

static int16_t  *fft_buf_samples(void)  { return (int16_t  *)(void *)(buffer + 0U);   }
static uint16_t *fft_buf_mag(void)      { return (uint16_t *)(void *)(buffer + 512U); }
static uint8_t  *fft_buf_prev_bar(void) { return (uint8_t  *)(buffer + 768U);         }
static uint8_t  *fft_buf_peak_bar(void) { return (uint8_t  *)(buffer + 896U);         }

/* ============================================================================
 * Module State (~20 bytes SRAM, +260 bytes if FFT_NR_ENABLE == 1)
 * ============================================================================ */

static bool     s_active        = false;
static uint8_t  s_range_idx     = FFT_DEFAULT_RANGE_IDX;
static uint8_t  s_active_pin_id = (uint8_t)FFT_INPUT_PIN_SELECT;
static uint8_t  s_prev_caret_x  = 0xFFU;
static uint32_t s_last_decay_ms = 0U;
static uint32_t s_last_txt_ms   = 0U;
#if FFT_USE_PGA
static uint8_t  s_pga_idx       = 0U;
static uint8_t  s_saved_bl_duty = 50U;
#else
static uint8_t  s_pin_cycle_idx = 0U;
#endif
#if FFT_NR_ENABLE
static uint16_t s_smooth_mag[FFT_BINS]; /* Smoothed magnitudes (m_norm >> 1 scale) */
static uint16_t s_noise_floor   = 0U;   /* Smoothed lower-quartile floor estimate  */
static bool     s_nr_primed     = false;
#endif

/* ============================================================================
 * Fast Integer Math Helpers (Cortex-M0, 0 floating point)
 * ============================================================================ */

static int16_t fft_sat16(int32_t x)
{
    if (x > 32767L)  return  32767;
    if (x < -32768L) return -32768;
    return (int16_t)x;
}

static uint16_t fft_isqrt32(uint32_t n)
{
    uint32_t res = 0UL;
    uint32_t bit = 1UL << 30;

    while (bit > n) {
        bit >>= 2;
    }
    while (bit != 0UL) {
        if (n >= (res + bit)) {
            n   -= (res + bit);
            res  = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return (uint16_t)res;
}

/**
 * @brief Fast fixed-point log2(v) * 16 (Q4 format: 16 units = 6.02 dB).
 *        Returns 0 for v <= 1, 256 for v == 65536.
 */
static uint16_t fft_log2_q4(uint32_t v)
{
    if (v <= 1UL) {
        return 0U;
    }
    uint16_t msb = 0U;
    uint32_t t = v;
    if (t >= 0x10000UL) { t >>= 16; msb += 16U; }
    if (t >= 0x00100UL) { t >>=  8; msb +=  8U; }
    if (t >= 0x00010UL) { t >>=  4; msb +=  4U; }
    if (t >= 0x00004UL) { t >>=  2; msb +=  2U; }
    if (t >= 0x00002UL) { msb += 1U; }

    uint16_t frac;
    if (msb >= 4U) {
        frac = (uint16_t)((v >> (msb - 4U)) & 0x0FU);
    } else {
        frac = (uint16_t)((v << (4U - msb)) & 0x0FU);
    }
    return (uint16_t)((msb << 4) | frac);
}

/**
 * @brief Map normalized FFT magnitude (0..65536) to 0..FFT_GRAPH_H bar pixels
 *        across an ~66 dB logarithmic display range (-66 dBFS .. 0 dBFS).
 */
static uint8_t fft_mag_to_bar_height(uint32_t mag_norm)
{
    /* Floor: mag_norm <= 32 -> log2_q4 = 80 (-66 dBFS) => 0 px
     * Full : mag_norm == 65536 -> log2_q4 = 256 (0 dBFS) => 112 px */
    uint16_t lq4 = fft_log2_q4(mag_norm);
    if (lq4 <= 80U) {
        return 0U;
    }
    uint32_t h = (((uint32_t)(lq4 - 80U) * (uint32_t)FFT_GRAPH_H) + 88UL) / 176UL;
    if (h > FFT_GRAPH_H) {
        h = FFT_GRAPH_H;
    }
    return (uint8_t)h;
}

/* ============================================================================
 * Standalone 256-Point Real-Packed Q15 Radix-2 FFT Engine
 * ============================================================================ */

/**
 * @brief Compute 256-point real FFT from raw 12-bit ADC samples in-place.
 *        Input : samples[0..255] (0..4095)
 *        Output: mag[0..127] (uint16_t), returns extra_shift (0..4) such that
 *                true normalized magnitude = mag[k] << (4 - extra_shift).
 */
static uint8_t fft_compute_q15_256(int16_t *samples, uint16_t *mag)
{
    /* 1. Compute Hann-weighted DC offset in Q3 (1/8 LSB precision) before windowing.
     *    Weighting by the periodic Hann window suppresses non-integer-cycle DC
     *    estimation error (which otherwise leaks into bin 1 at ~-26 dB). */
    uint32_t wsum = 0UL;
    for (uint16_t n = 0U; n < FFT_SIZE; n++) {
        uint32_t w12 = (uint32_t)((32768L - (int32_t)k_fft_sin256[(uint8_t)(n + 64U)]) >> 4);
        wsum += (uint32_t)(uint16_t)samples[n] * w12;
    }
    uint32_t mean_i  = wsum / FFT_HANN_W12_SUM;
    uint32_t rem     = wsum - (mean_i * FFT_HANN_W12_SUM);
    int32_t  mean_q3 = (int32_t)(mean_i << 3)
                     + (int32_t)(((rem << 3) + (FFT_HANN_W12_SUM >> 1)) / FFT_HANN_W12_SUM);

    /* Center samples in Q3 (range -32760..+32760) and track peak excursion */
    int32_t max_abs_q3 = 0L;
    for (uint16_t n = 0U; n < FFT_SIZE; n++) {
        int32_t d_q3 = (((int32_t)samples[n]) << 3) - mean_q3;
        samples[n]   = fft_sat16(d_q3);
        int32_t a    = (d_q3 < 0L) ? -d_q3 : d_q3;
        if (a > max_abs_q3) {
            max_abs_q3 = a;
        }
    }

    /* Block-floating-point pre-shift (0..4 additional bits, total << 3..7) preserves
     * full Q15 precision on tiny signals while keeping max |v| <= 22528 (< 32767/sqrt(2))
     * so twiddle products and butterflies can never overflow int16_t. */
    uint8_t extra_shift = 0U;
    if (max_abs_q3 > 0L) {
        while ((extra_shift < 4U) && ((max_abs_q3 << (1U + extra_shift)) <= 22528L)) {
            extra_shift++;
        }
    }

    /* 2. Apply periodic Q15 Hann window: w[n] = (32768 - cos(2*pi*n/256)) >> 1.
     *    Samples are already packed as 128 interleaved complex pairs (re=x[2n], im=x[2n+1]). */
    for (uint16_t n = 0U; n < FFT_SIZE; n++) {
        int32_t w = (32768L - (int32_t)k_fft_sin256[(uint8_t)(n + 64U)]) >> 1;
        int32_t v = ((int32_t)samples[n]) << extra_shift;
        samples[n] = fft_sat16((v * w + 16384L) >> 15);
    }

    /* 3. Bit-reverse permutation of 128 complex pairs */
    for (uint16_t k = 0U; k < FFT_BINS; k++) {
        uint16_t r = k_fft_bitrev128[k];
        if (k < r) {
            int16_t tr = samples[2U * k];
            int16_t ti = samples[2U * k + 1U];
            samples[2U * k]      = samples[2U * r];
            samples[2U * k + 1U] = samples[2U * r + 1U];
            samples[2U * r]      = tr;
            samples[2U * r + 1U] = ti;
        }
    }

    /* 4. 128-point Radix-2 DIT Complex FFT (7 stages, >>1 per stage prevents overflow) */
    for (uint16_t len = 2U; len <= FFT_BINS; len <<= 1) {
        uint16_t half    = len >> 1;
        uint8_t  step256 = (uint8_t)(FFT_SIZE / len); /* 128, 64, 32, 16, 8, 4, 2 */

        for (uint16_t base = 0U; base < FFT_BINS; base = (uint16_t)(base + len)) {
            uint8_t angle = 0U;
            for (uint16_t j = 0U; j < half; j++) {
                int32_t wr = (int32_t)k_fft_sin256[(uint8_t)(angle + 64U)];
                int32_t wi = -(int32_t)k_fft_sin256[angle];
                angle = (uint8_t)(angle + step256);

                uint16_t i0 = (uint16_t)((base + j) << 1);
                uint16_t i1 = (uint16_t)((base + j + half) << 1);

                int32_t ur = (int32_t)samples[i0];
                int32_t ui = (int32_t)samples[i0 + 1U];
                int32_t vr = (int32_t)samples[i1];
                int32_t vi = (int32_t)samples[i1 + 1U];

                int32_t tr = (vr * wr - vi * wi + 16384L) >> 15;
                int32_t ti = (vr * wi + vi * wr + 16384L) >> 15;

                samples[i0]      = (int16_t)((ur + tr) >> 1);
                samples[i0 + 1U] = (int16_t)((ui + ti) >> 1);
                samples[i1]      = (int16_t)((ur - tr) >> 1);
                samples[i1 + 1U] = (int16_t)((ui - ti) >> 1);
            }
        }
    }

    /* 5. Real-FFT unpack for bins 0..127 -> integer Euclidean magnitude */
    mag[0] = 0U; /* DC suppressed */

    for (uint16_t k = 1U; k < 64U; k++) {
        uint16_t m    = (uint16_t)(FFT_BINS - k);
        int32_t  zr_k = (int32_t)samples[2U * k];
        int32_t  zi_k = (int32_t)samples[2U * k + 1U];
        int32_t  zr_m = (int32_t)samples[2U * m];
        int32_t  zi_m = (int32_t)samples[2U * m + 1U];

        int32_t er  = (zr_k + zr_m) >> 1;
        int32_t ei  = (zi_k - zi_m) >> 1;
        int32_t or_ = (zi_k + zi_m) >> 1;
        int32_t oi  = (zr_m - zr_k) >> 1;

        int32_t wr = (int32_t)k_fft_sin256[(uint8_t)(k + 64U)];
        int32_t wi = -(int32_t)k_fft_sin256[(uint8_t)k];

        int32_t pr = (or_ * wr - oi * wi + 16384L) >> 15;
        int32_t pi = (or_ * wi + oi * wr + 16384L) >> 15;

        int32_t xr_k = (er + pr) >> 1;
        int32_t xi_k = (ei + pi) >> 1;
        int32_t xr_m = (er - pr) >> 1;
        int32_t xi_m = (pi - ei) >> 1;

        mag[k] = fft_isqrt32((uint32_t)(xr_k * xr_k + xi_k * xi_k));
        mag[m] = fft_isqrt32((uint32_t)(xr_m * xr_m + xi_m * xi_m));
    }

    /* Bin 64 (quarter sample rate) */
    {
        int32_t xr_64 = ((int32_t)samples[128U]) >> 1;
        int32_t xi_64 = (-((int32_t)samples[129U])) >> 1;
        mag[64] = fft_isqrt32((uint32_t)(xr_64 * xr_64 + xi_64 * xi_64));
    }

    return extra_shift;
}

/**
 * @brief Parabolic sub-bin peak frequency interpolation (pure 32-bit integer math).
 *        All Fs in k_fft_ranges[] are exact multiples of 8 Hz, avoiding overflow.
 */
static uint32_t fft_interp_peak_hz(const uint16_t *mag, uint8_t bin, uint32_t fs_hz)
{
    int32_t delta_q6 = 0L;

    if ((bin >= 2U) && (bin <= (FFT_BINS - 2U))) {
        int32_t left   = (int32_t)mag[bin - 1U];
        int32_t center = (int32_t)mag[bin];
        int32_t right  = (int32_t)mag[bin + 1U];
        int32_t denom  = left - (2L * center) + right;
        if (denom < -1L) {
            /* delta = (left - right) / (2 * denom) in Q6 (-32..+32 -> -0.5..+0.5 bins) */
            delta_q6 = ((left - right) * 32L) / denom;
            if (delta_q6 >  32L) delta_q6 =  32L;
            if (delta_q6 < -32L) delta_q6 = -32L;
        }
    }

    int32_t bin_q6 = ((int32_t)bin << 6) + delta_q6;
    if (bin_q6 < 0L) bin_q6 = 0L;

    /* (bin_q6 / 64) * (fs_hz / 256) == (bin_q6 * (fs_hz / 8)) / 2048 */
    return (((uint32_t)bin_q6 * (fs_hz >> 3)) + 1024UL) >> 11;
}

static void fft_format_freq(char *dst, size_t dst_sz, uint32_t freq_hz, bool compact)
{
    if (freq_hz >= 100000UL) {
        /* e.g. "125k" or "125.0k" */
        uint32_t khz = (freq_hz + 500UL) / 1000UL;
        snprintf(dst, dst_sz, compact ? "%uk" : "%u kHz", (unsigned int)khz);
    } else if (freq_hz >= 10000UL) {
        /* e.g. "12.5k" or "12.5kHz" */
        uint32_t khz10 = (freq_hz + 50UL) / 100UL;
        snprintf(dst, dst_sz, compact ? "%u.%uk" : "%u.%ukHz",
                 (unsigned int)(khz10 / 10UL), (unsigned int)(khz10 % 10UL));
    } else if (freq_hz >= 1000UL) {
        /* e.g. "1.25k" or "1.25kHz" */
        uint32_t khz100 = (freq_hz + 5UL) / 10UL;
        snprintf(dst, dst_sz, compact ? "%u.%02uk" : "%u.%02ukHz",
                 (unsigned int)(khz100 / 100UL), (unsigned int)(khz100 % 100UL));
    } else {
        snprintf(dst, dst_sz, compact ? "%uHz" : "%u Hz", (unsigned int)freq_hz);
    }
}

/* ============================================================================
 * Lightweight Noise Reduction (Integer EMA + O(N) Lower-Quartile Floor Gate)
 * ============================================================================ */

#if FFT_NR_ENABLE
static uint16_t fft_ema_u16(uint16_t smooth, uint16_t raw, uint8_t shift)
{
    if (shift == 0U) {
        return raw;
    }
    uint32_t weight = (1UL << shift) - 1UL;
    uint32_t acc    = (weight * (uint32_t)smooth) + (uint32_t)raw;
    /* Directional rounding toward raw prevents low-level sticking and ensures decay to 0 */
    if (raw >= smooth) {
        acc += weight;
    }
    return (uint16_t)(acc >> shift);
}

/**
 * @brief Fast O(N) lower-quartile baseline estimator over bins 1..127.
 *        Uses 3 linear passes (iterative lower-mean) to reject narrowband tones
 *        and square-wave harmonics without sorting or extra scratch RAM.
 */
static uint16_t fft_estimate_noise_floor(const uint16_t *bins)
{
    uint32_t sum1 = 0UL;
    for (uint8_t k = 1U; k < FFT_BINS; k++) {
        sum1 += (uint32_t)bins[k];
    }
    uint32_t avg1 = sum1 / (FFT_BINS - 1U);

    uint32_t sum2 = 0UL;
    uint8_t  cnt2 = 0U;
    for (uint8_t k = 1U; k < FFT_BINS; k++) {
        if ((uint32_t)bins[k] <= avg1) {
            sum2 += (uint32_t)bins[k];
            cnt2++;
        }
    }
    uint32_t avg2 = (cnt2 > 0U) ? (sum2 / (uint32_t)cnt2) : avg1;

    uint32_t sum3 = 0UL;
    uint8_t  cnt3 = 0U;
    for (uint8_t k = 1U; k < FFT_BINS; k++) {
        if ((uint32_t)bins[k] <= avg2) {
            sum3 += (uint32_t)bins[k];
            cnt3++;
        }
    }
    return (uint16_t)((cnt3 > 0U) ? (sum3 / (uint32_t)cnt3) : avg2);
}

/**
 * @brief Apply temporal EMA smoothing and adaptive noise-floor subtraction.
 *        Reads raw mag[0..127] with norm_shift = (4 - extra_shift), updates
 *        s_smooth_mag[0..127] (in m_norm >> 1 scale), and writes gated magnitudes
 *        back into mag[0..127] (in m_norm >> 1 scale).
 */
static void fft_nr_apply(uint16_t *mag, uint8_t norm_shift)
{
    s_smooth_mag[0] = 0U;
    mag[0]          = 0U;

    for (uint8_t k = 1U; k < FFT_BINS; k++) {
        uint32_t m_half = (((uint32_t)mag[k]) << norm_shift) >> 1;
        if (m_half > 65535UL) {
            m_half = 65535UL;
        }
        uint16_t raw = (uint16_t)m_half;
        if (!s_nr_primed) {
            s_smooth_mag[k] = raw;
        } else {
            s_smooth_mag[k] = fft_ema_u16(s_smooth_mag[k], raw, (uint8_t)FFT_NR_EMA_SHIFT);
        }
    }

    uint16_t gate = 0U;
#if FFT_NR_FLOOR_MULT_Q2 > 0U
    uint16_t floor_est = fft_estimate_noise_floor(s_smooth_mag);
    if (!s_nr_primed) {
        s_noise_floor = floor_est;
    } else {
        s_noise_floor = fft_ema_u16(s_noise_floor, floor_est, (uint8_t)FFT_NR_FLOOR_EMA_SHIFT);
    }
    uint32_t g = ((uint32_t)s_noise_floor * (uint32_t)FFT_NR_FLOOR_MULT_Q2) >> 2;
    gate = (g > 65535UL) ? 65535U : (uint16_t)g;
#endif

    s_nr_primed = true;

    for (uint8_t k = 1U; k < FFT_BINS; k++) {
        uint16_t v = s_smooth_mag[k];
        mag[k] = (v > gate) ? (uint16_t)(v - gate) : 0U;
    }
}
#endif

/* ============================================================================
 * Hardware Configuration: OPAMP/PGA (Optional), Input Pin, TIM1, & ADC
 * ============================================================================ */

#if FFT_USE_PGA
static void fft_pga_apply(uint8_t gain_idx)
{
    if (gain_idx >= 6U) {
        gain_idx = 0U;
    }
    s_pga_idx = gain_idx;

    if (k_pga_gains[gain_idx] == 1U) {
        /* 1x bypass: disable OPAMP and sample VP pin directly */
        OPAMP_Enable(DISABLE);
        return;
    }

    /* Enable OPAMP in internal PGA mode (output hardwired to PA6 / ADC_CH_6) */
    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_OPAMP, ENABLE);

    GPIO_InitType gpio_init;
    GPIO_InitStruct(&gpio_init);
    gpio_init.Pin       = GPIO_PIN_6;
    gpio_init.GPIO_Mode = GPIO_MODE_ANALOG;
    GPIO_InitPeripheral(GPIOA, &gpio_init);

    OPAMP_InitType opa_init;
    OPAMP_StructInit(&opa_init);
    opa_init.TimeAutoMuxEn = DISABLE;
    opa_init.Mod           = OPAMP_CS_PGA_EN;

    switch (k_pga_gains[gain_idx]) {
        case 2U:  opa_init.Gain = OPAMP_CS_PGA_GAIN_2;  break;
        case 4U:  opa_init.Gain = OPAMP_CS_PGA_GAIN_4;  break;
        case 8U:  opa_init.Gain = OPAMP_CS_PGA_GAIN_8;  break;
        case 16U: opa_init.Gain = OPAMP_CS_PGA_GAIN_16; break;
        case 32U: opa_init.Gain = OPAMP_CS_PGA_GAIN_32; break;
        default:  opa_init.Gain = OPAMP_CS_PGA_GAIN_2;  break;
    }

    OPAMP_Enable(DISABLE);
    OPAMP_Init(&opa_init);
    OPAMP_SetVpSel(FFT_OPAMP_VPSEL);
    OPAMP_Enable(ENABLE);

    /* Wait >= 5 us OPAMP startup time (Datasheet Table 4-36) */
    for (volatile uint32_t d = 0; d < 200U; d++) {}
}
#endif

static uint8_t fft_active_adc_channel(void)
{
#if FFT_USE_PGA
    if (k_pga_gains[s_pga_idx] > 1U) {
        return ADC_CH_6; /* OPAMP_VOUT -> ADC_CH_6 */
    }
#endif
    return k_fft_pins[s_active_pin_id].adc_ch;
}

static const char *fft_active_pin_name(void)
{
    return k_fft_pins[s_active_pin_id].name;
}

/**
 * @brief Discard a few conversions on the active ADC channel so the internal
 *        sample-and-hold capacitor settles cleanly after any channel switch.
 */
static void fft_adc_discard_samples(uint8_t ch, uint8_t samp_time, uint8_t count)
{
    ADC_ConfigRegularChannel(ADC, ch, 1U, samp_time);
    for (uint8_t d = 0U; d < count; d++) {
        uint32_t guard = 50000UL;
        ADC->STS = (~(uint32_t)ADC_FLAG_ENDC) & ADC_STS_RESERVE_MASK;
        ADC->CTRL2 |= FFT_ADC_SWSTRRCH_MSK;
        while (((ADC->STS & ADC_FLAG_ENDC) == 0UL) && --guard) {}
        (void)ADC->DAT;
        ADC->STS = (~(uint32_t)ADC_FLAG_ENDC) & ADC_STS_RESERVE_MASK;
    }
}

/**
 * @brief Configure the requested analog input pin safely for FFT sampling
 *        and settle the ADC sample-and-hold capacitor on its channel.
 */
static void fft_pin_activate(uint8_t pin_id)
{
    if (pin_id >= FFT_PIN_DESC_COUNT) {
        pin_id = (uint8_t)FFT_INPUT_PA0;
    }

    GPIO_InitType gpio_init;

    if (pin_id == (uint8_t)FFT_INPUT_PA3) {
        /* Temporarily mask EXTI3 while PA3 (MIC) is borrowed as an analog input */
        EXTI->IMASK &= ~EXTI_LINE3;
        EXTI_ClrITPendBit(EXTI_LINE3);
    } else if (pin_id == (uint8_t)FFT_INPUT_PA4) {
        /* Errata 4.1: drive PA4 LOW before switching from OUTPUT_PP to ANALOG */
        GPIO_ResetBits(GPIOA, GPIO_PIN_4);
    } else if (pin_id == (uint8_t)FFT_INPUT_PB2) {
        /* Ensure Q5 (PA12 BATT_DIV_EN) is HIGH so the 1:1 battery divider is active */
        GPIO_SetBits(GPIOA, GPIO_PIN_12);
    }

    GPIO_InitStruct(&gpio_init);
    gpio_init.Pin       = k_fft_pins[pin_id].pin_mask;
    gpio_init.GPIO_Mode = GPIO_MODE_ANALOG;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    GPIO_InitPeripheral(k_fft_pins[pin_id].port, &gpio_init);

    s_active_pin_id = pin_id;

    /* Discard 2 dummy conversions immediately after switching channels */
    fft_adc_discard_samples(fft_active_adc_channel(),
                            k_fft_ranges[s_range_idx].adc_samp_time, 2U);
}

/**
 * @brief Restore a borrowed analog input pin back to its standard XD0011 board
 *        function when switching away from it or exiting FFT mode.
 */
static void fft_pin_deactivate(uint8_t pin_id)
{
    GPIO_InitType gpio_init;

    if (pin_id == (uint8_t)FFT_INPUT_PA3) {
        /* Restore PA3 (MIC) to Input Pull-Down + EXTI3 for auto-trigger & STOP wake */
        GPIO_InitStruct(&gpio_init);
        gpio_init.Pin       = GPIO_PIN_3;
        gpio_init.GPIO_Mode = GPIO_MODE_INPUT;
        gpio_init.GPIO_Pull = GPIO_PULL_DOWN;
        GPIO_InitPeripheral(GPIOA, &gpio_init);
        EXTI_ClrITPendBit(EXTI_LINE3);
        EXTI->IMASK |= EXTI_LINE3;
    } else if (pin_id == (uint8_t)FFT_INPUT_PA4) {
        /* Restore PA4 to OUTPUT_PP LOW */
        GPIO_InitStruct(&gpio_init);
        gpio_init.Pin       = GPIO_PIN_4;
        gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
        gpio_init.GPIO_Pull = GPIO_NO_PULL;
        GPIO_InitPeripheral(GPIOA, &gpio_init);
        GPIO_ResetBits(GPIOA, GPIO_PIN_4);
    } else {
        /* PA0, PA1, PA2, PB2 remain in their normal boot ANALOG configuration */
        (void)gpio_init;
    }
}

static void fft_config_input_pin_enter(void)
{
    GPIO_InitType gpio_init;

    /* Clamp PB8 (TV2 MOSFET) to GPIO OUTPUT_PP LOW while borrowing TIM1;
     * TV1 MOSFET (PA5) is already forced OFF by Settings_ApplyOutputsOff(). */
    TIM_EnableCtrlPwmOutputs(TIM1, DISABLE);
    TIM_Enable(TIM1, DISABLE);
    GPIO_InitStruct(&gpio_init);
    gpio_init.Pin       = GPIO_PIN_8;
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    GPIO_InitPeripheral(GPIOB, &gpio_init);
    GPIO_ResetBits(GPIOB, GPIO_PIN_8);

#if FFT_USE_PGA
    s_saved_bl_duty = PWM_GetDutyCycle();
    PWM_Enable(0);
    uint8_t init_idx = 0U;
    for (uint8_t i = 0U; i < 6U; i++) {
        if (k_pga_gains[i] == (uint8_t)FFT_PGA_DEFAULT_GAIN) {
            init_idx = i;
            break;
        }
    }
    fft_pga_apply(init_idx);
    fft_pin_activate((uint8_t)FFT_INPUT_PIN_SELECT);
#else
    /* Start cycle at the configured default pin (or index 0 if custom list omits it) */
    s_pin_cycle_idx = 0U;
    for (uint8_t i = 0U; i < FFT_PIN_CYCLE_COUNT; i++) {
        if (k_fft_pin_cycle[i] == (uint8_t)FFT_INPUT_PIN_SELECT) {
            s_pin_cycle_idx = i;
            break;
        }
    }
    fft_pin_activate(k_fft_pin_cycle[s_pin_cycle_idx]);
#endif
}

static void fft_restore_hardware_exit(void)
{
    /* 1. Stop TIM1 and restore dual MOSFET PWM (both channels 0% OFF) */
    TIM_Enable(TIM1, DISABLE);
    MosfetPWM_Init();

#if FFT_USE_PGA
    /* 2. Disable OPAMP and restore PA6 20 kHz backlight PWM */
    OPAMP_Enable(DISABLE);
    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_OPAMP, DISABLE);
    PWM_Init(20000);
    PWM_SetDutyCycle(s_saved_bl_duty);
#endif

    /* 3. Restore active borrowed input pin (e.g. PA3 EXTI3 or PA4 OUTPUT_PP LOW) */
    fft_pin_deactivate(s_active_pin_id);

    /* 4. Restore default 8 MHz ADC clock used by adc.c / voltage_monitor.c */
    ADC_ConfigClk(ADC_CTRL3_CKMOD_AHB, RCC_ADCHCLK_DIV6);
}

/**
 * @brief Capture 256 deterministically-timed ADC samples using TIM1 update flags.
 *        Fast spans (> 10 kHz, up to 400 kSPS) use a pipelined trigger/read loop
 *        so ADC conversion overlaps TIM1 counting with generous CPU margin.
 */
static void fft_capture_samples(int16_t *dst)
{
    const FftRangeCfg_t *cfg = &k_fft_ranges[s_range_idx];
    uint8_t ch = fft_active_adc_channel();

    /* Configure ADC clock, channel, and sample time for this frequency span */
    ADC_ConfigClk(ADC_CTRL3_CKMOD_AHB, cfg->adc_hclk_div);
    fft_adc_discard_samples(ch, cfg->adc_samp_time, 2U);

    /* Configure TIM1 as pure up-counter (MOEN=0, REPCNT=0; zero external pin output) */
    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_TIM1, ENABLE);
    TIM_Enable(TIM1, DISABLE);
    TIM_EnableCtrlPwmOutputs(TIM1, DISABLE);
    TIM1->CTRL1     = 0U;          /* Pure up-count, ARR preload off */
    TIM1->PSC       = cfg->tim1_psc;
    TIM1->AR        = cfg->tim1_arr;
    FFT_TIM1_REPCNT = 0U;          /* Guarantee 1:1 update event rate */
    TIM1->CNT       = 0U;
    FFT_TIM1_EVTGEN = 0x0001U;     /* Latch PSC/AR/REPCNT immediately */
    TIM1->STS       = (uint16_t)~TIM_FLAG_UPDATE;
    TIM_Enable(TIM1, ENABLE);

    uint32_t adc_trig = ADC->CTRL2 | FFT_ADC_SWSTRRCH_MSK;
    uint32_t clr_endc = (~(uint32_t)ADC_FLAG_ENDC) & ADC_STS_RESERVE_MASK;

    if (cfg->fs_hz <= 10000UL) {
        /* Slow spans (25.6..128 ms): keep button debounce & watchdog alive */
        for (uint16_t i = 0U; i < FFT_SIZE; i++) {
            uint32_t guard = 200000UL;
            while (((TIM1->STS & TIM_FLAG_UPDATE) == 0U) && --guard) {}
            TIM1->STS = (uint16_t)~TIM_FLAG_UPDATE;

            ADC->CTRL2 = adc_trig;

            guard = 50000UL;
            while (((ADC->STS & ADC_FLAG_ENDC) == 0UL) && --guard) {}
            dst[i] = (int16_t)(ADC->DAT & 0x0FFFU);
            ADC->STS = clr_endc;

            if ((i & 0x1FU) == 0x1FU) {
                Button_Update();
                if (IWDG_IsEnabled()) {
                    IWDG_Feed();
                }
            }
        }
    } else {
        /* Fast spans (0.64..12.8 ms, up to 400 kSPS / 120 HCLK cycles per sample):
         * Pipeline conversion overlap with TIM1 counting so each tick only does
         * read + clear + trigger (~25 cycles), avoiding overrun at 200 kHz span. */
        bool mask_irq = (cfg->fs_hz >= 100000UL); /* <= 2.56 ms total block */
        if (mask_irq) {
            __disable_irq();
        }

        uint32_t guard = 50000UL;
        while (((TIM1->STS & TIM_FLAG_UPDATE) == 0U) && --guard) {}
        TIM1->STS  = (uint16_t)~TIM_FLAG_UPDATE;
        ADC->STS   = clr_endc;
        ADC->CTRL2 = adc_trig; /* Start sample 0 */

        for (uint16_t i = 0U; i < (FFT_SIZE - 1U); i++) {
            guard = 50000UL;
            while (((TIM1->STS & TIM_FLAG_UPDATE) == 0U) && --guard) {}
            TIM1->STS = (uint16_t)~TIM_FLAG_UPDATE;

            guard = 50000UL;
            while (((ADC->STS & ADC_FLAG_ENDC) == 0UL) && --guard) {}
            uint16_t raw = (uint16_t)(ADC->DAT & 0x0FFFU);
            ADC->STS   = clr_endc;
            ADC->CTRL2 = adc_trig; /* Start sample i + 1 immediately on tick */
            dst[i]     = (int16_t)raw;
        }

        guard = 50000UL;
        while (((ADC->STS & ADC_FLAG_ENDC) == 0UL) && --guard) {}
        dst[FFT_SIZE - 1U] = (int16_t)(ADC->DAT & 0x0FFFU);
        ADC->STS = clr_endc;

        if (mask_irq) {
            __enable_irq();
        }
    }

    TIM_Enable(TIM1, DISABLE);
}

/* ============================================================================
 * Fast Flicker-Free Incremental TFT Rendering (Polled 8-bit SPI1 @ 24 MHz)
 * ============================================================================ */

static void fft_spi1_fill_pixels(uint16_t color, uint16_t count)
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

/**
 * @brief Draw a 1-pixel wide vertical segment [y0..y1] (inclusive).
 *        Caller must have called spi1_config(false) and LCD_cs_low().
 */
static void fft_draw_vline_fast(uint8_t x, uint8_t y0, uint8_t y1, uint16_t color)
{
    if (y0 > y1) {
        return;
    }
    LCD_SetWindow(x, y0, x, y1);
    fft_spi1_fill_pixels(color, (uint16_t)(y1 - y0 + 1U));
}

/**
 * @brief Draw a color-graded bar segment from bar height h_lo (exclusive) to
 *        h_hi (inclusive), splitting cleanly across Green / Yellow / Red zones.
 */
static void fft_draw_bar_growth(uint8_t x, uint8_t h_lo, uint8_t h_hi)
{
    if (h_hi <= h_lo) {
        return;
    }

    /* Zone 1: Green (height 1 .. FFT_ZONE_YELLOW_H) */
    if (h_lo < FFT_ZONE_YELLOW_H) {
        uint8_t top = (h_hi < FFT_ZONE_YELLOW_H) ? h_hi : FFT_ZONE_YELLOW_H;
        uint8_t y0  = (uint8_t)(FFT_GRAPH_Y_BOT + 1U - top);
        uint8_t y1  = (uint8_t)(FFT_GRAPH_Y_BOT - h_lo);
        fft_draw_vline_fast(x, y0, y1, COLOR_GREEN);
    }

    /* Zone 2: Yellow (height FFT_ZONE_YELLOW_H+1 .. FFT_ZONE_RED_H) */
    if ((h_hi > FFT_ZONE_YELLOW_H) && (h_lo < FFT_ZONE_RED_H)) {
        uint8_t bot = (h_lo > FFT_ZONE_YELLOW_H) ? h_lo : FFT_ZONE_YELLOW_H;
        uint8_t top = (h_hi < FFT_ZONE_RED_H)    ? h_hi : FFT_ZONE_RED_H;
        uint8_t y0  = (uint8_t)(FFT_GRAPH_Y_BOT + 1U - top);
        uint8_t y1  = (uint8_t)(FFT_GRAPH_Y_BOT - bot);
        fft_draw_vline_fast(x, y0, y1, COLOR_YELLOW);
    }

    /* Zone 3: Red (height FFT_ZONE_RED_H+1 .. FFT_GRAPH_H) */
    if (h_hi > FFT_ZONE_RED_H) {
        uint8_t bot = (h_lo > FFT_ZONE_RED_H) ? h_lo : FFT_ZONE_RED_H;
        uint8_t y0  = (uint8_t)(FFT_GRAPH_Y_BOT + 1U - h_hi);
        uint8_t y1  = (uint8_t)(FFT_GRAPH_Y_BOT - bot);
        fft_draw_vline_fast(x, y0, y1, COLOR_RED);
    }
}

static void fft_draw_header(void)
{
    char hdr_left[14];
    char hdr_right[12];

    LCD_FillRect(0U, FFT_HDR_Y, NV3029_WIDTH, FFT_HDR_H, COLOR_NAVY);

    snprintf(hdr_left, sizeof(hdr_left), "FFT %s", k_fft_ranges[s_range_idx].span_lbl);
    LCD_draw_string(2U, 1U, hdr_left, COLOR_CYAN, COLOR_NAVY, 1U);

#if FFT_USE_PGA
    snprintf(hdr_right, sizeof(hdr_right), "%s x%u",
             fft_active_pin_name(), (unsigned int)k_pga_gains[s_pga_idx]);
    LCD_draw_string(74U, 1U, hdr_right, COLOR_YELLOW, COLOR_NAVY, 1U);
#else
    snprintf(hdr_right, sizeof(hdr_right), "%s 1x  ", fft_active_pin_name());
    LCD_draw_string(72U, 1U, hdr_right, COLOR_GREEN, COLOR_NAVY, 1U);
#endif
}

static void fft_draw_axis_and_footer(void)
{
    const FftRangeCfg_t *cfg = &k_fft_ranges[s_range_idx];

    /* Top border & bottom axis line */
    LCD_FillRect(0U, FFT_BORDER_TOP_Y, NV3029_WIDTH, 1U, COLOR_DARKGREY);
    LCD_FillRect(0U, FFT_AXIS_LINE_Y,  NV3029_WIDTH, 1U, COLOR_LIGHTGREY);

    /* Clear axis label strip and draw tick marks at 0, 25%, 50%, 75%, 100% */
    LCD_FillRect(0U, (uint8_t)(FFT_AXIS_LINE_Y + 1U), NV3029_WIDTH, 11U, COLOR_BLACK);
    LCD_FillRect(0U,   (uint8_t)(FFT_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_LIGHTGREY);
    LCD_FillRect(32U,  (uint8_t)(FFT_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_DARKGREY);
    LCD_FillRect(64U,  (uint8_t)(FFT_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_LIGHTGREY);
    LCD_FillRect(96U,  (uint8_t)(FFT_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_DARKGREY);
    LCD_FillRect(127U, (uint8_t)(FFT_AXIS_LINE_Y + 1U), 1U, 2U, COLOR_LIGHTGREY);

    /* 0, Fmax/2 (centered around x=64), Fmax (right-aligned) */
    LCD_draw_string(0U, FFT_AXIS_TXT_Y, "0", COLOR_LIGHTGREY, COLOR_BLACK, 1U);

    uint16_t mid_px = (uint16_t)(strlen(cfg->mid_lbl) * 6U);
    uint16_t mid_x  = (mid_px < 128U) ? (uint16_t)(64U - (mid_px / 2U)) : 40U;
    LCD_draw_string(mid_x, FFT_AXIS_TXT_Y, cfg->mid_lbl, COLOR_LIGHTGREY, COLOR_BLACK, 1U);

    uint16_t max_px = (uint16_t)(strlen(cfg->max_lbl) * 6U);
    uint16_t max_x  = (max_px < 128U) ? (uint16_t)(128U - max_px) : 96U;
    LCD_draw_string(max_x, FFT_AXIS_TXT_Y, cfg->max_lbl, COLOR_LIGHTGREY, COLOR_BLACK, 1U);

    /* Footer divider & controls hint */
    LCD_FillRect(0U, FFT_FOOTER_LINE_Y, NV3029_WIDTH, 1U, COLOR_DARKGREY);
#if FFT_USE_PGA
    LCD_draw_string(7U, FFT_FOOTER_TXT_Y, "1:Rng 2:Gain 3:Exit", COLOR_DARKGREY, COLOR_BLACK, 1U);
#else
    LCD_draw_string(10U, FFT_FOOTER_TXT_Y, "1:Rng 2:Pin 3:Exit", COLOR_DARKGREY, COLOR_BLACK, 1U);
#endif
}

static void fft_draw_peak_caret(uint8_t new_x)
{
    if (s_prev_caret_x == new_x) {
        return;
    }

    spi1_config(false);
    LCD_cs_low();

    /* Erase old 3x3 caret if previously drawn */
    if (s_prev_caret_x < FFT_BINS) {
        uint8_t x0 = (s_prev_caret_x > 0U) ? (uint8_t)(s_prev_caret_x - 1U) : 0U;
        uint8_t x1 = (s_prev_caret_x < 127U) ? (uint8_t)(s_prev_caret_x + 1U) : 127U;
        LCD_SetWindow(x0, FFT_CARET_Y, x1, (uint8_t)(FFT_CARET_Y + 2U));
        fft_spi1_fill_pixels(COLOR_BLACK, (uint16_t)((x1 - x0 + 1U) * 3U));
    }

    /* Draw new inverted triangle caret pointing down at dominant peak column */
    if (new_x < FFT_BINS) {
        uint8_t x0 = (new_x > 0U) ? (uint8_t)(new_x - 1U) : 0U;
        uint8_t x1 = (new_x < 127U) ? (uint8_t)(new_x + 1U) : 127U;
        LCD_SetWindow(x0, FFT_CARET_Y, x1, FFT_CARET_Y);
        fft_spi1_fill_pixels(COLOR_YELLOW, (uint16_t)(x1 - x0 + 1U));
        fft_draw_vline_fast(new_x, (uint8_t)(FFT_CARET_Y + 1U), (uint8_t)(FFT_CARET_Y + 2U), COLOR_YELLOW);
    }

    LCD_cs_high();
    s_prev_caret_x = new_x;
}

static void fft_draw_peak_readout(uint32_t pk1_hz, bool pk1_valid,
                                  uint32_t pk2_hz, bool pk2_valid)
{
    char line[28];

    if (!pk1_valid) {
        snprintf(line, sizeof(line), "PK: ---              ");
    } else if (pk2_valid) {
        char f1[10], f2[10];
        fft_format_freq(f1, sizeof(f1), pk1_hz, true);
        fft_format_freq(f2, sizeof(f2), pk2_hz, true);
        snprintf(line, sizeof(line), "P1:%-6s P2:%-7s", f1, f2);
    } else {
        char f1[12];
        fft_format_freq(f1, sizeof(f1), pk1_hz, false);
        snprintf(line, sizeof(line), "PK: %-17s", f1);
    }

    line[21] = '\0'; /* Clamp strictly to 21 chars (126 px) */
    LCD_draw_string(2U, FFT_PEAK_TXT_Y + 1U, line,
                    pk1_valid ? COLOR_WHITE : COLOR_DARKGREY, COLOR_BLACK, 1U);
}

static void fft_clear_graph(void)
{
    memset(fft_buf_prev_bar(), 0, FFT_BINS);
    memset(fft_buf_peak_bar(), 0, FFT_BINS);
#if FFT_NR_ENABLE
    memset(s_smooth_mag, 0, sizeof(s_smooth_mag));
    s_noise_floor = 0U;
    s_nr_primed   = false;
#endif
    s_prev_caret_x = 0xFFU;
    LCD_FillRect(0U, FFT_CARET_Y, NV3029_WIDTH, (uint8_t)(FFT_GRAPH_H + 3U), COLOR_BLACK);
}

/* ============================================================================
 * Public Control & Frame Loop
 * ============================================================================ */

void FFTAnalyzer_Enter(void)
{
    if (s_active) {
        return;
    }

    /* Safety: guarantee MOSFETs (TV1/TV2) and manual GPIOs are OFF */
    Settings_ApplyOutputsOff();

    s_active        = true;
    s_prev_caret_x  = 0xFFU;
    s_last_decay_ms = Button_GetTicks();
    s_last_txt_ms   = 0U;

    fft_config_input_pin_enter();

    LCD_fill_screen(COLOR_BLACK);
    fft_draw_header();
    fft_draw_peak_readout(0UL, false, 0UL, false);
    fft_clear_graph();
    fft_draw_axis_and_footer();

    SleepWake_ResetTimer();
}

void FFTAnalyzer_Exit(void)
{
    if (!s_active) {
        return;
    }

    fft_restore_hardware_exit();
    s_active = false;

    LCD_fill_screen(COLOR_BLACK);
    SleepWake_ResetTimer();
}

bool FFTAnalyzer_IsActive(void)
{
    return s_active;
}

void FFTAnalyzer_NextRange(void)
{
    if (!s_active) {
        return;
    }

    s_range_idx = (uint8_t)((s_range_idx + 1U) % FFT_RANGE_COUNT);
    s_last_txt_ms = 0U;
    fft_draw_header();
    fft_draw_peak_readout(0UL, false, 0UL, false);
    fft_clear_graph();
    fft_draw_axis_and_footer();
    SleepWake_ResetTimer();
}

void FFTAnalyzer_SecondaryAction(void)
{
    if (!s_active) {
        return;
    }

#if FFT_USE_PGA
    uint8_t next_idx = (uint8_t)((s_pga_idx + 1U) % 6U);
    fft_pga_apply(next_idx);
    s_last_txt_ms = 0U;
    fft_draw_header();
    fft_draw_peak_readout(0UL, false, 0UL, false);
    fft_clear_graph();
#else
    /* Safely restore previous pin before switching to the next analog input pin */
    fft_pin_deactivate(s_active_pin_id);
    s_pin_cycle_idx = (uint8_t)((s_pin_cycle_idx + 1U) % FFT_PIN_CYCLE_COUNT);
    fft_pin_activate(k_fft_pin_cycle[s_pin_cycle_idx]);
    s_last_txt_ms = 0U;
    fft_draw_header();
    fft_draw_peak_readout(0UL, false, 0UL, false);
    fft_clear_graph();
#endif
    SleepWake_ResetTimer();
}

void FFTAnalyzer_PrepareForTelemetry(void)
{
    if (!s_active) {
        return;
    }
    /* Restore adc.c's expected 8 MHz ADC clock before VoltageMonitor_UpdateReadings() */
    ADC_ConfigClk(ADC_CTRL3_CKMOD_AHB, RCC_ADCHCLK_DIV6);
}

void FFTAnalyzer_Update(void)
{
    if (!s_active) {
        return;
    }

    int16_t  *samples  = fft_buf_samples();
    uint16_t *mag      = fft_buf_mag();
    uint8_t  *prev_bar = fft_buf_prev_bar();
    uint8_t  *peak_bar = fft_buf_peak_bar();

    /* 1. Capture 256 timed ADC samples and compute 256-point Q15 Real FFT */
    fft_capture_samples(samples);
    uint8_t extra_shift = fft_compute_q15_256(samples, mag);
    uint8_t norm_shift  = (uint8_t)(4U - extra_shift);

#if FFT_NR_ENABLE
    /* 1b. Apply lightweight EMA smoothing & adaptive lower-quartile noise-floor gate */
    fft_nr_apply(mag, norm_shift);
    uint8_t disp_shift = 1U; /* mag[k] is now in (m_norm >> 1) scale */
    const uint16_t *interp_src = s_smooth_mag;
#else
    uint8_t disp_shift = norm_shift;
    const uint16_t *interp_src = mag;
#endif

    /* 2. Locate dominant peak (bins 1..127) and well-separated 2nd peak */
    uint8_t  pk1_bin = 0U;
    uint32_t pk1_mag = 0UL;
    for (uint8_t k = 1U; k < FFT_BINS; k++) {
        uint32_t m = ((uint32_t)mag[k]) << disp_shift;
        if (m > pk1_mag) {
            pk1_mag = m;
            pk1_bin = k;
        }
    }

    uint8_t  pk2_bin = 0U;
    uint32_t pk2_mag = 0UL;
    if (pk1_mag >= FFT_PEAK_MIN_MAG) {
        for (uint8_t k = 1U; k < FFT_BINS; k++) {
            uint8_t dist = (k > pk1_bin) ? (uint8_t)(k - pk1_bin) : (uint8_t)(pk1_bin - k);
            if (dist < FFT_PEAK2_MIN_SEP) {
                continue;
            }
            /* Require local maximum so skirts of pk1 are ignored */
            if ((k > 1U) && (mag[k] < mag[k - 1U])) continue;
            if ((k < (FFT_BINS - 1U)) && (mag[k] < mag[k + 1U])) continue;

            uint32_t m = ((uint32_t)mag[k]) << disp_shift;
            if (m > pk2_mag) {
                pk2_mag = m;
                pk2_bin = k;
            }
        }
    }

    /* 3. Peak-hold decay cadence (~1 px every 45 ms for smooth visual decay) */
    uint32_t now_ms = Button_GetTicks();
    bool do_decay = false;
    if ((now_ms - s_last_decay_ms) >= 45U) {
        s_last_decay_ms = now_ms;
        do_decay = true;
    }

    /* 4. Differential column-by-column TFT redraw (only changed bar/peak pixels) */
    spi1_config(false);
    LCD_cs_low();

    for (uint8_t x = 0U; x < FFT_BINS; x++) {
        uint32_t m_norm   = ((uint32_t)mag[x]) << disp_shift;
        uint8_t  new_h    = fft_mag_to_bar_height(m_norm);
        uint8_t  old_h    = prev_bar[x];
        uint8_t  old_peak = peak_bar[x];
        uint8_t  new_peak = old_peak;

        if (new_h >= new_peak) {
            new_peak = new_h;
        } else if (do_decay && (new_peak > 0U)) {
            new_peak--;
        }

        /* Erase old peak dot if it moved above the new bar */
        if ((old_peak > 0U) && (old_peak != new_peak) && (old_peak > new_h)) {
            uint8_t py = (uint8_t)(FFT_GRAPH_Y_BOT + 1U - old_peak);
            fft_draw_vline_fast(x, py, py, COLOR_BLACK);
        }

        /* Update only the changed vertical bar delta */
        if (new_h > old_h) {
            /* If old peak sat on top of old_h, repaint that 1 px to bar color too */
            uint8_t grow_from = ((old_peak == old_h) && (old_h > 0U)) ? (uint8_t)(old_h - 1U) : old_h;
            fft_draw_bar_growth(x, grow_from, new_h);
        } else if (new_h < old_h) {
            uint8_t y0 = (uint8_t)(FFT_GRAPH_Y_BOT + 1U - old_h);
            uint8_t y1 = (uint8_t)(FFT_GRAPH_Y_BOT - new_h);
            fft_draw_vline_fast(x, y0, y1, COLOR_BLACK);
        }

        /* Draw peak-hold marker dot (1 px white cap) */
        if ((new_peak > 0U) && ((new_peak != old_peak) || (new_peak <= old_h) || (new_peak <= new_h))) {
            uint8_t py = (uint8_t)(FFT_GRAPH_Y_BOT + 1U - new_peak);
            fft_draw_vline_fast(x, py, py, COLOR_WHITE);
        }

        prev_bar[x] = new_h;
        peak_bar[x] = new_peak;
    }

    LCD_cs_high();

    /* 5. Update peak caret & numeric frequency readout (~120 ms text throttle for readability) */
    bool pk1_valid = (pk1_mag >= FFT_PEAK_MIN_MAG);
    bool pk2_valid = pk1_valid && (pk2_mag >= FFT_PEAK_MIN_MAG) && (pk2_mag >= (pk1_mag >> 3));

    fft_draw_peak_caret(pk1_valid ? pk1_bin : 0xFFU);

    if ((s_last_txt_ms == 0U) || ((now_ms - s_last_txt_ms) >= 120U)) {
        s_last_txt_ms = now_ms;
        uint32_t fs_hz  = k_fft_ranges[s_range_idx].fs_hz;
        uint32_t pk1_hz = pk1_valid ? fft_interp_peak_hz(interp_src, pk1_bin, fs_hz) : 0UL;
        uint32_t pk2_hz = pk2_valid ? fft_interp_peak_hz(interp_src, pk2_bin, fs_hz) : 0UL;
        fft_draw_peak_readout(pk1_hz, pk1_valid, pk2_hz, pk2_valid);
    }
}

uint8_t FFTAnalyzer_GetCurrentRangeIdx(void)
{
    return s_range_idx;
}

bool FFTAnalyzer_RunOneShot(uint8_t pin_id, uint8_t range_idx, FftOneShotInfo_t *out)
{
    if (!out || pin_id > (uint8_t)FFT_INPUT_PB2 || range_idx >= FFT_RANGE_COUNT) {
        return false;
    }

    uint8_t saved_pin   = s_active_pin_id;
    uint8_t saved_range = s_range_idx;
    bool    was_active  = s_active;

    /* Shut off MOSFETs and clamp PB8 LOW while TIM1 runs the capture */
    Settings_ApplyOutputsOff();
    TIM_EnableCtrlPwmOutputs(TIM1, DISABLE);
    TIM_Enable(TIM1, DISABLE);

    GPIO_InitType gpio_init;
    GPIO_InitStruct(&gpio_init);
    gpio_init.Pin       = GPIO_PIN_8;
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    GPIO_InitPeripheral(GPIOB, &gpio_init);
    GPIO_ResetBits(GPIOB, GPIO_PIN_8);

    if (was_active && saved_pin != pin_id) {
        fft_pin_deactivate(saved_pin);
    }

    s_range_idx = range_idx;
    fft_pin_activate(pin_id);

    int16_t  *samples = fft_buf_samples();
    uint16_t *mag     = fft_buf_mag();

    fft_capture_samples(samples);
    uint8_t extra_shift = fft_compute_q15_256(samples, mag);
    uint8_t norm_shift  = (uint8_t)(4U - extra_shift);

    /* Normalize into uniform (m_norm >> 1) 16-bit scale across all block shifts */
    for (uint8_t k = 0U; k < FFT_BINS; k++) {
        uint32_t scaled = (((uint32_t)mag[k]) << norm_shift) >> 1;
        mag[k] = (scaled > 65535UL) ? 65535U : (uint16_t)scaled;
    }

    /* Detect dominant & secondary peaks using exact same criteria as live mode */
    uint8_t  pk1_bin = 0U;
    uint32_t pk1_mag = 0UL;
    for (uint8_t k = 1U; k < FFT_BINS; k++) {
        uint32_t m = ((uint32_t)mag[k]) << 1;
        if (m > pk1_mag) {
            pk1_mag = m;
            pk1_bin = k;
        }
    }

    uint8_t  pk2_bin = 0U;
    uint32_t pk2_mag = 0UL;
    if (pk1_mag >= FFT_PEAK_MIN_MAG) {
        for (uint8_t k = 1U; k < FFT_BINS; k++) {
            uint8_t dist = (k > pk1_bin) ? (uint8_t)(k - pk1_bin) : (uint8_t)(pk1_bin - k);
            if (dist < FFT_PEAK2_MIN_SEP) continue;
            if ((k > 1U) && (mag[k] < mag[k - 1U])) continue;
            if ((k < (FFT_BINS - 1U)) && (mag[k] < mag[k + 1U])) continue;
            uint32_t m = ((uint32_t)mag[k]) << 1;
            if (m > pk2_mag) {
                pk2_mag = m;
                pk2_bin = k;
            }
        }
    }

    uint32_t fs_hz     = k_fft_ranges[range_idx].fs_hz;
    bool     pk1_valid = (pk1_mag >= FFT_PEAK_MIN_MAG);
    bool     pk2_valid = pk1_valid && (pk2_mag >= FFT_PEAK_MIN_MAG) && (pk2_mag >= (pk1_mag >> 3));

    out->pin_name  = fft_active_pin_name();
    out->pin_id    = pin_id;
    out->range_idx = range_idx;
    out->fs_hz     = fs_hz;
    out->fmax_hz   = fs_hz >> 1;
    out->pk1_hz    = pk1_valid ? fft_interp_peak_hz(mag, pk1_bin, fs_hz) : 0UL;
    out->pk2_hz    = pk2_valid ? fft_interp_peak_hz(mag, pk2_bin, fs_hz) : 0UL;
    out->bins      = mag;

    /* Restore hardware cleanly */
    fft_pin_deactivate(pin_id);
    s_range_idx = saved_range;
    if (was_active) {
        fft_pin_activate(saved_pin);
    } else {
        s_active_pin_id = saved_pin;
        TIM_Enable(TIM1, DISABLE);
        MosfetPWM_Init();
        ADC_ConfigClk(ADC_CTRL3_CKMOD_AHB, RCC_ADCHCLK_DIV6);
    }

    return true;
}
