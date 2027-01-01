#define DEBUG_SLEEP           0   /* Keep 0 for battery STOP mode; SWD auto-detection stays active */
#define USE_ULTRA_LOW_POWER   1   /* 1 = zero-backfeed STOP/SWD-light sleep, 0 = display-off light sleep */
#define ENABLE_IWDG           0   /* Set to 1 for standalone 20s watchdog (auto-fed by LPTIM in STOP) */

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
#define BATT_DIV_EN           GPIOA, GPIO_PIN_12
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


#define LOW_BATT_ENTER_PCT         5U
#define LOW_BATT_EXIT_PCT          8U     /* Hysteresis band */
#define LOW_BATT_BACKLIGHT_PCT     10U
#define LOW_BATT_TIMEOUT_SEC       3U
#define CRIT_BATT_CUTOFF_MV        3100U  /* Force STOP below 3.10 V when unplugged */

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
#include "serial_rpc.h"
#include "mosfet_pwm.h"
#include "gallery.h"
#include "settings.h"
#include "serial_boot.h"
#include "oscilloscope.h"
#include "fft_analyzer.h"
#include "tdr.h"
#include "homescreen.h"
#include "snake.h"

static bool s_diag_active = false;

static bool instrument_is_active(void)
{
    return Oscilloscope_IsActive() || FFTAnalyzer_IsActive() || TDR_IsActive();
}

static void instrument_exit_all(void)
{
    if (Oscilloscope_IsActive()) Oscilloscope_Exit();
    if (FFTAnalyzer_IsActive())  FFTAnalyzer_Exit();
    if (TDR_IsActive())          TDR_Exit();
}

static void app_exit_all(void)
{
    instrument_exit_all();
    if (Snake_IsActive())      Snake_Exit();
    if (Settings_IsActive())   Settings_Exit(false);
    if (Gallery_IsActive())    Gallery_Exit();
    if (HomeScreen_IsActive()) HomeScreen_Exit();
    s_diag_active = false;
    Button_SetMultiClickMax(BUTTON_MULTICLICK_MAX);
    Button_SetMultiClickWindow(BUTTON_MULTICLICK_WINDOW_MS);
}

static void apply_sleep_policy(bool low_batt_mode)
{
    if (low_batt_mode) {
        SleepWake_EnableTimeout(LOW_BATT_TIMEOUT_SEC);
    } else if (SerialRPC_IsActive()) {
        SleepWake_EnableTimeout(Settings_GetSerialSleepSec());
    } else if (Gallery_IsActive()) {
        SleepWake_EnableTimeout(Settings_GetGallerySleepSec());
    } else {
        SleepWake_EnableTimeout(Settings_GetMainSleepSec());
    }
}

static void return_to_home(bool low_batt_mode)
{
    app_exit_all();
    HomeScreen_Enter();
    apply_sleep_policy(low_batt_mode);
    SleepWake_ResetTimer();
}

static void enter_diagnostics(bool low_batt_mode)
{
    app_exit_all();
    s_diag_active = true;
    LCD_fill_screen(COLOR_BLACK);
    apply_sleep_policy(low_batt_mode);
    SleepWake_ResetTimer();
}

