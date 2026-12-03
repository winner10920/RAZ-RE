/**
 * @file sleep_wake.c
 * @brief Robust Sleep/Wake, zero-backfeed STOP mode, IWDG LPTIM keep-alive,
 *        and SWD presence detection for N32G031K8
 */

#include "sleep_wake.h"
#include "iwdg.h"
#include "pwm.h"
#include "dma.h"
#include "nv3029.h"
#include "button.h"
#include "voltage_monitor.h"
#include "spi_flash.h"
#include "n32g031.h"
#include "n32g031_rcc.h"
#include "n32g031_gpio.h"
#include "n32g031_exti.h"
#include "n32g031_pwr.h"
#include "n32g031_lptim.h"
#include "n32g031_spi.h"
#include "n32g031_adc.h"
#include "n32g031_tim.h"
#include "core_cm0.h"

/* Default LPTIM periodic wake interval during STOP mode (seconds).
 * Keep at roughly half your IWDG timeout (e.g. 10s LPTIM with IWDG_Init(20000)). */
#define SLEEPWAKE_DEFAULT_LPTIM_SEC 10U

/* Board GPIO definitions */
#define SW_BUTTON_PORT      GPIOA
#define SW_BUTTON_PIN       GPIO_PIN_7
#define SW_BUTTON_EXTI      EXTI_LINE7

#define SW_MIC_PORT         GPIOA
#define SW_MIC_PIN          GPIO_PIN_3
#define SW_MIC_EXTI         EXTI_LINE3

#define SW_SWDIO_PIN        GPIO_PIN_13
#define SW_SWCLK_PIN        GPIO_PIN_14
#define SW_SWCLK_EXTI       ((uint32_t)0x00004000UL)  /* EXTI_LINE14 (PA14) */
#define SW_LPTIM_EXTI       ((uint32_t)0x00800000UL)  /* EXTI_LINE23 (LPTIM wake) */

#define SW_LV_CUTOFF_PORT   GPIOA
#define SW_LV_CUTOFF_PIN    GPIO_PIN_12
#define SW_CHRG_PORT        GPIOB
#define SW_CHRG_PIN         GPIO_PIN_1
#define SW_ISET_PORT        GPIOB
#define SW_ISET_PIN         GPIO_PIN_0
#define SW_BL_PORT          GPIOA
#define SW_BL_PIN           GPIO_PIN_6

/* Direct N32G031 register helpers (guaranteed offsets from silicon header) */
#define REG_DHCSR           (*(volatile uint32_t *)0xE000EDF0UL)
#define REG_PWR_DBG_CTRL    (*(volatile uint32_t *)((uintptr_t)PWR + 0x30UL))
#define REG_GPIOA_PUPD      (*(volatile uint32_t *)((uintptr_t)GPIOA + 0x0CUL))
#define REG_EXTI_IMASK      (*(volatile uint32_t *)((uintptr_t)EXTI + 0x00UL))
#define REG_ADC_CTRL2       (*(volatile uint32_t *)0x40012408UL)
#define REG_ADC_CTRL3       (*(volatile uint32_t *)0x40012454UL)
#define REG_AFIO_EXTI_CFG   ((volatile uint32_t *)((uintptr_t)AFIO + 0x08UL))

/* Sleep/Wake state machine */
static volatile bool g_is_sleeping              = false;
static volatile bool g_is_ultra_low_power       = false;
static volatile bool g_wake_interrupt_triggered = false;
static volatile bool g_lptim_wake_triggered     = false;
static volatile bool g_swd_wake_triggered       = false;
static volatile bool g_lptim_initialized        = false;

static uint32_t g_timeout_sec         = 0U;
static uint32_t g_last_activity_ms    = 0U;
static uint32_t g_lptim_wake_interval = SLEEPWAKE_DEFAULT_LPTIM_SEC;
static bool     g_debug_mode          = false;

/* Saved peripheral states */
static uint8_t g_saved_backlight_brightness = 50U;
static bool    g_saved_tv1_state            = false;
static bool    g_saved_tv2_state            = false;

/**
 * @brief Feed IWDG if it has been enabled
 */
static void sleep_feed_watchdog(void)
{
    if (IWDG_IsEnabled())
    {
        IWDG_Feed();
    }
}

/**
 * @brief Map GPIO port (0=A, 1=B, 2=C) to EXTI line (0..15) in AFIO_EXTI_CFG1..4
 * Matches stock firmware GPIO_ConfigEXTILine() without relying on SDK enum naming.
 */
