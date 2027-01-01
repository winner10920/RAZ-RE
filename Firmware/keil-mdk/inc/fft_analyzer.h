/**
 * @file fft_analyzer.h
 * @brief Standalone 256-point Real-Packed Q15 Fixed-Point FFT Spectrum Analyzer
 *        for Nations Tech N32G031K8 (XD0011 128x160 TFT board)
 *
 * ============================================================================
 *  XD0011 ANALOG INPUT PIN & N32G031 OPAMP/PGA HARDWARE AUDIT TABLE
 * ============================================================================
 *  Verified directly against:
 *    - n32g031_opamp.h / n32g031_adc.h
 *    - EN_UM_N32G031 Series User Manual V2.2.0 (Ch. 15 ADC, Ch. 22 OPAMP p.536-543)
 *    - EN_DS_N32G031 Series Datasheet V1.3.0 (Table 3-1 QFN32 p.32-33, Table 4-36 p.63-64)
 *    - SDK example OpaAdByTim/src/main.c
 *
 *  CRITICAL N32G031 OPAMP / PA6 FINDING ON XD0011:
 *    On N32G031, the internal OPAMP output (OPAMP_VOUT) is HARDWIRED to BOTH
 *    internal ADC_CH_6 AND physical pin PA6. Register OPAMP_CS (UM p.541-542)
 *    has NO output-disconnect / internal-only routing bit (only EN, MOD[1:0],
 *    PGAGAN[2:0], VMSEL[1:0], VPSEL[2:0], TCMEN, VMSSEL, VPSSEL).
 *    On an unmodified XD0011 PCB, PA6 drives the LCD backlight via TIM3_CH1
 *    (AF2, 20 kHz active-LOW PWM):
 *      - Enabling OPAMP while PA6 is in AF2 (TIM3_CH1) causes bus contention
 *        and injects 20 kHz rail-to-rail PWM square waves onto ADC_CH_6.
 *      - Switching PA6 to GPIO_MODE_ANALOG breaks LCD backlight PWM control
 *        and loads OPAMP_VOUT (0.5 mA max, R_LOAD >= 10 kOhm required) with
 *        the external backlight circuit.
 *    Therefore, FFT_USE_PGA defaults to 0 (direct ADC input on PA0) for
 *    conflict-free operation on stock XD0011 boards. Set FFT_USE_PGA to 1 ONLY
 *    if you have hardware-modified PA6 (isolated/rerouted the LCD backlight).
 *
 *  AVAILABLE ANALOG INPUT OPTIONS ON XD0011 (selectable via FFT_INPUT_PIN_SELECT):
 *  +--------------+----------+------------------------------+----------------------------------------------+
 *  | Option Macro | Pin / Ch | Internal OPAMP/PGA Support   | XD0011 Hardware Caveats & Signal Conditioning|
 *  +--------------+----------+------------------------------+----------------------------------------------+
 *  | FFT_INPUT_PA0| PA0      | YES: OPAMP_CS_VPSEL_PA0      | [RECOMMENDED DEFAULT] Spare analog pin       |
 *  | (DEFAULT)    | ADC_CH_0 | (VPSEL=001 -> VOUT=PA6/CH6)  | (QFN32 pin 6, already ANALOG at boot).       |
 *  |              |          | *PA6 backlight conflict if   | Direct 0..VDD (~3.0 V) unattenuated input.   |
 *  |              |          |  FFT_USE_PGA=1 on stock PCB. | AC signals MUST be AC-coupled & biased to    |
 *  |              |          |                              | VDD/2 (~1.5 V). Fine wire to pin 6 if no pad.|
 *  +--------------+----------+------------------------------+----------------------------------------------+
 *  | FFT_INPUT_PA1| PA1      | YES: OPAMP_CS_VPSEL_PA1      | TV1_SENSE (Coil 1 pad): easy solder access!  |
 *  |              | ADC_CH_1 | (VPSEL=010 -> VOUT=PA6/CH6)  | Onboard 1:1 resistor divider (0.5x gain,     |
 *  |              |          | *Same PA6 conflict if PGA=1. | accepts up to ~6.0 V peak before clipping).  |
 *  |              |          |                              | TV1 MOSFET (PA5) is forced OFF in FFT mode.  |
 *  |              |          |                              | Bias bipolar AC signals to ~3.0 V at pad.    |
 *  +--------------+----------+------------------------------+----------------------------------------------+
 *  | FFT_INPUT_PA2| PA2      | NO (VM only: VMSEL_PA2=00)   | TV2_SENSE (Coil 2 pad): easy solder access!  |
 *  |              | ADC_CH_2 | Cannot drive PGA VP input.   | Onboard 1:1 resistor divider (0.5x gain,     |
 *  |              |          |                              | up to ~6.0 V peak). TV2 MOSFET (PB8) is      |
 *  |              |          |                              | forced OFF in FFT mode.                      |
 *  +--------------+----------+------------------------------+----------------------------------------------+
 *  | FFT_INPUT_PA3| PA3      | NO (not wired to OPAMP;      | MIC (directional capacitive pressure switch).|
 *  |              | ADC_CH_3 | COMP_INP only).              | Stock capsule is a DIGITAL switch, NOT an    |
 *  |              |          |                              | analog mic! Desolder capsule to gain a clean |
 *  |              |          |                              | 3-pad VDD/GND/PA3 analog header (0..3.0 V).  |
 *  |              |          |                              | EXTI3 is masked & restored automatically.    |
 *  +--------------+----------+------------------------------+----------------------------------------------+
 *  | FFT_INPUT_PA4| PA4      | YES: OPAMP_CS_VPSEL_PA4      | Spare / NC GPIO (QFN32 pin 10). Normally     |
 *  |              | ADC_CH_4 | (VPSEL=011 -> VOUT=PA6/CH6)  | OUTPUT_PP LOW (GPIO_PA4); switched to ANALOG |
 *  |              |          | *Same PA6 conflict if PGA=1. | on entry (driven LOW first per Errata 4.1)   |
 *  |              |          |                              | and restored to OUTPUT_PP LOW on exit.       |
 *  +--------------+----------+------------------------------+----------------------------------------------+
 *  | FFT_INPUT_PB2| PB2      | NO (VM only: VMSEL_PB2=11)   | BATT_V_DIV (1:1 battery divider, gated by    |
 *  |              | ADC_CH_10| Cannot drive PGA VP input.   | PA12 BATT_DIV_EN / Q5 high-side switch).     |
 *  |              |          |                              | PA12 stays HIGH in FFT mode. Zero-solder way |
 *  |              |          |                              | to inspect battery / charger switching ripple|
 *  +--------------+----------+------------------------------+----------------------------------------------+
 *
 *  UNAVAILABLE ADC-CAPABLE PINS ON N32G031K8 / XD0011 (DO NOT USE):
 *    - PA5  (ADC_CH_5,  OPAMP_VM):  Occupied by TV1 MOSFET gate (TIM8_CH1, AF3).
 *    - PA6  (ADC_CH_6,  OPAMP_VOUT):Occupied by LCD_BACKLIGHT 20 kHz PWM (TIM3_CH1, AF2).
 *    - PA7  (ADC_CH_7,  OPAMP_VP):  Occupied by tactile BUTTON (active-LOW, EXTI7).
 *    - PB0  (ADC_CH_8,  OPAMP_VP):  Occupied by LP4086_ISET charger control.
 *    - PB1  (ADC_CH_9,  OPAMP_VM):  Occupied by LP4086_CHRG charger status (EXTI1).
 *    - PB10 (ADC_CH_11), PF0 (VPSEL=000), PB14 (VPSEL=110): Not bonded on QFN32 4x4.
 *
 *  GENERAL SIGNAL CONDITIONING NOTE (ALL PINS):
 *    N32G031 ADC inputs accept 0 V to VDDA (~3.0 V) ONLY. Driving below -0.3 V
 *    injects negative substrate current and corrupts ADC accuracy (Datasheet
 *    Table 4-34 note 1). For bipolar AC signals (audio, function generator),
 *    AC-couple through a series capacitor (e.g. 1-10 uF) into a 10 kOhm / 10 kOhm
 *    VDD/2 (~1.5 V) resistive bias divider with optional Schottky clamp diodes.
 * ============================================================================
 */