static void launch_home_app(HomeAppId_t app, bool low_batt_mode, bool *rpc_was_active)
{
    HomeScreen_Exit();
    switch (app) {
    case HOME_APP_DIAG:
        enter_diagnostics(low_batt_mode);
        break;
    case HOME_APP_GALLERY:
        Gallery_Enter();
        if (!Gallery_IsActive()) {
            HomeScreen_Enter();
        }
        apply_sleep_policy(low_batt_mode);
        SleepWake_ResetTimer();
        break;
    case HOME_APP_FFT:
        FFTAnalyzer_Enter();
        apply_sleep_policy(low_batt_mode);
        SleepWake_ResetTimer();
        break;
    case HOME_APP_SCOPE:
        Oscilloscope_Enter();
        apply_sleep_policy(low_batt_mode);
        SleepWake_ResetTimer();
        break;
    case HOME_APP_TDR:
        TDR_Enter();
        apply_sleep_policy(low_batt_mode);
        SleepWake_ResetTimer();
        break;
    case HOME_APP_UART:
        Settings_ApplyOutputsOff();
        if (!SerialRPC_IsActive()) {
            SerialRPC_Init(115200);
        }
        if (rpc_was_active) {
            *rpc_was_active = true;
        }
        SerialRPC_TermClear(COLOR_BLACK);
        apply_sleep_policy(low_batt_mode);
        SleepWake_ResetTimer();
        break;
    case HOME_APP_SETTINGS:
        Settings_Enter();
        apply_sleep_policy(low_batt_mode);
        SleepWake_ResetTimer();
        break;
    case HOME_APP_SNAKE:
        Snake_Enter();
        apply_sleep_policy(low_batt_mode);
        SleepWake_ResetTimer();
        break;
    default:
        HomeScreen_Enter();
        break;
    }
}

/* Set from debugger to switch modes:
 *   1 = mainScreen() (live ADC/status display + USART1 RPC terminal)
 *   3 = LCD_animation()
 */
volatile uint8_t mainran = 1;

/* External SPI2 Flash boot verification */
uint32_t      FlashID       = 0;
volatile bool FlashID_error = false;

/* Ping-pong DMA streaming buffer used by nv3029.c (LCD_StreamFromFlash) and
 * reused as aligned workspace by fft_analyzer.c when FFT mode is active. */
uint8_t __attribute__((aligned(4))) buffer[BUFFER_SIZE] = {0};


volatile RtcSyncMailbox_t g_rtc_sync = {
    0x53435452UL, 0x21434E59UL, 26U, 12U, 8U, 0U, 0U, 0U, 2U, 0U
};