static void sleep_map_exti_line(uint8_t port_idx, uint8_t pin_idx)
{
    uint32_t reg_idx = (uint32_t)(pin_idx >> 2);
    uint32_t shift   = (uint32_t)((pin_idx & 0x03U) * 4U);

    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_AFIO, ENABLE);
    REG_AFIO_EXTI_CFG[reg_idx] =
        (REG_AFIO_EXTI_CFG[reg_idx] & ~(0x0FUL << shift)) |
        ((uint32_t)(port_idx & 0x0FUL) << shift);
}

/**
 * @brief Restore 48 MHz PLL system clock after waking from STOP mode (HSI 8 MHz default)
 */
static void SleepWake_RestoreSystemClock(void)
{
    extern void SystemInit(void);
    SystemInit();
    for (volatile uint32_t i = 0; i < 10000U; i++) {}
}

/**
 * @brief Configure PA13 (SWDIO, pull-up) and PA14 (SWCLK, pull-down) in AF0 SWD mode
 */
static void sleep_config_swd_pins_af0(void)
{
    GPIO_InitType gpio_init;

    GPIO_InitStruct(&gpio_init);
    gpio_init.GPIO_Mode      = GPIO_MODE_AF_PP;
    gpio_init.GPIO_Alternate = 0U; /* AF0 = SWD */
    gpio_init.Pin            = SW_SWDIO_PIN;
    gpio_init.GPIO_Pull      = GPIO_PULL_UP;
    GPIO_InitPeripheral(GPIOA, &gpio_init);

    gpio_init.Pin            = SW_SWCLK_PIN;
    gpio_init.GPIO_Pull      = GPIO_PULL_DOWN;
    GPIO_InitPeripheral(GPIOA, &gpio_init);
}

/**
 * @brief Enable or disable EXTI14 rising-edge wake on PA14 (SWCLK)
 * Enabled ONLY while entering STOP mode; disabled immediately on wake so active
 * SWD clocking never triggers EXTI4_15_IRQHandler.
 */
static void sleep_set_swclk_wake(bool enable)
{
#if SLEEPWAKE_ALLOW_SWCLK_WAKE
    EXTI_InitType exti_init;

    if (enable)
    {
        sleep_map_exti_line(0U, 14U); /* PA14 -> EXTI14 */
        EXTI_ClrITPendBit(SW_SWCLK_EXTI);
    }

    EXTI_InitStruct(&exti_init);
    exti_init.EXTI_Line    = SW_SWCLK_EXTI;
    exti_init.EXTI_Mode    = EXTI_Mode_Interrupt;
    exti_init.EXTI_Trigger = EXTI_Trigger_Rising;
    exti_init.EXTI_LineCmd = enable ? ENABLE : DISABLE;
    EXTI_InitPeripheral(&exti_init);

    if (!enable)
    {
        EXTI_ClrITPendBit(SW_SWCLK_EXTI);
    }
#else
    (void)enable;
#endif
}

/**
 * @brief Stock-style zero-backfeed shutdown of LCD, Flash, SPI1/2, ADC, and board GPIOs
 *
 * Drives all SPI/LCD control pins LOW BEFORE/AS PB4 cuts the 3.3V LCD+Flash rail
 * so zero current backfeeds through IC ESD clamp diodes.
 */