#ifndef __FFT_ANALYZER_H__
#define __FFT_ANALYZER_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Compile-Time Analog Input & Internal PGA Configuration
 * ============================================================================ */

#define FFT_INPUT_PA0           0   /* PA0  (ADC_CH_0)  - Spare analog [DEFAULT]       */
#define FFT_INPUT_PA1           1   /* PA1  (ADC_CH_1)  - TV1_SENSE (1:1 divider)      */
#define FFT_INPUT_PA2           2   /* PA2  (ADC_CH_2)  - TV2_SENSE (1:1 divider)      */
#define FFT_INPUT_PA3           3   /* PA3  (ADC_CH_3)  - MIC pad (desolder capsule)   */
#define FFT_INPUT_PA4           4   /* PA4  (ADC_CH_4)  - Spare GPIO_PA4               */
#define FFT_INPUT_PB2           5   /* PB2  (ADC_CH_10) - BATT_V_DIV (PA12-gated 1:1)  */

/** Select active analog input pin (see hardware audit table above) */
#ifndef FFT_INPUT_PIN_SELECT
#define FFT_INPUT_PIN_SELECT    FFT_INPUT_PA0
#endif

/**
 * Default runtime pin cycle list for 2x short press when FFT_USE_PGA == 0.
 * Override at compile time to customize the cycle order or subset of pins.
 */
