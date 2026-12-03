#define USE_GRAPHICAL_STATUS  0
#define DEBUG_SLEEP           0   /* Keep 0 for battery STOP mode; SWD auto-detection stays active */
#define USE_ULTRA_LOW_POWER   1   /* 1 = zero-backfeed STOP/SWD-light sleep, 0 = display-off light sleep */
#define ENABLE_IWDG           0   /* Set to 1 for standalone 20s watchdog (auto-fed by LPTIM in STOP) */
#define BUFFER_SIZE           4096
#define MODEL                 XD0011

/* Note: TV1_PIN (PA5) and TV2_PIN (PB8) are defined in voltage_monitor.h */
#define TV1_VOLTAGE_SENSE_PIN GPIOA, GPIO_PIN_1
#define TV2_VOLTAGE_SENSE_PIN GPIOA, GPIO_PIN_2
#define MIC_PIN               GPIOA, GPIO_PIN_3
#define GPIO_PA4              GPIOA, GPIO_PIN_4
#define LCD_BACKLIGHT_PIN     GPIOA, GPIO_PIN_6
#define BUTTON_PIN            GPIOA, GPIO_PIN_7
#define FLASH_CS_PIN          GPIOA, GPIO_PIN_8
#define FLASH_SCLK_PIN        GPIOA, GPIO_PIN_9
#define FLASH_MISO_PIN        GPIOA, GPIO_PIN_10
#define FLASH_MOSI_PIN        GPIOA, GPIO_PIN_11
#define lV_CUTOFF_EN          GPIOA, GPIO_PIN_12
#define LCD_SPI_CS_PIN        GPIOA, GPIO_PIN_15

#define LP4086_ISET_PIN       GPIOB, GPIO_PIN_0
#define LP4086_CHRG_PIN       GPIOB, GPIO_PIN_1
#define BATT_V_DIV            GPIOB, GPIO_PIN_2
#define LCD_SCLK_PIN          GPIOB, GPIO_PIN_3
#define LCD_FLASH_PWR_EN_PIN  GPIOB, GPIO_PIN_4
#define LCD_MOSI_PIN          GPIOB, GPIO_PIN_5
#define LCD_RST_PIN           GPIOB, GPIO_PIN_6
#define LCD_DC_PIN            GPIOB, GPIO_PIN_7

#define FSLP_PIN              GPIOC, GPIO_PIN_14
#define VPSW_PIN              GPIOC, GPIO_PIN_15

#include "main.h"
#include <stdint.h>
#include <stdio.h>
#include "n32g031_rcc.h"
#include "n32g031_rtc.h"
#include "nv3029.h"
#include "spi_flash.h"
#include "dma.h"
#include "pwm.h"
#include "iwdg.h"
#include "sleep_wake.h"
#include "voltage_monitor.h"
#include "button.h"
#include "spi_flash_sfdp.h"

enum StatusValues {
    STATUS_IDLE = 0,
    STATUS_READY = 1,
    STATUS_STARTING = 2,
    STATUS_LEVEL_RESET = 3,
    STATUS_START_WRITE = 4,
    STATUS_WRITE_DONE = 5,
    STATUS_START_READ = 6,
    STATUS_READ_DONE = 7,
    STATUS_OPERATION_COMPLETE = 8,
    STATUS_ERROR = 9
};

/* Set from debugger to switch modes:
 *   1 = mainScreen() (live ADC/status display)
 *   2 = flashScreen()
 *   3 = LCD_animation()
 */
volatile uint8_t mainran = 1;

/* Global UTC timestamp - updated from RTC */
uint32_t current_utc = 0;

volatile int page[1];
volatile int lvl_reset_flag[1];
volatile int continue_flag[1];
volatile int write_flag[1];
volatile int status[1];
volatile bool FlashID_error = false;
uint8_t lvl_buffer[5];
uint8_t lvl_buffer_read[5];
uint8_t buffer[BUFFER_SIZE] = {0};
uint32_t FlashID = 0;
uint32_t status_register;

SFDP_Params_t sfdp;