static void sleep_power_down_board(void)
{
    GPIO_InitType gpio_init;

    sleep_feed_watchdog();

    /* 1. Put LCD controller to sleep cleanly before cutting power */
    LCD_cs_low();
    LCD_SendCommand_DMA(LCD_CMD_DISPOFF); /* 0x28 */
    Delay(10);
    LCD_SendCommand_DMA(LCD_CMD_SLPIN);   /* 0x10 */
    Delay(10);
    LCD_cs_high();

    /* 2. Save user-restorable states */
    g_saved_backlight_brightness = PWM_GetDutyCycle();
    g_saved_tv1_state = (GPIO_ReadOutputDataBit(GPIOA, GPIO_PIN_5) != RESET);
    g_saved_tv2_state = (GPIO_ReadOutputDataBit(GPIOB, GPIO_PIN_8) != RESET);

    /* 3. Disable backlight PWM and coil outputs */
    PWM_SetDutyCycle(0);
    TIM_Enable(TIM3, DISABLE);
    GPIO_ResetBits(GPIOA, GPIO_PIN_5);  /* TV1 OFF */
    GPIO_ResetBits(GPIOB, GPIO_PIN_8);  /* TV2 OFF */

    /* 4. Shut down ADC, VREFINT, Temp Sensor, and ADC clock (saves ~1-2 mA) */
    ADC_EnableTempSensor(DISABLE);
    REG_ADC_CTRL3 &= ~(1UL << 1);       /* VREFEN = 0 */
    REG_ADC_CTRL2 &= ~(1UL << 0);       /* ADC ON = 0 */
    RCC_EnableAHBPeriphClk(RCC_AHBPCLKEN_ADCEN, DISABLE);

    /* 5. Disable SPI1 (LCD) and SPI2 (Flash) peripherals & clocks */
    SPI_Enable(NV3029_SPI, DISABLE);
    SPI_I2S_DeInit(NV3029_SPI);
    RCC_EnableAPB2PeriphClk(NV3029_SPI_CLK, DISABLE);

    SPI_Enable(sFLASH_SPI, DISABLE);
    SPI_I2S_DeInit(sFLASH_SPI);
    RCC_EnableAPB2PeriphClk(sFLASH_SPI_CLK, DISABLE);

    /* 6. Cut LCD + Flash power rail (PB4 HIGH) and disable LV cutoff (PA12 LOW) */
    GPIO_InitStruct(&gpio_init);
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_OD;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    gpio_init.Pin       = GPIO_PIN_4;
    GPIO_InitPeripheral(GPIOB, &gpio_init);
    GPIO_SetBits(LCD_FLASH_PWR_EN_PIN); /* PB4 HIGH/Hi-Z -> rail OFF */

    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.Pin       = SW_LV_CUTOFF_PIN;
    GPIO_InitPeripheral(SW_LV_CUTOFF_PORT, &gpio_init);
    GPIO_ResetBits(SW_LV_CUTOFF_PORT, SW_LV_CUTOFF_PIN); /* PA12 LOW */

    /* 7. Drive ALL SPI1/SPI2/LCD/analog/spare pins LOW to eliminate backfeed & leakage
     *    (Mirrors stock board_enter_low_power_pins) */
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;

    /* PA0, PA1, PA2, PA4, PA5, PA8, PA9, PA10, PA11, PA15 -> LOW */
    gpio_init.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_4 | GPIO_PIN_5 |
                    GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_15;
    GPIO_InitPeripheral(GPIOA, &gpio_init);
    GPIO_ResetBits(GPIOA, gpio_init.Pin);

    /* PB0 (ISET keep LOW for charging), PB2, PB3, PB5, PB6, PB7, PB8 -> LOW */
    gpio_init.Pin = GPIO_PIN_0 | GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_5 |
                    GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_8;
    GPIO_InitPeripheral(GPIOB, &gpio_init);
    GPIO_ResetBits(GPIOB, gpio_init.Pin);

    /* PA6 (LCD Backlight) -> Open-Drain HIGH (matches stock board_enter_low_power_pins) */
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_OD;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    gpio_init.Pin       = SW_BL_PIN;
    GPIO_InitPeripheral(SW_BL_PORT, &gpio_init);
    GPIO_SetBits(SW_BL_PORT, SW_BL_PIN);

    /* PC14, PC15 -> LOW to avoid floating input leakage */
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    gpio_init.Pin       = GPIO_PIN_14 | GPIO_PIN_15;
    GPIO_InitPeripheral(GPIOC, &gpio_init);
    GPIO_ResetBits(GPIOC, GPIO_PIN_14 | GPIO_PIN_15);

    /* 8. Ensure wake inputs have clean pulls: PA7 pull-up, PA3 pull-down, PB1 pull-up */
    gpio_init.GPIO_Mode = GPIO_MODE_INPUT;
    gpio_init.Pin       = SW_BUTTON_PIN;
    gpio_init.GPIO_Pull = GPIO_PULL_UP;
    GPIO_InitPeripheral(SW_BUTTON_PORT, &gpio_init);

    gpio_init.Pin       = SW_MIC_PIN;
    gpio_init.GPIO_Pull = GPIO_PULL_DOWN;
    GPIO_InitPeripheral(SW_MIC_PORT, &gpio_init);

    gpio_init.Pin       = SW_CHRG_PIN;
    gpio_init.GPIO_Pull = GPIO_PULL_UP;
    GPIO_InitPeripheral(SW_CHRG_PORT, &gpio_init);

    /* Keep PA13 (SWDIO) & PA14 (SWCLK) cleanly in AF0 for SWD detection & wake */
    sleep_config_swd_pins_af0();
}

/**
 * @brief Initialize sleep/wake system
 */
void SleepWake_Init(uint32_t timeout_sec)
{
    g_timeout_sec                = timeout_sec;
    g_last_activity_ms           = Button_GetTicks();
    g_is_sleeping                = false;
    g_is_ultra_low_power         = false;
    g_wake_interrupt_triggered   = false;
    g_lptim_wake_triggered       = false;
    g_swd_wake_triggered         = false;
    g_saved_backlight_brightness = 50U;

    SleepWake_InitExternalInterrupts();
    SleepWake_InitLPTIM(g_lptim_wake_interval);
}

/**
 * @brief Configure EXTI3 (MIC, rising) and EXTI7 (BUTTON, rising+falling) with AFIO mapping
 */
