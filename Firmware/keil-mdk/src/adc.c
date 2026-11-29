/**
 * @file adc.c
 * @brief ADC implementation for N32G031K8
 */

#include "adc.h"
#include "n32g031.h"
#include "n32g031_adc.h"
#include "n32g031_rcc.h"
#include "n32g031_gpio.h"

volatile ADC_MeasurementsType g_adc_measurements = {0};

/* N32G031 ADC & RCC register pointers (guaranteed to match silicon regardless of SDK struct names) */
#define REG_RCC_CFG2    (*(volatile uint32_t *)0x4002102CUL)
#define REG_ADC_STS     (*(volatile uint32_t *)0x40012400UL)
#define REG_ADC_CTRL1   (*(volatile uint32_t *)0x40012404UL)
#define REG_ADC_CTRL2   (*(volatile uint32_t *)0x40012408UL)
#define REG_ADC_SMPR2   (*(volatile uint32_t *)0x40012410UL)
#define REG_ADC_SMPR3   (*(volatile uint32_t *)0x40012414UL)
#define REG_ADC_RSEQ1   (*(volatile uint32_t *)0x40012430UL)
#define REG_ADC_RSEQ3   (*(volatile uint32_t *)0x40012438UL)
#define REG_ADC_DAT     (*(volatile uint32_t *)0x40012450UL)
#define REG_ADC_CTRL3   (*(volatile uint32_t *)0x40012454UL)

/* Hardware channel definitions */
#define ADC_CH_COIL1    1U    /* PA1 */
#define ADC_CH_COIL2    2U    /* PA2 */
#define ADC_CH_BATT     10U   /* PB2 */
#define ADC_CH_VREFINT  13U   /* Internal 1.20V bandgap */

static void adc_set_sample_time(uint8_t channel, uint8_t smp)
{
    uint32_t val = (uint32_t)(smp & 0x0FU);
    if (channel < 8U) {
        uint32_t shift = (uint32_t)channel * 4U;
        REG_ADC_SMPR3 = (REG_ADC_SMPR3 & ~(0xFUL << shift)) | (val << shift);
    } else if (channel < 16U) {
        uint32_t shift = (uint32_t)(channel - 8U) * 4U;
        REG_ADC_SMPR2 = (REG_ADC_SMPR2 & ~(0xFUL << shift)) | (val << shift);
    }
}

/**
 * @brief Initialize ADC and analog GPIO pins (PA1, PA2, PB2)
 */
void ADC_MeasureInit(void)
{
    GPIO_InitType gpio_init;
    uint32_t timeout;

    /* Enable ADC, GPIOA, and GPIOB clocks */
    RCC_EnableAHBPeriphClk(RCC_AHBPCLKEN_ADCEN, ENABLE);
    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOA, ENABLE);
    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOB, ENABLE);

    /* Configure ADC HCLK prescaler & 1MHz clock (matches stock FUN_08003038) */
    REG_RCC_CFG2 = (REG_RCC_CFG2 & ~0x0000FFFFUL) | 0x3804UL;

    /* Configure PA1 and PA2 as analog inputs */
    GPIO_InitStruct(&gpio_init);
    gpio_init.GPIO_Mode = GPIO_MODE_ANALOG;
    gpio_init.Pin = GPIO_PIN_1 | GPIO_PIN_2;
    GPIO_InitPeripheral(GPIOA, &gpio_init);

    /* Configure PB2 as analog input (Battery divider) */
    gpio_init.Pin = GPIO_PIN_2;
    GPIO_InitPeripheral(GPIOB, &gpio_init);

    /* Single-channel, single-conversion, right-aligned, software-triggered regular mode */
    REG_ADC_CTRL1 = 0x00000000UL;
    REG_ADC_CTRL2 = (7UL << 17);          /* EXTRSEL = 7 (SW trigger) */
    REG_ADC_RSEQ1 = 0x00000000UL;         /* Regular sequence length = 1 (LEN = 0) */

    /* Set sample time = 9 for all used channels (matches stock FUN_08000998) */
    adc_set_sample_time(ADC_CH_COIL1,   9U);
    adc_set_sample_time(ADC_CH_COIL2,   9U);
    adc_set_sample_time(ADC_CH_BATT,    9U);
    adc_set_sample_time(ADC_CH_VREFINT, 9U);

    /* Enable internal 1.20V VREF and power on ADC */
    REG_ADC_CTRL3 |= (1UL << 1);          /* VREFEN = 1 */
    REG_ADC_CTRL2 |= (1UL << 0);          /* ON = 1 */

    /* Wait for ADC RDY == 1 and PDRDY == 0 */
    timeout = 1000000UL;
    while (!(REG_ADC_CTRL3 & (1UL << 5)) && --timeout) {}
    timeout = 1000000UL;
    while ((REG_ADC_CTRL3 & (1UL << 6)) && --timeout) {}

    /* Run hardware self-calibration */
    REG_ADC_CTRL2 |= (1UL << 2);
    timeout = 1000000UL;
    while ((REG_ADC_CTRL2 & (1UL << 2)) && --timeout) {}
}