/*
 * Board GPIO Map (verified against stock XD0011V5 firmware)
 *
 * GPIOA
 *  0  ANALOG / INPUT     Spare analog (PA0)
 *  1  ANALOG (ADC CH1)   TV1_VOLTAGE_SENSE (Coil 1)
 *  2  ANALOG (ADC CH2)   TV2_VOLTAGE_SENSE (Coil 2)
 *  3  INPUT PULLDOWN     MIC (Puff sensor, active HIGH, EXTI3)
 *  4  OUTPUT PP, LOW     Spare / NC
 *  5  OUTPUT PP / TIM8   ELEMENT TV1 (Coil 1 MOSFET)
 *  6  AF2 (TIM3_CH1)     LCD_BACKLIGHT (PWM2, active LOW)
 *  7  INPUT PULLUP       BUTTON (active LOW, EXTI7)
 *  8  OUTPUT PP, HIGH    FLASH_CS (active LOW)
 *  9  AF0 (SPI2_SCK)     FLASH_SPI_SCLK
 * 10  AF0 (SPI2_MISO)    FLASH_SPI_MISO
 * 11  AF0 (SPI2_MOSI)    FLASH_SPI_MOSI
 * 12  OUTPUT PP, HIGH    Low Voltage Cutoff Enable
 * 13  AF0 PULLUP         SWDIO
 * 14  AF0 PULLDOWN       SWCLK (EXTI14 wake in STOP mode)
 * 15  OUTPUT PP, HIGH    LCD_SPI_CS (active LOW)
 *
 * GPIOB
 *  0  OUTPUT PP, LOW     LP4086_ISET (LOW = charge enabled, HIGH = pause for OCV)
 *  1  INPUT PULLUP       LP4086_CHRG (active LOW = charging, EXTI1)
 *  2  ANALOG (ADC CH10)  BATT_V_DIV (1:1 battery divider)
 *  3  AF0 (SPI1_SCK)     LCD_SPI_SCLK
 *  4  OUTPUT OD, LOW     LCD_FLASH_PWR_EN (active LOW rail enable)
 *  5  AF0 (SPI1_MOSI)    LCD_SPI_MOSI (half-duplex SDA during boot ID read)
 *  6  OUTPUT PP, HIGH    LCD_RST (active LOW)
 *  7  OUTPUT PP, HIGH    LCD_DC (LOW = cmd, HIGH = data)
 *  8  OUTPUT PP / TIM1   ELEMENT TV2 (Coil 2 MOSFET)
 *
 * GPIOC
 * 14  INPUT PULLUP       FSLP (Force Sleep, active LOW)
 * 15  INPUT PULLUP       VPSW (Mode / Boot Pause switch, active LOW)
 */

static void feed_wdg(void)
{
    if (IWDG_IsEnabled()) {
        IWDG_Feed();
    }
}

/**
 * @brief Initialize RTC peripheral
 * Checks if RTC is already initialized, configures clock source (LSI), and sets up RTC prescalers.
 */
void rtcSetup(void)
{
    RTC_InitType RTC_InitStructure;
    RTC_TimeType RTC_TimeStructure;
    RTC_DateType RTC_DateStructure;
    uint32_t rtcClockSource;

    rtcClockSource = RCC_GetRTCClkSrc();

    /* Enable shadow bypass BEFORE RTC_ConfigCalendar() to avoid blocking sync waits */
    RTC_EnableBypassShadow(ENABLE);

    if (rtcClockSource == RCC_RTCCLK_SRC_NONE) {
        RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, ENABLE);

        RCC_EnableLsi(ENABLE);
        while (RCC_GetFlagStatus(RCC_LSCTRL_FLAG_LSIRD) == RESET);
        RCC_ConfigRtcClk(RCC_RTCCLK_SRC_LSI);
        RCC_EnableRtcClk(ENABLE);

        for (volatile uint32_t i = 0; i < 100000; i++);

        RTC_EnableWriteProtection(DISABLE);

        if (RTC_EnterInitMode() == ERROR) {
            RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, DISABLE);
            return;
        }

        RTC_InitStructure.RTC_AsynchPrediv = 0x7F;
        RTC_InitStructure.RTC_SynchPrediv  = 0xFF;
        RTC_InitStructure.RTC_HourFormat   = RTC_24HOUR_FORMAT;

        RTC_TimeStructure.Hours   = 0;
        RTC_TimeStructure.Minutes = 0;
        RTC_TimeStructure.Seconds = 0;
        RTC_TimeStructure.H12     = RTC_AM_H12;

        RTC_DateStructure.Year    = 26;
        RTC_DateStructure.Month   = 1;
        RTC_DateStructure.Date    = 1;
        RTC_DateStructure.WeekDay = 3;

        RTC_ConfigCalendar(RTC_FORMAT_BIN, &RTC_InitStructure, &RTC_DateStructure,
                           &RTC_TimeStructure, DISABLE);

        RTC_EnableWriteProtection(ENABLE);

        /* Disable PWR clock immediately to avoid AHB/APB1 DMA arbitration conflicts */
        RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, DISABLE);
    }

    RTC_GetTime(RTC_FORMAT_BIN, &RTC_TimeStructure);
    RTC_GetDate(RTC_FORMAT_BIN, &RTC_DateStructure);
}