void SleepWake_InitExternalInterrupts(void)
{
    EXTI_InitType exti_init;

    /* Explicitly bind PA3 -> EXTI3 and PA7 -> EXTI7 in AFIO */
    sleep_map_exti_line(0U, 3U);
    sleep_map_exti_line(0U, 7U);

    EXTI_ClrITPendBit(SW_BUTTON_EXTI | SW_MIC_EXTI);

    /* PA7 BUTTON: both edges so button.c tracks exact press and release durations */
    EXTI_InitStruct(&exti_init);
    exti_init.EXTI_Line    = SW_BUTTON_EXTI;
    exti_init.EXTI_Mode    = EXTI_Mode_Interrupt;
    exti_init.EXTI_Trigger = EXTI_Trigger_Rising_Falling;
    exti_init.EXTI_LineCmd = ENABLE;
    EXTI_InitPeripheral(&exti_init);

    /* PA3 MIC: rising edge (puff sensor active HIGH) */
    exti_init.EXTI_Line    = SW_MIC_EXTI;
    exti_init.EXTI_Trigger = EXTI_Trigger_Rising;
    exti_init.EXTI_LineCmd = ENABLE;
    EXTI_InitPeripheral(&exti_init);

    /* Make sure SWCLK EXTI14 is disabled during normal run mode */
    sleep_set_swclk_wake(false);

    NVIC_SetPriority(EXTI2_3_IRQn, 2);
    NVIC_SetPriority(EXTI4_15_IRQn, 2);
    NVIC_EnableIRQ(EXTI2_3_IRQn);
    NVIC_EnableIRQ(EXTI4_15_IRQn);
}

void SleepWake_DisableExternalInterrupts(void)
{
    EXTI_InitType exti_init;

    EXTI_InitStruct(&exti_init);
    exti_init.EXTI_Mode    = EXTI_Mode_Interrupt;
    exti_init.EXTI_LineCmd = DISABLE;

    exti_init.EXTI_Line    = SW_BUTTON_EXTI;
    exti_init.EXTI_Trigger = EXTI_Trigger_Rising_Falling;
    EXTI_InitPeripheral(&exti_init);

    exti_init.EXTI_Line    = SW_MIC_EXTI;
    exti_init.EXTI_Trigger = EXTI_Trigger_Rising;
    EXTI_InitPeripheral(&exti_init);

    sleep_set_swclk_wake(false);

    NVIC_DisableIRQ(EXTI2_3_IRQn);
    NVIC_DisableIRQ(EXTI4_15_IRQn);
}

void SleepWake_EnableExternalInterrupts(void)
{
    SleepWake_InitExternalInterrupts();
}

bool SleepWake_IsWakeInterruptTriggered(void)
{
    return g_wake_interrupt_triggered;
}

void SleepWake_ClearWakeInterrupt(void)
{
    g_wake_interrupt_triggered = false;
    g_swd_wake_triggered       = false;
}

void SleepWake_EnableTimeout(uint32_t timeout_sec)
{
    g_timeout_sec      = timeout_sec;
    g_last_activity_ms = Button_GetTicks();
}

void SleepWake_DisableTimeout(void)
{
    g_timeout_sec      = 0U;
    g_last_activity_ms = Button_GetTicks();
}

void SleepWake_ResetTimer(void)
{
    if (!g_is_sleeping)
    {
        g_last_activity_ms = Button_GetTicks();
    }
}

bool SleepWake_CheckTimeout(void)
{
    if (g_timeout_sec == 0U || g_is_sleeping)
    {
        return false;
    }

    uint32_t elapsed_ms = Button_GetTicks() - g_last_activity_ms;
    return (elapsed_ms >= (g_timeout_sec * 1000UL));
}

uint32_t SleepWake_GetTimeRemaining(void)
{
    if (g_timeout_sec == 0U || g_is_sleeping)
    {
        return 0U;
    }

    uint32_t timeout_ms = g_timeout_sec * 1000UL;
    uint32_t elapsed_ms = Button_GetTicks() - g_last_activity_ms;
    if (elapsed_ms >= timeout_ms)
    {
        return 0U;
    }

    return (timeout_ms - elapsed_ms + 999UL) / 1000UL;
}

bool SleepWake_IsSleeping(void)
{
    return g_is_sleeping;
}

/**
 * @brief Light sleep (screen & backlight off, SWD/RAM/peripherals remain active)
 */
void SleepWake_GoToSleep(void)
{
    if (g_is_sleeping)
    {
        return;
    }

    g_saved_backlight_brightness = PWM_GetDutyCycle();
    g_saved_tv1_state = (GPIO_ReadOutputDataBit(GPIOA, GPIO_PIN_5) != RESET);
    g_saved_tv2_state = (GPIO_ReadOutputDataBit(GPIOB, GPIO_PIN_8) != RESET);

    PWM_SetDutyCycle(0);
    GPIO_ResetBits(GPIOA, GPIO_PIN_5);
    GPIO_ResetBits(GPIOB, GPIO_PIN_8);

    LCD_cs_low();
    LCD_SendCommand_DMA(LCD_CMD_DISPOFF);
    LCD_cs_high();

    g_is_sleeping = true;
}