/*
 * Board GPIO Map (verified against stock XD0011V5 firmware)
 *
 * GPIOA
 *  0  ANALOG / INPUT     Spare analog (PA0)
 *  1  ANALOG (ADC CH1)   TV1_VOLTAGE_SENSE (Coil 1)
 *  2  ANALOG (ADC CH2)   TV2_VOLTAGE_SENSE (Coil 2)
 *  3  INPUT PULLDOWN     MIC (Puff sensor, active HIGH, EXTI3)
 *  4  OUTPUT PP, LOW     Spare / NC
 *  5  OUTPUT PP / TIM8   ELEMENT TV1 (MOSFET 1)
 *  6  AF2 (TIM3_CH1)     LCD_BACKLIGHT (PWM2, active LOW)
 *  7  INPUT PULLUP       BUTTON (active LOW, EXTI7)
 *  8  OUTPUT PP, HIGH    FLASH_CS (active LOW)
 *  9  AF0 (SPI2_SCK)     FLASH_SPI_SCLK
 * 10  AF0 (SPI2_MISO)    FLASH_SPI_MISO
 * 11  AF0 (SPI2_MOSI)    FLASH_SPI_MOSI
 * 12  OUTPUT PP, HIGH    BATT_DIV_EN (Q5 battery voltage divider enable)
 * 13  AF0/AF4            SWDIO (boot) -> USART1_RX (AF4)
 * 14  AF0/AF4            SWCLK (boot / EXTI14 STOP wake) -> USART1_TX (AF4)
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
 *  8  OUTPUT PP / TIM1   ELEMENT TV2 (MOSFET 2)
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



bool rtcSetDateTime(uint8_t year, uint8_t month, uint8_t day,
                    uint8_t hour, uint8_t min, uint8_t sec, uint8_t weekday)
{
    RTC_InitType init;
    RTC_DateType date;
    RTC_TimeType time;
    ErrorStatus  st;

    if (month < 1U || month > 12U) month = 1U;
    if (day   < 1U || day   > 31U) day   = 1U;
    if (hour  > 23U)               hour  = 0U;
    if (min   > 59U)               min   = 0U;
    if (sec   > 59U)               sec   = 0U;
    if (weekday < 1U || weekday > 7U) weekday = 1U;

    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, ENABLE);

    init.RTC_AsynchPrediv = 99U;   /* 30 kHz LSI / (99+1) / (299+1) = 1 Hz */
    init.RTC_SynchPrediv  = 299U;
    init.RTC_HourFormat   = RTC_24HOUR_FORMAT;

    date.Year    = year;
    date.Month   = month;
    date.Date    = day;
    date.WeekDay = weekday;

    time.Hours   = hour;
    time.Minutes = min;
    time.Seconds = sec;
    time.H12     = RTC_AM_H12;

    /* Clear BYPS before updating so RTC_ConfigCalendar() waits for shadow sync */
    RTC_EnableWriteProtection(DISABLE);
    RTC_EnableBypassShadow(DISABLE);

    /* Only rewrite RTC->PRE / CTRL if prescaler isn't already set to 99 / 299 */
    bool pre_ok = ((RTC->PRE & 0x007F7FFFUL) == ((99UL << 16) | 299UL));
    st = RTC_ConfigCalendar(RTC_FORMAT_BIN, pre_ok ? NULL : &init, &date, &time, DISABLE);

    /* Re-enable shadow bypass so STOP-mode wakes never stall reads */
    RTC_EnableWriteProtection(DISABLE);
    RTC_EnableBypassShadow(ENABLE);
    RTC_EnableWriteProtection(ENABLE);

    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, DISABLE);
    return (st == SUCCESS);
}
void rtcGetDateTime(uint8_t *year, uint8_t *month, uint8_t *day,
                    uint8_t *hour, uint8_t *min, uint8_t *sec)
{
    RTC_TimeType t;
    RTC_DateType d;

    /* Always read Time first, then Date to keep shadow lock consistent */
    RTC_GetTime(RTC_FORMAT_BIN, &t);
    RTC_GetDate(RTC_FORMAT_BIN, &d);

    if (year)  *year  = d.Year;
    if (month) *month = d.Month;
    if (day)   *day   = d.Date;
    if (hour)  *hour  = t.Hours;
    if (min)   *min   = t.Minutes;
    if (sec)   *sec   = t.Seconds;
}
void rtcSetup(void)
{
    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, ENABLE);

    if (RCC_GetRTCClkSrc() == RCC_RTCCLK_SRC_NONE) {
        RCC_EnableLsi(ENABLE);
        uint32_t guard = 200000UL;
        while ((RCC_GetFlagStatus(RCC_LSCTRL_FLAG_LSIRD) == RESET) && --guard) {}

        RCC_ConfigRtcClk(RCC_RTCCLK_SRC_LSI);
        RCC_EnableRtcClk(ENABLE);

        /* Cold boot default calendar (preserved across soft resets once started) */
        rtcSetDateTime(26U, 12U, 8U, 0U, 0U, 0U, 2U);
    } else {
        /* Warm reset: keep existing time, just ensure shadow bypass is active */
        RTC_EnableWriteProtection(DISABLE);
        RTC_EnableBypassShadow(ENABLE);
        RTC_EnableWriteProtection(ENABLE);
        RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, DISABLE);
    }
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

    GPIO_Init(BATT_DIV_EN, GPIO_MODE_OUTPUT_PP);
    GPIO_On(BATT_DIV_EN);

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

    /* Initialize ADC clocks, calibration, VREFINT, temp sensor, and analog pins */
    VoltageMonitor_Init();

    /* Initialize DMA, Flash, LCD, and 20kHz Backlight PWM (50% initial duty) */
    dma_init();
    LCD_flash_dma_init();
    sFLASH_Init();
    LCD_init();

    PWM_Init(20000);
    PWM_SetDutyCycle(50);
    MosfetPWM_Init();
    /* Button_Init() MUST run before SleepWake_Init() so TIM6 1ms ticks are running */
    Button_Init();
    SleepWake_Init(10);
    Settings_Init(); /* Applies saved brightness & main sleep countdown */
    rtcSetup();

}


