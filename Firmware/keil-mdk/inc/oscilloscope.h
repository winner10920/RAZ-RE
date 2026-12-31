/**
 * @file oscilloscope.h
 * @brief Standalone Single-Channel Digital Storage Oscilloscope for N32G031K8 (XD0011)
 *
 * Uses TIM1-paced exact integer divisors of 48 MHz SYSCLK (up to 400 kSPS) and
 * reuses the existing 1024-byte global `buffer[]` workspace (zero extra capture
 * SRAM) to provide a triggered, flicker-free 128x160 TFT waveform display with
 * live Vpp and frequency readouts.
 *
 * Analog Input Pins (2x short click cycles runtime safely with EXTI3/PA4/PA12 handoff):
 *   - PA0 (ADC_CH_0)  : Direct 0..VDD (~3.0 V) spare analog input [DEFAULT]
 *   - PA1 (ADC_CH_1)  : TV1_SENSE onboard 1:1 divider (0..~6.0 V, TV1 MOSFET OFF)
 *   - PA2 (ADC_CH_2)  : TV2_SENSE onboard 1:1 divider (0..~6.0 V, TV2 MOSFET OFF)
 *   - PA3 (ADC_CH_3)  : MIC pad (desolder digital switch for 0..3.0 V analog; EXTI3 masked)
 *   - PA4 (ADC_CH_4)  : Spare GPIO_PA4 (driven LOW before ANALOG per Errata 4.1)
 *   - PB2 (ADC_CH_10) : BATT_V_DIV onboard 1:1 divider (PA12 kept HIGH)
 *
 * Entry: 2x consecutive 2-second holds from Main Dashboard.
 * Controls:
 *   - 1x short click : Cycle timebase (80 us/div .. 16 ms/div)
 *   - 2x short click : Cycle analog input pin (PA0 -> PA1 -> PA2 -> PA3 -> PA4 -> PB2)
 *   - 3x short click : Exit Oscilloscope back to Main Dashboard
 *   - 4x short click : Toggle trigger slope (Rising <-> Falling)
 *   - Long press     : Toggle HOLD (freeze/unfreeze trace)
 */

#ifndef __OSCILLOSCOPE_H__
#define __OSCILLOSCOPE_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCOPE_INPUT_PA0         0U  /* PA0 (ADC_CH_0)  - Spare analog [DEFAULT]       */
#define SCOPE_INPUT_PA1         1U  /* PA1 (ADC_CH_1)  - TV1_SENSE (1:1 divider, 2x)  */
#define SCOPE_INPUT_PA2         2U  /* PA2 (ADC_CH_2)  - TV2_SENSE (1:1 divider, 2x)  */
#define SCOPE_INPUT_PA3         3U  /* PA3 (ADC_CH_3)  - MIC pad (EXTI3 masked)       */
#define SCOPE_INPUT_PA4         4U  /* PA4 (ADC_CH_4)  - Spare GPIO_PA4               */
#define SCOPE_INPUT_PB2         5U  /* PB2 (ADC_CH_10) - BATT_V_DIV (1:1 divider, 2x) */

#ifndef SCOPE_DEFAULT_PIN
#define SCOPE_DEFAULT_PIN       SCOPE_INPUT_PA0
#endif

#define SCOPE_CAPTURE_LEN       256U /* 2x screen width for clean trigger alignment */
#define SCOPE_VIEW_LEN          128U /* 1 sample per horizontal TFT pixel           */
#define SCOPE_RANGE_COUNT       8U   /* 8 calibrated timebases (80 us/d .. 16 ms/d) */

typedef enum {
    SCOPE_TRIG_RISING  = 0U,
    SCOPE_TRIG_FALLING = 1U
} ScopeTrigEdge_t;

typedef struct {
    uint16_t raw_min;       /* Minimum 12-bit ADC sample in capture block */
    uint16_t raw_max;       /* Maximum 12-bit ADC sample in capture block */
    uint16_t trig_level;    /* Auto-midpoint trigger threshold (12-bit)   */
    uint8_t  trig_idx;      /* Start index in samples[0..127] for display */
    bool     triggered;     /* True if a valid slope crossing was locked  */
    uint16_t vpp_mv;        /* Peak-to-peak amplitude in millivolts       */
    uint32_t freq_hz;       /* Estimated signal frequency in Hz (0=none)  */
} ScopeMetrics_t;

/**
 * @brief Enter Oscilloscope mode (forces MOSFETs OFF, configures TIM1/ADC/UI).
 */
void Oscilloscope_Enter(void);

/**
 * @brief Exit Oscilloscope mode cleanly (restores TIM1/MOSFETs/pins/ADC clock).
 */
void Oscilloscope_Exit(void);

/**
 * @brief Query whether Oscilloscope mode is currently active.
 */
bool Oscilloscope_IsActive(void);

/**
 * @brief Capture one 256-sample waveform block, trigger, measure Vpp/Freq,
 *        and perform flicker-free differential TFT rendering.
 */
void Oscilloscope_Update(void);

/**
 * @brief Cycle to the next timebase (1x short click).
 */
void Oscilloscope_NextTimebase(void);

/**
 * @brief Cycle analog input pin safely (2x short click).
 */
void Oscilloscope_NextPin(void);

/**
 * @brief Toggle trigger edge between Rising and Falling (4x short click).
 */
void Oscilloscope_ToggleTrigEdge(void);

/**
 * @brief Toggle HOLD (freeze/unfreeze display on long press).
 */
void Oscilloscope_ToggleHold(void);

/**
 * @brief Restore standard 8 MHz ADC clock before periodic VoltageMonitor telemetry.
 */
void Oscilloscope_PrepareForTelemetry(void);

#ifdef __cplusplus
}
#endif

#endif /* __OSCILLOSCOPE_H__ */