/**
 * @brief Wake from light sleep
 */
void SleepWake_WakeUp(void)
{
    if (!g_is_sleeping)
    {
        return;
    }

    if (g_is_ultra_low_power)
    {
        SleepWake_RestoreFullPower();
        return;
    }

    LCD_cs_low();
    LCD_SendCommand_DMA(LCD_CMD_DISPON);
    LCD_cs_high();

    PWM_SetDutyCycle(g_saved_backlight_brightness);

    if (g_saved_tv1_state) GPIO_SetBits(GPIOA, GPIO_PIN_5);
    else                   GPIO_ResetBits(GPIOA, GPIO_PIN_5);

    if (g_saved_tv2_state) GPIO_SetBits(GPIOB, GPIO_PIN_8);
    else                   GPIO_ResetBits(GPIOB, GPIO_PIN_8);

    g_is_sleeping      = false;
    g_last_activity_ms = Button_GetTicks();
}

/**
 * @brief EXTI2_3 IRQ Handler (MIC_PIN on PA3 / EXTI3)
 */
void EXTI2_3_IRQHandler(void)
{
    if (EXTI_GetITStatus(SW_MIC_EXTI) != RESET)
    {
        g_wake_interrupt_triggered = true;
        EXTI_ClrITPendBit(SW_MIC_EXTI);
    }
}

/**
 * @brief EXTI4_15 IRQ Handler (BUTTON on PA7 / EXTI7 and SWCLK wake on PA14 / EXTI14)
 */
void EXTI4_15_IRQHandler(void)
{
    if (EXTI_GetITStatus(SW_BUTTON_EXTI) != RESET)
    {
        bool button_high = (GPIO_ReadInputDataBit(SW_BUTTON_PORT, SW_BUTTON_PIN) != RESET);
        if (!button_high)
        {
            Button_HandlePressInterrupt();
        }
        else
        {
            Button_HandleReleaseInterrupt();
        }

        g_wake_interrupt_triggered = true;
        EXTI_ClrITPendBit(SW_BUTTON_EXTI);
    }

#if SLEEPWAKE_ALLOW_SWCLK_WAKE
    if (EXTI_GetITStatus(SW_SWCLK_EXTI) != RESET)
    {
        g_swd_wake_triggered       = true;
        g_wake_interrupt_triggered = true;
        /* Immediately mask EXTI14 so subsequent SWD clock edges do not spam the ISR */
        REG_EXTI_IMASK &= ~SW_SWCLK_EXTI;
        EXTI_ClrITPendBit(SW_SWCLK_EXTI);
    }
#endif
}

/**
 * @brief Initialize LPTIM + EXTI23 for periodic STOP-mode wakeup (1..60s)
 */
void SleepWake_InitLPTIM(uint32_t wake_interval_sec)
{
    LPTIM_InitType lptim_init;
    EXTI_InitType  exti_init;

    if (wake_interval_sec == 0U)
    {
        wake_interval_sec = SLEEPWAKE_DEFAULT_LPTIM_SEC;
    }
    if (wake_interval_sec > 60U)
    {
        wake_interval_sec = 60U;
    }
    g_lptim_wake_interval = wake_interval_sec;

    /* Enable LSI (~32-40 kHz) and wait until stable */
    RCC_EnableLsi(ENABLE);
    uint32_t timeout = 100000U;
    while ((RCC_GetFlagStatus(RCC_LSCTRL_FLAG_LSIRD) == RESET) && --timeout) {}

    /* Enable EXTI23 rising-edge interrupt (REQUIRED on N32G031 for LPTIM STOP wakeup) */
    EXTI_ClrITPendBit(SW_LPTIM_EXTI);
    EXTI_InitStruct(&exti_init);
    exti_init.EXTI_Line    = SW_LPTIM_EXTI;
    exti_init.EXTI_Mode    = EXTI_Mode_Interrupt;
    exti_init.EXTI_Trigger = EXTI_Trigger_Rising;
    exti_init.EXTI_LineCmd = ENABLE;
    EXTI_InitPeripheral(&exti_init);

    /* Clock LPTIM from LSI */
    RCC_ConfigLPTIMClk(RCC_LPTIMCLK_SRC_LSI);
    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_LPTIM, ENABLE);

    LPTIM_DeInit(LPTIM);
    lptim_init.Prescaler   = LPTIM_PRESCALER_DIV32; /* ~1-1.25 kHz tick from LSI */
    lptim_init.ClockSource = LPTIM_CLK_SOURCE_INTERNAL;
    lptim_init.Waveform    = LPTIM_OUTPUT_WAVEFORM_PWM;
    lptim_init.Polarity    = LPTIM_OUTPUT_POLARITY_REGULAR;
    LPTIM_Init(LPTIM, &lptim_init);

    uint32_t arr_value = (wake_interval_sec * 1000UL) - 1UL;
    if (arr_value > 0xFFFFUL)
    {
        arr_value = 0xFFFFUL;
    }

    LPTIM_Enable(LPTIM);
    LPTIM_SetAutoReload(LPTIM, (uint16_t)arr_value);
    LPTIM_EnableIT_ARRM(LPTIM);

    NVIC_SetPriority(LPTIM_TIM6_IRQn, 1);
    NVIC_EnableIRQ(LPTIM_TIM6_IRQn);

    LPTIM_StartCounter(LPTIM, LPTIM_OPERATING_MODE_CONTINUOUS);
    g_lptim_initialized = true;
}