/**
 * @brief Get current UTC timestamp from RTC
 */
uint32_t rtcGetUTC(void)
{
    RTC_TimeType RTC_TimeStructure;
    RTC_DateType RTC_DateStructure;
    uint32_t year, days = 0;
    uint32_t i;
    const uint32_t daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

    RTC_GetTime(RTC_FORMAT_BIN, &RTC_TimeStructure);
    RTC_GetDate(RTC_FORMAT_BIN, &RTC_DateStructure);

    year = 2000 + RTC_DateStructure.Year;

    for (i = 1970; i < year; i++) {
        if ((i % 4 == 0 && i % 100 != 0) || (i % 400 == 0)) {
            days += 366;
        } else {
            days += 365;
        }
    }

    for (i = 1; i < RTC_DateStructure.Month; i++) {
        days += daysInMonth[i - 1];
        if (i == 2 && ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0))) {
            days += 1;
        }
    }

    days += RTC_DateStructure.Date - 1;

    current_utc = (days * 86400UL) +
                  (RTC_TimeStructure.Hours * 3600UL) +
                  (RTC_TimeStructure.Minutes * 60UL) +
                  RTC_TimeStructure.Seconds;

    return current_utc;
}

/**
 * @brief Initialize all hardware peripherals and subsystems
 */
void setup(void)
{
    GPIO_InitType gpio_cfg;

    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOA | RCC_APB2_PERIPH_GPIOB |
                            RCC_APB2_PERIPH_GPIOC | RCC_APB2_PERIPH_AFIO, ENABLE);

    /* Spare / boot-pause inputs */
    GPIO_Init(FSLP_PIN, GPIO_MODE_INPUT);
    GPIO_Init(VPSW_PIN, GPIO_MODE_INPUT);

    /* Conditional hardwired pause when VPSW is held LOW at boot */
    while (GPIO_ReadInputDataBit(VPSW_PIN) == RESET) {
        Delay(100);
    }

    /* Outputs */
    GPIO_Init(LCD_FLASH_PWR_EN_PIN, GPIO_MODE_OUTPUT_OD); /* Open-drain active-LOW rail enable */
    GPIO_Off(LCD_FLASH_PWR_EN_PIN);

    GPIO_Init(lV_CUTOFF_EN, GPIO_MODE_OUTPUT_PP);
    GPIO_On(lV_CUTOFF_EN);

    GPIO_Init(TV1_PIN, GPIO_MODE_OUTPUT_PP);
    GPIO_Off(TV1_PIN);

    GPIO_Init(TV2_PIN, GPIO_MODE_OUTPUT_PP);
    GPIO_Off(TV2_PIN);

    GPIO_Init(LP4086_ISET_PIN, GPIO_MODE_OUTPUT_PP);
    GPIO_Off(LP4086_ISET_PIN); /* LOW = charging enabled */

    GPIO_Init(GPIO_PA4, GPIO_MODE_OUTPUT_PP);
    GPIO_Off(GPIO_PA4);

    /* Digital inputs (pull-up) */
    GPIO_Init(BUTTON_PIN, GPIO_MODE_INPUT);
    GPIO_Init(LP4086_CHRG_PIN, GPIO_MODE_INPUT);

    /* MIC_PIN (PA3) is active-high -> pull-down */
    GPIO_InitStruct(&gpio_cfg);
    gpio_cfg.Pin       = GPIO_PIN_3;
    gpio_cfg.GPIO_Mode = GPIO_MODE_INPUT;
    gpio_cfg.GPIO_Pull = GPIO_PULL_DOWN;
    GPIO_InitPeripheral(GPIOA, &gpio_cfg);

    /* Initialize ADC, calibration, VREFINT, temp sensor, and PA0/PA1/PA2/PB2 analog pins */
    VoltageMonitor_Init();

    /* Initialize DMA, Flash, LCD, and 20kHz Backlight PWM (50% initial duty) */
    dma_init();
    LCD_flash_dma_init();
    sFLASH_Init();
    LCD_init();

    PWM_Init(20000);
    PWM_SetDutyCycle(50);

    /* Button_Init() MUST run before SleepWake_Init() so TIM1 1ms ticks are running */
    Button_Init();
    SleepWake_Init(10);
}

