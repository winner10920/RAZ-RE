/**
 * @file tdr.h
 * @brief Standalone Equivalent-Time Sampling (ETS) Time Domain Reflectometer (TDR)
 *        for Nations Tech N32G031K8 (XD0011 128x160 TFT board)
 *
 * ============================================================================
 *  TDR HARDWARE TX/RX MODES (selectable at runtime via 4x short click)
 * ============================================================================
 *  1. TDR_MODE_COIL [DEFAULT] — TV2 (PB8 / TIM1_CH3) TX -> TV1 (PA1 / ADC_CH_1) RX
 *     - TV1 MOSFET (PA5) is forced OFF (input Hi-Z, TIM8 disabled).
 *     - TV2 MOSFET (PB8, TIM1_CH3 AF5) emits a hardware-timed 10 kHz pulse train
 *       (PSC = 0 @ 48 MHz = 20.833 ns/tick, ARR = 4799, pulse width = 640 ticks
 *       = 13.33 us, 13.3% duty cycle <= 15% safety cap).
 *     - TIM1_CH1 (internal OC1REF, PWM Mode 2, no external pin) triggers ADC
 *       conversion via hardware ADC_EXT_TRIGCONV_T1_CC1 at exact 1-clock
 *       (20.833 ns) ETS delay offsets -> zero software jitter!
 *     - PA1 (TV1_SENSE, ADC_CH_1) samples the cable launch/reflection junction
 *       through the onboard 1:1 divider (accepts up to ~6.0 V peak).
 *     - External wiring: TV2 pad -> R_s (50-100 Ohm series) -> Cable (+) & TV1 pad
 *       (with optional 1-10 kOhm bleed resistor from TV1 pad to GND so the line
 *       discharges crisply between pulses).
 *
 *  2. TDR_MODE_FAST — PA4 TX -> PA0 (ADC_CH_0) RX
 *     - TV1 (PA5) and TV2 (PB8) MOSFETs are both forced OFF (OUTPUT_PP LOW).
 *     - PA4 is driven OUTPUT_PP at GPIO_SPEED_HIGH (fast 3.0 V push-pull edge
 *       that actively drives both HIGH and LOW) through an external 50-100 Ohm
 *       series resistor into PA0 (ADC_CH_0) and the cable under test.
 *     - Pulse launch is synchronized to TIM1_CC1 -> ADC_EXT_TRIGCONV_T1_CC1
 *       inside a short (< 15 us) IRQ-masked window for deterministic 20.833 ns
 *       ETS stepping with < 10% duty cycle.
 *     - PA4 is ALWAYS restored to OUTPUT_PP LOW on mode switch or exit.
 *
 *  ADC Aperture Note (N32G031):
 *     Verified against n32g031_adc.h: the shortest valid N32G031 ADC sampling
 *     time is ADC_SAMP_TIME_6CYCLES5 (6.5 cycles) and maximum valid ADCCLK
 *     prescaler from 48 MHz HCLK is RCC_ADCHCLK_DIV3 (16 MHz <= 18 MHz spec).
 *
 *  Entry: 4x consecutive 2-second holds from Main Dashboard.
 *  Controls:
 *     - 1x short click : Cycle Distance/Time Range (2x Zoom, 1t/px, 2t/px, 4t/px)
 *     - 2x short click : Cycle Velocity Factor (0.66 -> 0.70 -> 0.78 -> 0.85)
 *     - 3x short click : Exit TDR cleanly back to Main Dashboard
 *     - 4x short click : Toggle TX/RX Hardware Mode (COIL: TV2->TV1 <-> FAST: PA4->PA0)
 *     - Long press     : Run ZERO calibration (locks open-lead baseline[] & t0)
 * ============================================================================
 */

#ifndef __TDR_H__
#define __TDR_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Compile-Time Configuration Macros
 * ============================================================================ */

#define TDR_MODE_COIL           0U  /* TV2 (PB8/TIM1_CH3) TX -> PA1 (TV1_SENSE) RX [DEFAULT] */
#define TDR_MODE_FAST           1U  /* PA4 (OUTPUT_PP HIGH) TX -> PA0 (ADC_CH_0) RX          */