/**
 * @brief LPTIM / EXTI23 interrupt handler
 */
void LPTIM_TIM6_IRQHandler(void)
{
    if (LPTIM_IsActiveFlag_ARRM(LPTIM) != RESET)
    {
        g_lptim_wake_triggered = true;
        LPTIM_ClearFLAG_ARRM(LPTIM);
    }

    if (LPTIM_IsActiveFlag_CMPM(LPTIM) != RESET)
    {
        g_lptim_wake_triggered = true;
        LPTIM_ClearFLAG_CMPM(LPTIM);
    }

    EXTI_ClrITPendBit(SW_LPTIM_EXTI);
}

bool SleepWake_IsLPTIMWake(void)
{
    return g_lptim_wake_triggered;
}

bool SleepWake_IsSWDWake(void)
{
    return g_swd_wake_triggered;
}

/**
 * @brief Detect whether a programmer / SWD bridge is attached
 *
 * Layer 1: Checks Cortex-M0 DHCSR.C_DEBUGEN (active debug session).
 * Layer 2: Non-destructive internal pull probe on PA14 (SWCLK) and PA13 (SWDIO)
 *          while keeping AF0 intact—detects an idle wired programmer or ESP32
 *          SWD bridge (or USB-C CC1/CC2 5.1k resistor) even when C_DEBUGEN == 0.
 */
bool SleepWake_IsSWDConnected(void)
{
    /* Layer 1: Active debug session attached */
    if ((REG_DHCSR & 0x00000001UL) != 0UL)
    {
        return true;
    }

    /* Layer 2: Check physical PA13 (SWDIO) & PA14 (SWCLK) drive / external pulls */
    uint32_t primask    = __get_PRIMASK();
    __disable_irq();

    uint32_t saved_pupd = REG_GPIOA_PUPD;
    bool     detected   = false;

    /* Baseline: PA13 = pull-up (bits 27:26 = 01), PA14 = pull-down (bits 29:28 = 10) */
    uint32_t base_pupd = (saved_pupd & ~(0xFUL << 26)) | (1UL << 26) | (2UL << 28);
    REG_GPIOA_PUPD = base_pupd;
    for (volatile uint32_t i = 0; i < 400U; i++) {}

    bool swdio_under_pu = (GPIO_ReadInputDataBit(GPIOA, SW_SWDIO_PIN) != RESET);
    bool swclk_under_pd = (GPIO_ReadInputDataBit(GPIOA, SW_SWCLK_PIN) != RESET);

    /* If external device pulls SWCLK HIGH or SWDIO LOW against MCU pulls -> connected */
    if (swclk_under_pd || !swdio_under_pu)
    {
        detected = true;
    }
    else
    {
        /* Probe PA14 (SWCLK) with weak internal pull-up (~40k):
         * Unplugged -> floats HIGH (1). Programmer driving LOW or <=10k pulldown -> stays LOW (0). */
        REG_GPIOA_PUPD = (base_pupd & ~(3UL << 28)) | (1UL << 28);
        for (volatile uint32_t i = 0; i < 600U; i++) {}
        bool swclk_under_pu = (GPIO_ReadInputDataBit(GPIOA, SW_SWCLK_PIN) != RESET);
        REG_GPIOA_PUPD = base_pupd;

        if (!swclk_under_pu)
        {
            detected = true;
        }
        else
        {
            /* Probe PA13 (SWDIO) with weak internal pull-down (~40k):
             * Unplugged -> floats LOW (0). Programmer driving HIGH or <=10k pullup -> stays HIGH (1). */
            REG_GPIOA_PUPD = (base_pupd & ~(3UL << 26)) | (2UL << 26);
            for (volatile uint32_t i = 0; i < 600U; i++) {}
            bool swdio_under_pd = (GPIO_ReadInputDataBit(GPIOA, SW_SWDIO_PIN) != RESET);
            REG_GPIOA_PUPD = base_pupd;

            if (swdio_under_pd)
            {
                detected = true;
            }
        }
    }

    REG_GPIOA_PUPD = saved_pupd;
    __set_PRIMASK(primask);

    return detected;
}