/**
 * @brief Main application screen loop
 * Handles button input, multi-click, sleep/wake logic, live telemetry, and LCD updates.
 */
void mainScreen(void)
{
    static const bool use_ultra_low_power = (USE_ULTRA_LOW_POWER != 0);
    static const char *last_action_label  = "NONE ";
    static uint8_t     last_clicks        = 0U;

    LCD_StreamFromFlash(80, 75, 40, 40, 0x0A000);
    displayFullPhotoChunked(0x0);
    feed_wdg();
    Delay(2000);
    LCD_fill_screen(COLOR_BLACK);

    SleepWake_SetDebugMode(DEBUG_SLEEP != 0);
    SleepWake_ResetTimer();

    while (mainran == 1) {
        feed_wdg();
        Button_Update();

        uint8_t button_cur_state = GPIO_ReadInputDataBit(BUTTON_PIN);

        /* Keep device awake while button is actively held */
        if (Button_IsPressed()) {
            SleepWake_ResetTimer();
        }

        /* Handle debounced short / live long / live very-long presses */
        ButtonState_t button_action = Button_GetLastAction();
        if (button_action != BUTTON_STATE_NONE) {
            SleepWake_ResetTimer();
            switch (button_action) {
            case BUTTON_STATE_SHORT_PRESS:
                last_action_label = "SHORT";
                break;
            case BUTTON_STATE_LONG_PRESS:
                last_action_label = "LONG ";
                break;
            case BUTTON_STATE_VERY_LONG_PRESS:
                last_action_label = "VLONG";
                break;
            default:
                break;
            }
            Button_ClearAction();
        }

        /* Handle finalized multi-click sequences (1..5 clicks) */
        uint8_t clicks = Button_GetMultiClickCount();
        if (clicks > 0U) {
            last_clicks = clicks;
            SleepWake_ResetTimer();
            Button_ClearMultiClickCount();
        }

        /* Sleep-wake interrupt handling (for light-sleep mode) */
        if (SleepWake_IsWakeInterruptTriggered()) {
            if (SleepWake_IsSleeping()) {
                SleepWake_WakeUp();
                if (Button_IsPressed()) {
                    Button_SetPressedOnWakeup();
                }
            }
            SleepWake_ResetTimer();
            SleepWake_ClearWakeInterrupt();
        }

        /* Inactivity timeout -> enter ultra-low-power STOP (or SWD-safe light sleep) */
        if (SleepWake_CheckTimeout()) {
            if (use_ultra_low_power) {
                while (1) {
                    SleepWake_EnterUltraLowPower();

                    /* Allow debugger to switch modes (e.g. mainran = 2) cleanly out of sleep */
                    if (mainran != 1) {
                        SleepWake_RestoreFullPower();
                        break;
                    }

                    if (SleepWake_HandleUltraLowPowerWake()) {
                        if (Button_IsPressed()) {
                            Button_SetPressedOnWakeup();
                        }
                        displayFullPhotoChunked(0x0);
                        feed_wdg();
                        Delay(1000);
                        LCD_fill_screen(COLOR_BLACK);
                        SleepWake_ResetTimer();
                        break;
                    }
                }
                if (mainran != 1) {
                    break;
                }
            } else {
                SleepWake_GoToSleep();
            }
        }

        /* If sitting in light sleep, idle CPU instead of wasting power redrawing LCD */
        if (SleepWake_IsSleeping()) {
            __WFI();
            continue;
        }

        /* Sample live battery, VDD, coil senses, PA0, and internal temperature */
        VoltageMonitor_UpdateReadings();

        /* Read live inputs & status */
        uint32_t press_duration = Button_GetPressDuration();
        bool micInput   = (GPIO_ReadInputDataBit(MIC_PIN) == SET);
        bool isCharging = (GPIO_ReadInputDataBit(LP4086_CHRG_PIN) == RESET); /* Active LOW */
        bool battOk     = (g_voltage_readings.batt_mv >= 3400U);
        bool swdConn    = SleepWake_IsSWDConnected();

        /* Bottom status bar (y = 120..155) and right-edge button bar (x = 126..127) */
        LCD_draw_string(0,  120, micInput ? "MIC IN" : "NO MIC", COLOR_YELLOW, COLOR_BLACK, 2);
        LCD_draw_string(0,  140, battOk   ? "BAT OK" : "BAT LO", battOk ? COLOR_GREEN : COLOR_RED, COLOR_BLACK, 2);
        LCD_draw_string(70, 140, "CHRG",  isCharging ? COLOR_GREEN : COLOR_RED, COLOR_BLACK, 2);
        LCD_FillRect(126, 0, 2, 160, button_cur_state ? COLOR_BLACK : COLOR_BLUE);

        /* Top telemetry block (y = 0..69, <= 16 chars per line, no icon overlap) */
        char line_str[24];

        snprintf(line_str, sizeof(line_str), "BAT:%4umV %3u%%",
                 (unsigned int)g_voltage_readings.batt_mv,
                 (unsigned int)g_voltage_readings.batt_percent);
        LCD_draw_string(0, 0, line_str, COLOR_GREEN, COLOR_BLACK, 1);

        snprintf(line_str, sizeof(line_str), "VDD:%4u PA0:%4u",
                 (unsigned int)g_voltage_readings.vdd_mv,
                 (unsigned int)g_voltage_readings.pa0_mv);
        LCD_draw_string(0, 10, line_str, COLOR_CYAN, COLOR_BLACK, 1);

        snprintf(line_str, sizeof(line_str), "TV1:%4u TV2:%4u",
                 (unsigned int)g_voltage_readings.pa1_tv1_mv,
                 (unsigned int)g_voltage_readings.pa2_tv2_mv);
        LCD_draw_string(0, 20, line_str, COLOR_CYAN, COLOR_BLACK, 1);

        int16_t t_raw   = g_voltage_readings.temp_c_x100;
        int16_t t_whole = t_raw / 100;
        int16_t t_frac  = (t_raw < 0 ? -t_raw : t_raw) % 100;
        snprintf(line_str, sizeof(line_str), "TMP:%3d.%02d C   ",
                 (int)t_whole, (int)t_frac);
        LCD_draw_string(0, 30, line_str, COLOR_CYAN, COLOR_BLACK, 1);

        snprintf(line_str, sizeof(line_str), "ID:%02X%02X%02X-%02X%02X%02X",
                 (unsigned int)spi_rx_data_04[0], (unsigned int)spi_rx_data_04[1], (unsigned int)spi_rx_data_04[2],
                 (unsigned int)spi_rx_data_d3[0], (unsigned int)spi_rx_data_d3[1], (unsigned int)spi_rx_data_d3[2]);
        LCD_draw_string(0, 40, line_str, COLOR_YELLOW, COLOR_BLACK, 1);

        snprintf(line_str, sizeof(line_str), "BTN:%5u ms",
                 (unsigned int)press_duration);
        LCD_draw_string(0, 50, line_str, COLOR_CYAN, COLOR_BLACK, 1);

        LCD_draw_string(0, 60,
                        Button_WasPressedOnWakeup() ? "HELD@WAKE" : "         ",
                        COLOR_RED, COLOR_BLACK, 1);

        /* Middle-left status (x = 0..77, y = 70..109) + Middle-right 40x40 icon (x = 80..119, y = 75..114) */
        LCD_draw_string(0, 75, swdConn ? "SWD:ON " : "SWD:OFF",
                        swdConn ? COLOR_GREEN : COLOR_DARKGREY, COLOR_BLACK, 1);

        snprintf(line_str, sizeof(line_str), "ACT:%s", last_action_label);
        LCD_draw_string(0, 87, line_str, COLOR_WHITE, COLOR_BLACK, 1);

        snprintf(line_str, sizeof(line_str), "CLK:%u   ", (unsigned int)last_clicks);
        LCD_draw_string(0, 99, line_str, COLOR_WHITE, COLOR_BLACK, 1);

        LCD_StreamFromFlash(80, 75, 40, 40, 0x0E740);

        /* Sleep countdown (seconds) */
        char timeRemainingStr[8];
        uint32_t timeRemaining = SleepWake_GetTimeRemaining();
        snprintf(timeRemainingStr, sizeof(timeRemainingStr), "%02u", (unsigned int)timeRemaining);
        LCD_draw_string(80, 120, timeRemainingStr, COLOR_YELLOW, COLOR_BLACK, 2);

        Delay(50);
    }
}