#ifndef TDR_DEFAULT_HW_MODE
#define TDR_DEFAULT_HW_MODE     TDR_MODE_COIL
#endif

/** Number of ETS pulses averaged per horizontal bin (power of 2: 8 or 16) */
#ifndef TDR_AVG_PULSES
#define TDR_AVG_PULSES          8U
#endif

/** TIM1 ETS timing parameters @ 48 MHz (20.833 ns/tick) */
#define TDR_TIM1_CLK_HZ         48000000UL
#define TDR_TIM1_ARR            4799U   /* 4800 ticks = 100.0 us period (10.0 kHz PRF) */
#define TDR_PULSE_TICKS         640U    /* 13.33 us pulse width (13.3% duty <= 15%)    */
#define TDR_LAUNCH_TICK         (TDR_TIM1_ARR + 1U - TDR_PULSE_TICKS) /* 4160          */
#define TDR_PRE_LAUNCH_BINS     8U      /* Visible 0 V baseline before launch step     */

#define TDR_TRACE_MAX_PTS       128U
#define TDR_RANGE_COUNT         4U      /* 2x Zoom (64pt), 1t/px, 2t/px, 4t/px         */
#define TDR_VF_COUNT            4U      /* 0.66, 0.70, 0.78, 0.85                      */

typedef enum {
    TDR_FAULT_MATCHED = 0U, /* Flat ~50% plateau, no significant reflection   */
    TDR_FAULT_OPEN    = 1U, /* Positive reflection step rising toward V_high  */
    TDR_FAULT_SHORT   = 2U  /* Negative reflection dip falling toward 0 V     */
} TdrFaultType_t;

typedef struct {
    uint8_t        fault_type;  /* TdrFaultType_t (uint8_t for ABI consistency)   */
    uint16_t       t0_q4;       /* Launch 50% rising-edge index in Q4 (16 = 1 pt) */
    uint16_t       fault_q4;    /* Fault reflection 50% index in Q4               */
    uint16_t       v_low;       /* Pre-launch baseline ADC level                  */
    uint16_t       v_plat;      /* Incident launch plateau ADC level              */
    uint16_t       v_refl;      /* Post-reflection ADC level                      */
    uint32_t       dt_ns;       /* Round-trip reflection delay in nanoseconds     */
    uint32_t       dist_dm;     /* Cable fault distance in decimeters (0.1 m)     */
    uint32_t       dist_ft;     /* Cable fault distance in integer feet           */
} TdrResult_t;

/* ============================================================================
 * Public API
 * ============================================================================ */

/**
 * @brief Enter TDR mode cleanly (forces TV1/TV2 OFF, initializes ETS engine & UI).
 */
void TDR_Enter(void);

/**
 * @brief Exit TDR mode cleanly (stops TIM1 pulses, restores TV1/TV2/PA4/ADC).
 */
void TDR_Exit(void);

/**
 * @brief Query whether TDR mode is currently active.
 */
bool TDR_IsActive(void);

/**
 * @brief Run one ETS sweep, analyze fault/distance, and render trace differentially.
 */
void TDR_Update(void);

/**
 * @brief Cycle distance/time range (1x short click).
 */
void TDR_NextRange(void);

/**
 * @brief Cycle cable Velocity Factor preset (2x short click).
 */
void TDR_NextVF(void);

/**
 * @brief Toggle TX/RX hardware mode between COIL (TV2->TV1) and FAST (PA4->PA0) (4x click).
 */
void TDR_ToggleHwMode(void);

/**
 * @brief Run ZERO calibration (long press >= 500 ms): stores open-lead baseline[] & locks t0.
 */
void TDR_ZeroCalibrate(void);

/**
 * @brief Pause TDR pulses and restore standard software-triggered 8 MHz ADC before
 *        periodic VoltageMonitor_UpdateReadings() telemetry.
 */
void TDR_PrepareForTelemetry(void);

#ifdef __cplusplus
}
#endif

#endif /* __TDR_H__ */