/**
 * @brief Enter ultra-low power sleep (or SWD-safe Light Sleep if programmer is connected)
 *
 * Safe to call repeatedly inside a `while (1)` wake loop after LPTIM wakes.
 * Automatically feeds IWDG before sleeping and immediately on wake.
 */
void SleepWake_EnterUltraLowPower(void)
{
    /* First entry only: power down LCD, Flash rail, ADC, SPI1/2, and eliminate pin leakage */
    if (!g_is_ultra_low_power)
    {
        sleep_power_down_board();
        g_is_ultra_low_power = true;
        g_is_sleeping        = true;
    }

    if (!g_lptim_initialized)
    {
        SleepWake_InitLPTIM(g_lptim_wake_interval);
    }

    /* Reset wake flags and clear stale EXTI pending bits before sleeping */
    g_wake_interrupt_triggered = false;
    g_lptim_wake_triggered     = false;
    g_swd_wake_triggered       = false;
    EXTI_ClrITPendBit(SW_BUTTON_EXTI | SW_MIC_EXTI | SW_SWCLK_EXTI | SW_LPTIM_EXTI);

    /* Check if an SWD programmer/bridge (or optional charger) should block deep STOP */
    bool block_deep_stop = SleepWake_IsSWDConnected();
#if SLEEPWAKE_PREVENT_STOP_ON_CHRG
    if (GPIO_ReadInputDataBit(SW_CHRG_PORT, SW_CHRG_PIN) == RESET)
    {
        block_deep_stop = true;
    }
#endif

    if (block_deep_stop)
    {
        /* ==================================================================
         * SWD-SAFE LIGHT SLEEP:
         * Heavy rails (LCD, Flash, Backlight, ADC, Coils) are ALL powered OFF,
         * while HCLK + SWD DAP stay live so remote uploads work immediately
         * without pressing any button. LPTIM wakes periodically to kick IWDG.
         * ================================================================== */
        sleep_set_swclk_wake(false);
        sleep_feed_watchdog();
        SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;
        __DSB();
        __WFI();
        sleep_feed_watchdog();
        return;
    }

    /* ======================================================================
     * TRUE ULTRA-LOW-POWER STOP MODE (Standalone Battery):
     * Stops TIM1 & 48 MHz PLL; wakes on Button (EXTI7), Mic (EXTI3),
     * LPTIM (EXTI23, for IWDG keep-alive), or a remote SWCLK pulse (EXTI14).
     * ====================================================================== */
    TIM_Enable(TIM1, DISABLE);
    sleep_set_swclk_wake(true);

    /* Enable PWR peripheral clock to configure STOP & DBG_CTRL */
    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, ENABLE);

    /* Disable debug clock in STOP mode on battery so it doesn't waste ~1 mA
     * (only keep DBG_STOP if explicit debug mode is forced on) */
    if (g_debug_mode)
    {
        REG_PWR_DBG_CTRL |= (1UL << 1);   /* DBG_CTRL.STOP = 1 */
    }
    else
    {
        REG_PWR_DBG_CTRL &= ~(1UL << 1);  /* DBG_CTRL.STOP = 0 (lowest current) */
    }

    /* Refresh watchdog right before entering STOP for maximum sleep margin */
    sleep_feed_watchdog();

    PWR_EnterSTOPMode(PWR_PDEntry_WFI);

    /* ===== EXECUTION RESUMES HERE AFTER STOP WAKE ===== */
    /* Kick IWDG immediately on LSI wake before restoring 48 MHz PLL */
    sleep_feed_watchdog();
    sleep_set_swclk_wake(false);

    /* Immediately disable PWR clock so it never conflicts with LCD DMA (AHB/APB1) */
    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, DISABLE);

    /* Restore 48 MHz PLL from 8 MHz HSI */
    SleepWake_RestoreSystemClock();
}

/**
 * @brief Handle wake from ultra-low power mode
 * @return true if restored to full run mode; false to loop back into sleep
 */