/**
 * @brief Flash memory programming and verification screen
 * Handles bulk erase, page-by-page write, and page-by-page read operations.
 */
void flashScreen(void)
{
    if (SFDP_IsSupported()) {
        if (SFDP_ReadAndParse(&sfdp)) {
            uint32_t size_mb     = SFDP_GetDensityMegabits(&sfdp);
            uint16_t page_size   = SFDP_GetPageSize(&sfdp);
            uint32_t sector_size = SFDP_GetSectorSize(&sfdp);
            uint8_t  erase_cmd   = SFDP_GetSectorEraseOpcode(&sfdp);
            (void)size_mb; (void)page_size; (void)sector_size; (void)erase_cmd;

            if (SFDP_SupportsFastRead(&sfdp)) {
                /* Fast read supported */
            }
        }
    }

    status[0] = STATUS_READY;
    bool use_graphical_status = (USE_GRAPHICAL_STATUS != 0);

    if (FlashID == sFLASH_W25Q128_ID || FlashID == sFLASH_M25P64_ID ||
        FlashID == sFLASH_GD25Q80_ID || FlashID == sFLASH_PD32S_ID  ||
        FlashID == sFlash_unk_ID)
    {
        /* Wait for host/debugger continue flag */
        while (continue_flag[0] == 0 && mainran == 2) {
            feed_wdg();
        }
        if (mainran != 2) {
            return;
        }
        continue_flag[0] = 0;
        status[0]        = STATUS_READY;

        /* Execute level reset if requested */
        if (lvl_reset_flag[0] == 1) {
            lvl_buffer[4] = 0xBB;
            sFLASH_EraseSector(0xF8000);
            sFLASH_WriteBuffer(lvl_buffer, 0xF8000, 5);
            status[0] = STATUS_LEVEL_RESET;
        }

        sFLASH_ReadBuffer(lvl_buffer_read, 0xF8000, 5);

        volatile int tmp_page = -1;

        if (write_flag[0] == 1) {
            write_flag[0] = 0;

            /* Bulk erase can take many seconds; extend IWDG if enabled */
            IWDG_EnterCriticalSection(26000);
            sFLASH_EraseBulk();
            IWDG_ExitCriticalSection();
            Delay(10);

            status[0] = STATUS_WRITE_DONE;
            if (use_graphical_status) {
                LCD_fill_screen(COLOR_BLACK);
                LCD_draw_string(0, 0,  "Writing- ", COLOR_WHITE, COLOR_BLACK, 2);
                LCD_draw_string(0, 20, "Block#: ",  COLOR_WHITE, COLOR_BLACK, 2);
                Delay(10);
            }

            for (uint32_t i = 0; i < 256; i++) {
                while (status[0] == STATUS_WRITE_DONE && mainran == 2) {
                    feed_wdg();
                }
                if (mainran != 2) {
                    return;
                }

                uint32_t addr = i * BUFFER_SIZE;
                LCD_flash_write_async(addr, BUFFER_SIZE, buffer);

                if (use_graphical_status) {
                    char block_str[10];
                    snprintf(block_str, sizeof(block_str), "%u", (unsigned int)i);
                    LCD_draw_string(72, 20, block_str, COLOR_WHITE, COLOR_BLACK, 2);
                }

                while (!LCD_is_flash_write_complete()) {
                    feed_wdg();
                }

                status[0] = STATUS_WRITE_DONE;
            }
        } else {
            /* Reading Flash block by block */
            if (use_graphical_status) {
                LCD_fill_screen(COLOR_BLACK);
                LCD_draw_string(0, 0,  "Reading- ", COLOR_WHITE, COLOR_BLACK, 2);
                LCD_draw_string(0, 20, "Block#: ",  COLOR_WHITE, COLOR_BLACK, 2);
                Delay(10);
            }

            while (status[0] != STATUS_OPERATION_COMPLETE && mainran == 2) {
                feed_wdg();
                if (tmp_page != page[0]) {
                    status[0] = STATUS_START_READ;
                    tmp_page  = page[0];
                    uint32_t addr = (uint32_t)page[0] * BUFFER_SIZE;

                    if (use_graphical_status) {
                        char block_str[10];
                        snprintf(block_str, sizeof(block_str), "%d", page[0]);
                        LCD_draw_string(72, 20, block_str, COLOR_WHITE, COLOR_BLACK, 2);
                    }

                    LCD_flash_read_async(addr, BUFFER_SIZE, buffer, BUFFER_SIZE);
                    while (!LCD_is_flash_read_complete()) {
                        feed_wdg();
                    }

                    status[0] = STATUS_READ_DONE;
                }
            }
        }

        if (use_graphical_status) {
            LCD_fill_screen(COLOR_BLACK);
            LCD_draw_string(0, 0, "Done !", COLOR_WHITE, COLOR_BLACK, 2);
        }
        status[0] = STATUS_OPERATION_COMPLETE;
    } else {
        /* Error reading Flash ID: pulse backlight 3 times, then fall back to mainScreen() */
        for (uint8_t k = 0; k < 3; k++) {
            PWM_SetDutyCycle(50);
            Delay(1000);
            feed_wdg();
            PWM_SetDutyCycle(0);
            Delay(1000);
            feed_wdg();
        }
        PWM_SetDutyCycle(50);
        FlashID_error = true;
        status[0]     = STATUS_ERROR;
        mainran       = 1;
    }

    /* Stay in flashScreen until debugger changes mainran */
    while (mainran == 2) {
        feed_wdg();
    }
}