#ifndef FFT_PIN_CYCLE_LIST
#define FFT_PIN_CYCLE_LIST      FFT_INPUT_PA0, FFT_INPUT_PA1, FFT_INPUT_PA2, \
                                FFT_INPUT_PA3, FFT_INPUT_PA4, FFT_INPUT_PB2
#endif

/**
 * Enable N32G031 internal OPAMP PGA (2x/4x/8x/16x/32x -> ADC_CH_6).
 * Keep 0 on stock XD0011 boards because OPAMP_VOUT is hardwired to PA6
 * (LCD_BACKLIGHT TIM3_CH1). Set to 1 ONLY on PA6-modified hardware and only
 * with VP-capable pins (FFT_INPUT_PA0, FFT_INPUT_PA1, or FFT_INPUT_PA4).
 */
#ifndef FFT_USE_PGA
#define FFT_USE_PGA             0
#endif

/** Default PGA gain when FFT_USE_PGA == 1: 1 (direct bypass), 2, 4, 8, 16, or 32 */
#ifndef FFT_PGA_DEFAULT_GAIN
#define FFT_PGA_DEFAULT_GAIN    1
#endif

/* ============================================================================
 * Lightweight Noise Reduction Configuration (EMA + Adaptive Noise Floor)
 * ============================================================================ */

/** Enable temporal EMA bin smoothing and adaptive noise-floor gating (1=ON, 0=OFF) */
#ifndef FFT_NR_ENABLE
#define FFT_NR_ENABLE           1
#endif

/**
 * Temporal EMA shift factor (alpha = 1 / (1 << FFT_NR_EMA_SHIFT)):
 *   0 = disable temporal EMA (raw frame magnitudes)
 *   1 = 50/50 EMA:   (smooth + raw) >> 1      (fastest transient response)
 *   2 = 75/25 EMA:   (3 * smooth + raw) >> 2  [DEFAULT: smooth & snappy]
 *   3 = 87.5/12.5:   (7 * smooth + raw) >> 3  (heavier smoothing)
 */
#ifndef FFT_NR_EMA_SHIFT
#define FFT_NR_EMA_SHIFT        2U
#endif

/**
 * Adaptive noise-floor gate multiplier in Q2 fixed-point (units of 0.25x):
 *   0 = disable adaptive floor subtraction (EMA smoothing only)
 *   4 = 1.00x estimated lower-quartile noise floor
 *   6 = 1.50x estimated lower-quartile noise floor [DEFAULT]
 *   8 = 2.00x estimated lower-quartile noise floor (stronger squelch)
 */
#ifndef FFT_NR_FLOOR_MULT_Q2
#define FFT_NR_FLOOR_MULT_Q2    6U
#endif

/** Temporal EMA shift for the adaptive noise-floor tracker (default 2 = 75/25) */
#ifndef FFT_NR_FLOOR_EMA_SHIFT
#define FFT_NR_FLOOR_EMA_SHIFT  2U
#endif