bool SleepWake_HandleUltraLowPowerWake(void)
{
    if (!g_is_ultra_low_power)
    {
        return true;
    }

    /* Button, Mic, or SWCLK pulse -> restore full power and stay awake */
    if (g_wake_interrupt_triggered || g_swd_wake_triggered)
    {
        bool swd_wake = g_swd_wake_triggered;
        sleep_feed_watchdog();
        SleepWake_RestoreFullPower();
        g_wake_interrupt_triggered = false;
        g_lptim_wake_triggered     = false;
        g_swd_wake_triggered       = false;

        if (swd_wake)
        {
            /* Give remote programmer a fresh full inactivity window */
            SleepWake_ResetTimer();
        }
        return true;
    }

    /* Periodic LPTIM wake: kick IWDG (stock system_enter_stop_and_wake pattern) and re-sleep */
    if (g_lptim_wake_triggered)
    {
        g_lptim_wake_triggered = false;
        sleep_feed_watchdog();

        /* If a debugger actively attached via DHCSR while asleep, wake fully */
        if ((REG_DHCSR & 0x00000001UL) != 0UL)
        {
            SleepWake_RestoreFullPower();
            return true;
        }
        return false;
    }

    return false;
}

/**
 * @brief Restore full active hardware without recursively resetting SleepWake settings
 */
void SleepWake_RestoreFullPower(void)
{
    if (!g_is_ultra_low_power)
    {
        return;
    }

    GPIO_InitType gpio_init;

    sleep_feed_watchdog();

    /* 1. Re-enable GPIO clocks & SWD pins */
    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOA | RCC_APB2_PERIPH_GPIOB |
                            RCC_APB2_PERIPH_GPIOC | RCC_APB2_PERIPH_AFIO, ENABLE);
    sleep_config_swd_pins_af0();

    /* 2. Restore power rails (PB4 LOW = LCD+Flash ON, PA12 HIGH = LV cutoff ON) */
    GPIO_InitStruct(&gpio_init);
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_OD;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    gpio_init.Pin       = GPIO_PIN_4;
    GPIO_InitPeripheral(GPIOB, &gpio_init);
    GPIO_ResetBits(LCD_FLASH_PWR_EN_PIN); /* PB4 LOW -> rail ON */

    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.Pin       = SW_LV_CUTOFF_PIN;
    GPIO_InitPeripheral(SW_LV_CUTOFF_PORT, &gpio_init);
    GPIO_SetBits(SW_LV_CUTOFF_PORT, SW_LV_CUTOFF_PIN);

    /* 3. Restore coil outputs, ISET, and spare inputs */
    gpio_init.Pin = GPIO_PIN_4 | GPIO_PIN_5;
    GPIO_InitPeripheral(GPIOA, &gpio_init);
    GPIO_ResetBits(GPIOA, GPIO_PIN_4);
    if (g_saved_tv1_state) GPIO_SetBits(GPIOA, GPIO_PIN_5);
    else                   GPIO_ResetBits(GPIOA, GPIO_PIN_5);

    gpio_init.Pin = GPIO_PIN_0 | GPIO_PIN_8;
    GPIO_InitPeripheral(GPIOB, &gpio_init);
    GPIO_ResetBits(GPIOB, GPIO_PIN_0); /* Charging enabled */
    if (g_saved_tv2_state) GPIO_SetBits(GPIOB, GPIO_PIN_8);
    else                   GPIO_ResetBits(GPIOB, GPIO_PIN_8);

    gpio_init.GPIO_Mode = GPIO_MODE_INPUT;
    gpio_init.GPIO_Pull = GPIO_PULL_UP;
    gpio_init.Pin       = GPIO_PIN_14 | GPIO_PIN_15;
    GPIO_InitPeripheral(GPIOC, &gpio_init);

    gpio_init.Pin       = SW_BUTTON_PIN;
    GPIO_InitPeripheral(SW_BUTTON_PORT, &gpio_init);

    gpio_init.Pin       = SW_CHRG_PIN;
    GPIO_InitPeripheral(SW_CHRG_PORT, &gpio_init);

    gpio_init.Pin       = SW_MIC_PIN;
    gpio_init.GPIO_Pull = GPIO_PULL_DOWN;
    GPIO_InitPeripheral(SW_MIC_PORT, &gpio_init);

    /* Allow LCD + Flash power rail to stabilize before SPI/LCD init */
    Delay(20);
    sleep_feed_watchdog();

    /* 4. Reinitialize ADC, DMA, SPI2 Flash, SPI1 LCD, PWM Backlight, Button TIM1, and EXTI */
    VoltageMonitor_Init();
    dma_init();
    LCD_flash_dma_init();
    sFLASH_Init();
    LCD_init();
    sleep_feed_watchdog();

    PWM_Init(20000);
    PWM_SetDutyCycle(g_saved_backlight_brightness);
    Button_Init();
    SleepWake_InitExternalInterrupts();

    g_is_ultra_low_power = false;
    g_is_sleeping        = false;
    g_last_activity_ms   = Button_GetTicks();
}

void SleepWake_SetDebugMode(bool enable)
{
    g_debug_mode = enable;
}

bool SleepWake_IsDebugMode(void)
{
    return g_debug_mode;
}
