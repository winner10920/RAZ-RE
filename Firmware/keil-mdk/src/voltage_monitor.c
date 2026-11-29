/**
 * @file voltage_monitor.c
 * @brief High-level voltage, battery, and temperature monitoring for N32G031K8
 *
 * Uses adc.c for low-level N32G031 ADC calibration, VREFINT-referenced
 * battery measurement, and single-channel conversions.
 */

#include "voltage_monitor.h"
#include "adc.h"
#include "n32g031.h"
#include "n32g031_adc.h"
#include "n32g031_gpio.h"

/* N32G031 ADC channel definitions */
#define MONITOR_CHANNEL_PA0     0U   /* PA0  - Spare analog input (not sampled in stock FW) */
#define MONITOR_CHANNEL_PA1     1U   /* PA1  - TV1 / Coil 1 sense (1:1 divider) */
#define MONITOR_CHANNEL_PA2     2U   /* PA2  - TV2 / Coil 2 sense (1:1 divider) */
#define MONITOR_CHANNEL_BATT    10U  /* PB2  - Battery monitor (1:1 divider) */
#define MONITOR_CHANNEL_TEMP    12U  /* Int  - Internal temperature sensor */

/* Direct SMPR register pointers for configuring CH0 and CH12 sample times */
#define REG_ADC_SMPR2           (*(volatile uint32_t *)0x40012410UL)
#define REG_ADC_SMPR3           (*(volatile uint32_t *)0x40012414UL)

/* N32G031 datasheet typical internal temperature sensor parameters:
 *   V25       = 1.30 V (1300 mV at 25 C)
 *   Avg_Slope = 3.9 mV/C
 */
#define TEMP_V25_MV             1300L
#define TEMP_SLOPE_X10          39L  /* 3.9 mV/C scaled by 10 */

volatile VoltageReadings g_voltage_readings = {0};

/**
 * @brief Initialize ADC subsystem, PA0 analog pin, and internal temperature sensor
 */
void VoltageMonitor_Init(void)
{
    GPIO_InitType gpio_init;

    /* Initialize ADC, clocks, calibration, VREFINT, and PA1/PA2/PB2 analog pins */
    ADC_MeasureInit();

    /* Additionally configure PA0 as analog input (GPIOA clock already enabled) */
    GPIO_InitStruct(&gpio_init);
    gpio_init.Pin = GPIO_PIN_0;
    gpio_init.GPIO_Mode = GPIO_MODE_ANALOG;
    GPIO_InitPeripheral(GPIOA, &gpio_init);

    /* Set long sample time (code 9) for CH0 (PA0) and CH12 (Internal Temp Sensor) */
    REG_ADC_SMPR3 = (REG_ADC_SMPR3 & ~(0xFUL << 0))  | (9UL << 0);   /* CH0  */
    REG_ADC_SMPR2 = (REG_ADC_SMPR2 & ~(0xFUL << 16)) | (9UL << 16);  /* CH12 */

    /* Enable internal temperature sensor (must be set with ADC_CTRL2.ON = 1) */
    ADC_EnableTempSensor(ENABLE);
}

/**
 * @brief Read a single raw 12-bit ADC channel
 */
uint16_t VoltageMonitor_ReadChannel(uint8_t channel)
{
    return ADC_MeasureReadChannel(channel);
}

/**
 * @brief Convert raw 12-bit ADC value to millivolts using live VDD
 */
uint16_t VoltageMonitor_ConvertToMillivolts(uint16_t adc_value)
{
    return ADC_MeasureConvertToVoltage(adc_value);
}

/**
 * @brief Sample all monitored channels and update g_voltage_readings
 */
void VoltageMonitor_UpdateReadings(void)
{
    uint16_t raw;
    int32_t  temp_mv;

    /* 1. Measure battery & internal 1.20 V VREFINT first so live VDD is current */
    g_voltage_readings.batt_mv      = ADC_ReadBatteryMv();
    g_voltage_readings.batt_percent = ADC_GetBatteryPercent(g_voltage_readings.batt_mv);
    g_voltage_readings.vdd_mv       = g_adc_measurements.vdd_mv;

    /* 2. Read spare analog pin PA0 */
    g_voltage_readings.pa0_mv = VoltageMonitor_ConvertToMillivolts(
        ADC_MeasureReadChannel(MONITOR_CHANNEL_PA0)
    );

    /* 3. Pulse TV1 (PA5) briefly and sample PA1 (1:1 divider -> x2) */
    GPIO_On(TV1_PIN);
    (void)ADC_MeasureReadChannel(MONITOR_CHANNEL_PA1); /* Dummy read to settle */
    raw = ADC_MeasureReadChannel(MONITOR_CHANNEL_PA1);
    GPIO_Off(TV1_PIN);
    g_voltage_readings.pa1_tv1_mv = (uint16_t)(2U * VoltageMonitor_ConvertToMillivolts(raw));

    /* 4. Pulse TV2 (PB8) briefly and sample PA2 (1:1 divider -> x2) */
    GPIO_On(TV2_PIN);
    (void)ADC_MeasureReadChannel(MONITOR_CHANNEL_PA2); /* Dummy read to settle */
    raw = ADC_MeasureReadChannel(MONITOR_CHANNEL_PA2);
    GPIO_Off(TV2_PIN);
    g_voltage_readings.pa2_tv2_mv = (uint16_t)(2U * VoltageMonitor_ConvertToMillivolts(raw));

    /* 5. Read internal temperature sensor (CH12) and convert to 0.01 C */
    (void)ADC_MeasureReadChannel(MONITOR_CHANNEL_TEMP); /* Dummy read to settle */
    temp_mv = (int32_t)VoltageMonitor_ConvertToMillivolts(
        ADC_MeasureReadChannel(MONITOR_CHANNEL_TEMP)
    );
    g_voltage_readings.temp_c_x100 = (int16_t)(
        ((TEMP_V25_MV - temp_mv) * 1000L) / TEMP_SLOPE_X10 + 2500L
    );
}