/* Compile-time validation of pin + PGA combination */
#if FFT_USE_PGA
  #if (FFT_INPUT_PIN_SELECT != FFT_INPUT_PA0) && \
      (FFT_INPUT_PIN_SELECT != FFT_INPUT_PA1) && \
      (FFT_INPUT_PIN_SELECT != FFT_INPUT_PA4)
    #error "FFT_USE_PGA=1 requires an OPAMP non-inverting VP pin (PA0, PA1, or PA4)."
  #endif
#endif

/* ============================================================================
 * FFT Parameters & Public API
 * ============================================================================ */

#define FFT_SIZE                256U    /* Real-packed 256-point Q15 FFT */
#define FFT_BINS                128U    /* 128 positive bins = 1 px/bin across 128 px TFT */
#define FFT_RANGE_COUNT         8U      /* 1k, 2.5k, 5k, 10k, 20k, 50k, 100k, 200k Hz */

/**
 * @brief Enter FFT Spectrum Analyzer mode.
 *        Shuts off MOSFET outputs (TV1/TV2), configures input pin / TIM1 / ADC
 *        (and OPAMP PGA if FFT_USE_PGA == 1), and draws the static UI frame.
 */
void FFTAnalyzer_Enter(void);

/**
 * @brief Exit FFT Spectrum Analyzer mode cleanly.
 *        Disables OPAMP (if used), stops TIM1, restores MOSFET PWM, ADC clock,
 *        borrowed GPIO/EXTI state, and PA6 backlight (if PGA was active).
 */
void FFTAnalyzer_Exit(void);

/**
 * @brief Query whether FFT Spectrum Analyzer mode is currently active.
 */
bool FFTAnalyzer_IsActive(void);

/**
 * @brief Capture one timed 256-sample block, run the Q15 FFT, detect peaks,
 *        and perform incremental/differential spectrum rendering on the TFT.
 *        Call repeatedly from mainScreen() while FFTAnalyzer_IsActive() is true.
 */
void FFTAnalyzer_Update(void);

/**
 * @brief Cycle to the next frequency span (1x short click in FFT mode).
 */
void FFTAnalyzer_NextRange(void);

/**
 * @brief Secondary action (2x short click in FFT mode):
 *        - When FFT_USE_PGA == 1: cycles PGA gain (1x/2x/4x/8x/16x/32x)
 *        - When FFT_USE_PGA == 0: cycles analog input pin (FFT_PIN_CYCLE_LIST:
 *          PA0 -> PA1 -> PA2 -> PA3 -> PA4 -> PB2), safely managing EXTI3/PA4/PA12
 */
void FFTAnalyzer_SecondaryAction(void);

/**
 * @brief Temporarily restore standard 8 MHz ADC clock before periodic
 *        VoltageMonitor_UpdateReadings() so battery/VDD telemetry stays accurate.
 */
void FFTAnalyzer_PrepareForTelemetry(void);

typedef struct {
    const char     *pin_name;   /* "PA0".."PB2" */
    uint8_t         pin_id;     /* FFT_INPUT_PA0..FFT_INPUT_PB2 */
    uint8_t         range_idx;  /* 0..FFT_RANGE_COUNT-1 */
    uint32_t        fs_hz;      /* Sampling frequency (Hz) */
    uint32_t        fmax_hz;    /* Nyquist frequency (fs_hz / 2) */
    uint32_t        pk1_hz;     /* Dominant peak Hz (0 if below noise floor) */
    uint32_t        pk2_hz;     /* Secondary peak Hz (0 if none) */
    const uint16_t *bins;       /* Pointer to 128 normalized bin magnitudes in buffer[] */
} FftOneShotInfo_t;

/**
 * @brief Perform a single deterministic 256-point Q15 FFT capture on any supported
 *        analog pin/range and restore MOSFET/TIM1/ADC/GPIO state cleanly.
 *        Stores 128 normalized bin magnitudes in nv3029.c's shared buffer[] and
 *        populates *out (zero extra SRAM).
 */
bool    FFTAnalyzer_RunOneShot(uint8_t pin_id, uint8_t range_idx, FftOneShotInfo_t *out);
uint8_t FFTAnalyzer_GetCurrentRangeIdx(void);

#ifdef __cplusplus
}
#endif

#endif /* __FFT_ANALYZER_H__ */