/**
 * @brief Main program entry point
 */
int main(void)
{
    setup();

    /* Verify SPI flash JEDEC ID (retry up to 3 times) */
    FlashID_error = true;
    for (uint8_t tries = 0; tries < 3; tries++) {
        Delay(100);
        FlashID = sFLASH_ReadID();
        if (FlashID != 0 && FlashID != 0xFFFFFFUL) {
            FlashID_error = false;
            break;
        }
    }

#if ENABLE_IWDG
    /* 20s timeout matches 10s LPTIM periodic STOP-mode wake in sleep_wake.c */
    IWDG_Init(20000);
#endif

    while (1) {
        feed_wdg();

        if (mainran == 0 || mainran == 1) {
            mainran = 1;
            mainScreen();
        } else if (mainran == 2 && !FlashID_error) {
            flashScreen();
        } else if (mainran == 3) {
            uint32_t anim_addr = 0x124710;
            LCD_Window lcdAnimWindow = {0, 0, 128 - 1, 160 - 1};
            LCD_animation(lcdAnimWindow, 52, anim_addr);
        }
    }
}

/**
 * @brief Simple busy-wait delay function
 */
void Delay(volatile uint32_t count)
{
    volatile uint32_t t_delay = count * 0x500;
    for (; t_delay > 0; t_delay--);
}