/**
 * @brief Read a single ADC channel using software trigger
 * @param channel ADC channel number (0-15)
 * @return Raw 12-bit ADC value (0-4095)
 */
uint16_t ADC_MeasureReadChannel(uint8_t channel)
{
    uint32_t timeout = 1000000UL;

    /* Select channel in SEQ1 (bits 4:0 of RSEQ3) */
    REG_ADC_RSEQ3 = (REG_ADC_RSEQ3 & ~0x1FUL) | (uint32_t)(channel & 0x1FU);

    /* Clear ENDC flag and start regular software conversion */
    REG_ADC_STS &= ~(1UL << 1);
    REG_ADC_CTRL2 |= (1UL << 22) | (1UL << 20); /* SWSTRRCH | EXTRTRIG */

    /* Wait for ENDC flag (bit 1 of ADC_STS) */
    while (!(REG_ADC_STS & (1UL << 1)) && --timeout) {}

    return (uint16_t)(REG_ADC_DAT & 0x0FFFUL);
}

/**
 * @brief Read battery voltage in millivolts using 4-sample trimmed mean
 *        referenced against internal 1.20V VREFINT (matches stock FUN_08005db0)
 * @return Battery voltage in millivolts (e.g. 3850 for 3.85V)
 */
uint16_t ADC_ReadBatteryMv(void)
{
    uint32_t bat_sum = 0, bat_min = 0xFFFFUL, bat_max = 0;
    uint32_t ref_sum = 0, ref_min = 0xFFFFUL, ref_max = 0;

    for (uint8_t i = 0; i < 4U; i++) {
        uint32_t bat = ADC_MeasureReadChannel(ADC_CH_BATT);
        uint32_t ref = ADC_MeasureReadChannel(ADC_CH_VREFINT);

        bat_sum += bat;
        if (bat < bat_min) bat_min = bat;
        if (bat > bat_max) bat_max = bat;

        ref_sum += ref;
        if (ref < ref_min) ref_min = ref;
        if (ref > ref_max) ref_max = ref;
    }

    uint32_t bat_avg = (bat_sum - bat_min - bat_max) / 2U;
    uint32_t ref_avg = (ref_sum - ref_min - ref_max) / 2U;

    g_adc_measurements.ch10_batt_raw = (uint16_t)bat_avg;
    g_adc_measurements.ch13_vref_raw = (uint16_t)ref_avg;

    if (ref_avg == 0U) {
        return 0U;
    }

    /* VDD = 1200 mV * 4095 / ref_avg */
    g_adc_measurements.vdd_mv = (uint16_t)((1200UL * 4095UL) / ref_avg);

    /* Battery has a 1:1 divider -> 2 * 1200 mV = 2400 mV */
    return (uint16_t)((2400UL * bat_avg) / ref_avg);
}

/**
 * @brief Convert battery voltage (mV) to 0-100%
 */
uint8_t ADC_GetBatteryPercent(uint16_t batt_mv)
{
    if (batt_mv <= 3300U) return 0U;
    if (batt_mv >= 4200U) return 100U;
    return (uint8_t)(((uint32_t)(batt_mv - 3300U) * 100UL) / (4200UL - 3300U));
}

/**
 * @brief Read all board ADC channels and update g_adc_measurements
 */
void ADC_MeasureReadChannels(void)
{
    g_adc_measurements.ch1_coil1_sense = ADC_MeasureReadChannel(ADC_CH_COIL1);
    g_adc_measurements.ch2_coil2_sense = ADC_MeasureReadChannel(ADC_CH_COIL2);
    g_adc_measurements.batt_mv         = ADC_ReadBatteryMv();
    g_adc_measurements.batt_percent    = ADC_GetBatteryPercent(g_adc_measurements.batt_mv);
}

/**
 * @brief Convert a raw 12-bit ADC value to millivolts using live VDD
 */
uint16_t ADC_MeasureConvertToVoltage(uint16_t adc_value)
{
    uint32_t vref_mv = (g_adc_measurements.vdd_mv != 0U) ? g_adc_measurements.vdd_mv : 3300UL;
    return (uint16_t)(((uint32_t)adc_value * vref_mv) / 4095UL);
}