bool SerialRPC_OnModeCommand(SerialRpcScreenMode_t mode)
{
    if (mode == SRPC_MODE_TERM) {
        app_exit_all();
        return true;
    }
    if (mode == SRPC_MODE_HOME) {
        app_exit_all();
        HomeScreen_Enter();
        SleepWake_ResetTimer();
        return true;
    }
    if (mode == SRPC_MODE_MAIN) {
        app_exit_all();
        s_diag_active = true;
        LCD_fill_screen(COLOR_BLACK);
        SleepWake_ResetTimer();
        return true;
    }
    if (mode == SRPC_MODE_GALLERY) {
        app_exit_all();
        Gallery_Enter();
        SleepWake_ResetTimer();
        return Gallery_IsActive();
    }
    return false;
}

/**
 * @brief Main application screen loop
 * Boots to the phone-style Home Screen and dispatches all apps, global shortcuts,
 * USART1 RPC/terminal, unified sleep policy, and live telemetry.
 */
void mainScreen(void)
{
    static const bool use_ultra_low_power = (USE_ULTRA_LOW_POWER != 0);
    static const char *last_action_label  = "NONE ";
    static uint8_t     last_clicks        = 0U;
    bool swd_hold_latched = false;
    bool rpc_was_active   = false;
    bool low_batt_mode    = false;

    /* Populate initial battery & temperature readings before painting Home Screen */
    VoltageMonitor_UpdateReadings();
    feed_wdg();

    SleepWake_SetDebugMode(DEBUG_SLEEP != 0);
    return_to_home(low_batt_mode);

    uint32_t last_ui_ms = Button_GetTicks();

    while (mainran == 1) {
        feed_wdg();
        Button_Update();
        if (!instrument_is_active()) {
            Settings_ServiceMicAuto(low_batt_mode);
            if (GPIO_ReadInputDataBit(MIC_PIN) == SET) {
                SleepWake_ResetTimer();
            }
        }

        /* Service 2-wire boot guard + optional 1-wire CC auto-detect */
        bool rpc_ow = SerialRPC_ServiceOneWire(115200, Settings_IsOneWireEnabled());
        bool rpc_2w = SerialRPC_ServiceBootGuard(115200, 5000) ||
                      SerialRPC_ServiceAuto2Wire(115200, 5000, Settings_IsBoot2WireEnabled());
        bool rpc_active = rpc_ow || rpc_2w;

        if (rpc_active != rpc_was_active) {
            rpc_was_active = rpc_active;
            if (rpc_active) {
                app_exit_all();
                SerialRPC_TermClear(COLOR_BLACK);
            } else {
                enter_diagnostics(low_batt_mode);
            }
            apply_sleep_policy(low_batt_mode);
            SleepWake_ResetTimer();
        }
        if (rpc_active) {
            if (!low_batt_mode && Settings_GetSerialSleepSec() == 0U) {
                SleepWake_ResetTimer(); /* NEVER (infinity) sleep in serial mode */
            }
            if (SerialRPC_Poll()) {
                SleepWake_ResetTimer();
            }
            uint32_t boot_baud = SerialRPC_TakePendingBootBaud();
            if (boot_baud != 0UL) {
                app_exit_all();
                SerialBoot_Run(boot_baud);
            }
        }

        /* 7-second hold on PA7: global shortcut from ANY screen/app to UART Mode
         * (or back to SWD/Diagnostics if already in UART Mode). Consumes release
         * so releasing the 7 s hold never triggers UART's 1x exit! */
        if (Button_IsPressed()) {
            if (!swd_hold_latched && (Button_GetPressDuration() >= 7000U)) {
                swd_hold_latched = true;
                Button_IgnoreUntilRelease();
                app_exit_all();
                Settings_ApplyOutputsOff();
                bool now_uart     = SerialRPC_ToggleMode(115200);
                rpc_was_active    = now_uart;
                last_action_label = now_uart ? "UART " : "SWD! ";

                LCD_fill_screen(COLOR_BLACK);
                LCD_draw_string(12, 70, now_uart ? "UART MODE" : "SWD MODE",
                                now_uart ? COLOR_CYAN : COLOR_GREEN, COLOR_BLACK, 2);
                Delay(500);
                if (now_uart) {
                    SerialRPC_TermClear(COLOR_BLACK);
                } else {
                    enter_diagnostics(low_batt_mode);
                }
                apply_sleep_policy(low_batt_mode);
                SleepWake_ResetTimer();
            }
        } else {
            swd_hold_latched = false;
        }

        /* Home Screen: live 1.5 s hold launches selected app immediately & consumes release */
        if (HomeScreen_IsActive() && !SerialRPC_IsActive() &&
            Button_IsPressed() && !Button_WasPressedOnWakeup() && !swd_hold_latched) {
            uint32_t dur = Button_GetPressDuration();
            if ((dur >= HOME_OPEN_HOLD_MS) && (dur < 7000U)) {
                Button_IgnoreUntilRelease();
                launch_home_app(HomeScreen_GetSelected(), low_batt_mode, &rpc_was_active);
            }
        }

        /* Snake Game: live 3.0 s hold exits cleanly back to Home Screen & consumes release */
        if (Snake_IsActive() && !SerialRPC_IsActive() &&
            Button_IsPressed() && !Button_WasPressedOnWakeup() && !swd_hold_latched) {
            uint32_t dur = Button_GetPressDuration();
            if ((dur >= SNAKE_EXIT_HOLD_MS) && (dur < 7000U)) {
                Button_IgnoreUntilRelease();
                return_to_home(low_batt_mode);
            }
        }

        if (Button_IsPressed() || (GPIO_ReadInputDataBit(LP4086_CHRG_PIN) == RESET)) {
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
                if (TDR_IsActive()) {
                    TDR_ZeroCalibrate();
                } else if (Oscilloscope_IsActive()) {
                    Oscilloscope_ToggleHold();
                } else if (Settings_IsActive()) {
                    Settings_NextItem();
                } else if (Gallery_IsActive()) {
                    return_to_home(low_batt_mode);
                }
                break;
            case BUTTON_STATE_VERY_LONG_PRESS:
                last_action_label = "VLONG";
                if (Settings_IsActive()) {
                    Settings_Exit(true);
                    return_to_home(low_batt_mode);
                }
                break;
            default:
                break;
            }
            Button_ClearAction();
        }

        /* Handle finalized multi-click sequences */
        uint8_t clicks = Button_GetMultiClickCount();
        if (clicks > 0U) {
            last_clicks = clicks;
            SleepWake_ResetTimer();
            Button_ClearMultiClickCount();

            if (SerialRPC_IsActive()) {
                /* Single short press exits UART Mode back to SWD / Diagnostics */
                if (clicks == 1U) {
                    SerialRPC_ReleaseToSWD();
                    rpc_was_active = false;
                    enter_diagnostics(low_batt_mode);
                }
            } else if (HomeScreen_IsActive()) {
                if (clicks == 1U) {
                    HomeScreen_Next();
                } else if (clicks == 2U) {
                    HomeScreen_Prev();
                }
            } else if (Snake_IsActive()) {
                if (clicks == 1U) {
                    Snake_TurnLeft();
                } else if (clicks == 2U) {
                    Snake_TurnRight();
                }
            } else if (TDR_IsActive()) {
                if (clicks == 1U) {
                    TDR_NextRange();
                } else if (clicks == 2U) {
                    TDR_NextVF();
                } else if (clicks == 3U) {
                    return_to_home(low_batt_mode);
                } else if (clicks >= 4U) {
                    TDR_ToggleHwMode();
                }
            } else if (Oscilloscope_IsActive()) {
                if (clicks == 1U) {
                    Oscilloscope_NextTimebase();
                } else if (clicks == 2U) {
                    Oscilloscope_NextPin();
                } else if (clicks == 3U) {
                    return_to_home(low_batt_mode);
                } else if (clicks >= 4U) {
                    Oscilloscope_ToggleTrigEdge();
                }
            } else if (FFTAnalyzer_IsActive()) {
                if (clicks == 1U) {
                    FFTAnalyzer_NextRange();
                } else if (clicks == 2U) {
                    FFTAnalyzer_SecondaryAction();
                } else if (clicks >= 3U) {
                    return_to_home(low_batt_mode);
                }
            } else if (Settings_IsActive()) {
                if (clicks >= 10U) {
                    Settings_Exit(false);
                    SerialBoot_Run(SBOOT_DEFAULT_BAUD);
                } else if (clicks == 1U) {
                    Settings_Adjust(+1);
                    if (!Settings_IsActive()) {
                        return_to_home(low_batt_mode);
                    }
                } else if (clicks == 2U) {
                    Settings_Adjust(-1);
                    if (!Settings_IsActive()) {
                        return_to_home(low_batt_mode);
                    }
                } else if (clicks >= 3U) {
                    Settings_Exit(true);
                    return_to_home(low_batt_mode);
                }
            } else if (Gallery_IsActive()) {
                if (clicks == 1U)      Gallery_Next();
                else if (clicks == 2U) Gallery_TogglePause();
                else if (clicks == 3U) Gallery_Prev();
            } else if (s_diag_active) {
                if (clicks >= 10U) {
                    s_diag_active = false;
                    Settings_Enter();
                    apply_sleep_policy(low_batt_mode);
                } else if (clicks >= 5U) {
                    return_to_home(low_batt_mode);
                }
            }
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
            app_exit_all();
            if (use_ultra_low_power) {
                while (1) {
                    Settings_ApplyOutputsOff();
                    SleepWake_EnterUltraLowPower();

                    /* Allow debugger to switch modes cleanly out of sleep */
                    if (mainran != 1) {
                        SleepWake_RestoreFullPower();
                        break;
                    }

                    if (SleepWake_HandleUltraLowPowerWake()) {
                        Settings_RestorePadGpio();
                        if (low_batt_mode) {
                            PWM_SetDutyCycle(LOW_BATT_BACKLIGHT_PCT);
                        } else {
                            PWM_SetDutyCycle(Settings_GetBrightnessPct());
                        }

                        if (Button_IsPressed()) {
                            Button_SetPressedOnWakeup();
                        }
                        bool mic_wake = (GPIO_ReadInputDataBit(MIC_PIN) == SET);
                        if (mic_wake) {
                            Settings_ServiceMicAuto(low_batt_mode);
                        }
                        VoltageMonitor_UpdateReadings();
                        if (!SerialRPC_IsActive()) {
                            return_to_home(low_batt_mode);
                        } else {
                            apply_sleep_policy(low_batt_mode);
                            SleepWake_ResetTimer();
                        }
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

        if (TDR_IsActive()) {
            TDR_Update();
        } else if (Oscilloscope_IsActive()) {
            Oscilloscope_Update();
        } else if (FFTAnalyzer_IsActive()) {
            FFTAnalyzer_Update();
        } else if (Snake_IsActive()) {
            Snake_Update();
        } else if (Gallery_IsActive()) {
            Gallery_Update();
        } else if (Settings_IsActive()) {
            Settings_Update();
        } else if (HomeScreen_IsActive()) {
            HomeScreen_Update(false);
        }

        /* Throttle ADC telemetry + Diagnostics UI (150 ms normally, 1500 ms in instruments) */
        uint32_t now = Button_GetTicks();
        uint32_t ui_period_ms = instrument_is_active() ? 1500U : 150U;
        if ((now - last_ui_ms) >= ui_period_ms) {
            last_ui_ms = now;

            /* Always keep telemetry fresh (restore 8 MHz software-triggered ADC first) */
            if (TDR_IsActive()) {
                TDR_PrepareForTelemetry();
            } else if (Oscilloscope_IsActive()) {
                Oscilloscope_PrepareForTelemetry();
            } else if (FFTAnalyzer_IsActive()) {
                FFTAnalyzer_PrepareForTelemetry();
            }
            VoltageMonitor_UpdateReadings();
            if (g_rtc_sync.apply_flag == 1U) {
                g_rtc_sync.apply_flag = 0U;
                rtcSetDateTime(g_rtc_sync.year, g_rtc_sync.month, g_rtc_sync.day,
                               g_rtc_sync.hour, g_rtc_sync.min, g_rtc_sync.sec,
                               g_rtc_sync.weekday);
            }

            /* Enforce Tier 1 / Tier 2 battery safety across all screens and apps */
            bool isCharging = (GPIO_ReadInputDataBit(LP4086_CHRG_PIN) == RESET);
            bool valid_batt = (g_voltage_readings.batt_mv >= 1500U);

            /* Tier 2: Critical voltage protection (< 3.10 V unplugged) -> warn and force STOP */
            if (valid_batt && !isCharging && (g_voltage_readings.batt_mv < CRIT_BATT_CUTOFF_MV)) {
                app_exit_all();
                MosfetPWM_AllOff();
                Settings_ServiceMicAuto(true);
                PWM_SetDutyCycle(LOW_BATT_BACKLIGHT_PCT);
                LCD_fill_screen(COLOR_BLACK);
                LCD_draw_string(10, 56, "LOW BATT!", COLOR_RED, COLOR_BLACK, 2);
                LCD_draw_string(18, 84, "PLUG IN USB", COLOR_YELLOW, COLOR_BLACK, 1);
                Delay(1500);
                SleepWake_EnterUltraLowPower();
                while (!SleepWake_HandleUltraLowPowerWake()) {
                    SleepWake_EnterUltraLowPower();
                }
                Settings_RestorePadGpio();
                VoltageMonitor_UpdateReadings();
                if (!SerialRPC_IsActive()) {
                    return_to_home(low_batt_mode);
                }
                continue;
            }

            /* Tier 1: Low-battery saver (<= 5% enter, > 8% or charging exit) */
            if (isCharging || (valid_batt && g_voltage_readings.batt_percent > LOW_BATT_EXIT_PCT)) {
                if (low_batt_mode) {
                    low_batt_mode = false;
                    PWM_SetDutyCycle(Settings_GetBrightnessPct());
                    apply_sleep_policy(low_batt_mode);
                }
            } else if (valid_batt && g_voltage_readings.batt_percent <= LOW_BATT_ENTER_PCT) {
                if (!low_batt_mode) {
                    low_batt_mode = true;
                    MosfetPWM_AllOff();
                    Settings_ServiceMicAuto(true);
                    if (Gallery_IsActive()) {
                        return_to_home(low_batt_mode);
                    }
                    PWM_SetDutyCycle(LOW_BATT_BACKLIGHT_PCT);
                    apply_sleep_policy(low_batt_mode);
                }
            }

            if (s_diag_active && (!SerialRPC_IsActive() || SerialRPC_IsMainScreenMode())) {
                uint8_t  button_cur_state = GPIO_ReadInputDataBit(BUTTON_PIN);
                uint32_t press_duration   = Button_GetPressDuration();
                bool     micInput         = (GPIO_ReadInputDataBit(MIC_PIN) == SET);
                bool     battOk           = (g_voltage_readings.batt_mv >= 3400U);
                bool     swdConn          = SleepWake_IsSWDConnected();

                /* Bottom status bar (y = 120..155) — no overlap on y = 140..155 */
                LCD_draw_string(0, 120, micInput ? "MIC IN" : "NO MIC", COLOR_YELLOW, COLOR_BLACK, 2);
                if (low_batt_mode) {
                    LCD_draw_string(0, 140, "LOW BATT! ", COLOR_RED, COLOR_BLACK, 2);
                } else {
                    LCD_draw_string(0,  140, battOk ? "BAT OK" : "BAT LO", battOk ? COLOR_GREEN : COLOR_RED, COLOR_BLACK, 2);
                    LCD_draw_string(78, 140, "CHRG", isCharging ? COLOR_GREEN : COLOR_RED, COLOR_BLACK, 2);
                }

                LCD_FillRect(126, 0, 2, 160, button_cur_state ? COLOR_BLACK : COLOR_BLUE);

                /* Top telemetry block (y = 0..69) */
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

                snprintf(line_str, sizeof(line_str), "LCD ID:%02X%02X%02X-%02X%02X%02X",
                         (unsigned int)spi_rx_data_04[0], (unsigned int)spi_rx_data_04[1], (unsigned int)spi_rx_data_04[2],
                         (unsigned int)spi_rx_data_d3[0], (unsigned int)spi_rx_data_d3[1], (unsigned int)spi_rx_data_d3[2]);
                LCD_draw_string(0, 40, line_str, COLOR_YELLOW, COLOR_BLACK, 1);

                snprintf(line_str, sizeof(line_str), "BTN:%5u ms",
                         (unsigned int)press_duration);
                LCD_draw_string(0, 50, line_str, COLOR_CYAN, COLOR_BLACK, 1);

                LCD_draw_string(0, 60,
                                Button_WasPressedOnWakeup() ? "HELD@WAKE           " : "5x:Home   10x:Set   ",
                                Button_WasPressedOnWakeup() ? COLOR_RED : COLOR_DARKGREY, COLOR_BLACK, 1);

                /* Middle-left status (x = 0..77) */
                LCD_draw_string(0, 75, swdConn ? "SWD:ON " : "SWD:OFF",
                                swdConn ? COLOR_GREEN : COLOR_DARKGREY, COLOR_BLACK, 1);

                snprintf(line_str, sizeof(line_str), "ACT:%s", last_action_label);
                LCD_draw_string(0, 87, line_str, COLOR_WHITE, COLOR_BLACK, 1);

                snprintf(line_str, sizeof(line_str), "CLK:%u   ", (unsigned int)last_clicks);
                LCD_draw_string(0, 99, line_str, COLOR_WHITE, COLOR_BLACK, 1);

                uint8_t ry, rmo, rd, rh, rmi, rs;
                rtcGetDateTime(&ry, &rmo, &rd, &rh, &rmi, &rs);
                snprintf(line_str, sizeof(line_str), "20%02u-%02u-%02u %02u:%02u:%02u",
                         (unsigned int)ry, (unsigned int)rmo, (unsigned int)rd,
                         (unsigned int)rh, (unsigned int)rmi, (unsigned int)rs);
                LCD_draw_string(0, 109, line_str, COLOR_WHITE, COLOR_BLACK, 1);

                /* Sleep countdown (seconds), '--' green while charging, or '--' cyan when Never sleep */
                if (isCharging) {
                    LCD_draw_string(80, 120, "--", COLOR_GREEN, COLOR_BLACK, 2);
                } else if (!SleepWake_IsTimeoutEnabled()) {
                    LCD_draw_string(80, 120, "--", COLOR_CYAN, COLOR_BLACK, 2);
                } else {
                    char timeRemainingStr[8];
                    uint32_t timeRemaining = SleepWake_GetTimeRemaining();
                    snprintf(timeRemainingStr, sizeof(timeRemainingStr), "%02u", (unsigned int)timeRemaining);
                    LCD_draw_string(80, 120, timeRemainingStr, COLOR_YELLOW, COLOR_BLACK, 2);
                }
            }
        }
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