void GPIO_Off(GPIO_Module *GPIOx, uint16_t Pin) { GPIO_ResetBits(GPIOx, Pin); }
void GPIO_On(GPIO_Module *GPIOx, uint16_t Pin)  { GPIO_SetBits(GPIOx, Pin); }

/**
 * @brief Initialize a GPIO pin with specified mode (inputs default to pull-up)
 */
void GPIO_Init(GPIO_Module *GPIOx, uint16_t Pin, uint32_t GpioMode)
{
    GPIO_InitType GPIO_InitStructure;

    assert_param(IS_GPIO_ALL_PERIPH(GPIOx));

    if (GPIOx == GPIOA) {
        RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOA, ENABLE);
    } else if (GPIOx == GPIOB) {
        RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOB, ENABLE);
    } else if (GPIOx == GPIOC) {
        RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOC, ENABLE);
    } else if (GPIOx == GPIOF) {
        RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOF, ENABLE);
    } else {
        return;
    }

    if (Pin <= GPIO_PIN_ALL) {
        GPIO_InitStruct(&GPIO_InitStructure);
        GPIO_InitStructure.Pin       = Pin;
        GPIO_InitStructure.GPIO_Mode = GpioMode;
        if (GpioMode == GPIO_MODE_INPUT) {
            GPIO_InitStructure.GPIO_Pull = GPIO_PULL_UP;
        }
        GPIO_InitPeripheral(GPIOx, &GPIO_InitStructure);
    }
}

#ifdef USE_FULL_ASSERT
void assert_failed(const uint8_t *expr, const uint8_t *file, uint32_t line)
{
    (void)expr; (void)file; (void)line;
    while (1) {}
}
#endif
