/**
 * @file settings.c
 * @brief Two-page 128x160 Settings UI with SPI Flash persistence, PAD GPIO control,
 *        and manual/MIC-auto MOSFET output control.
 */

#include "settings.h"
#include "main.h"
#include "nv3029.h"
#include "spi_flash.h"
#include "pwm.h"
#include "mosfet_pwm.h"
#include "serial_rpc.h"
#include "sleep_wake.h"
#include "button.h"
#include "n32g031_gpio.h"
#include "n32g031_rcc.h"
#include <stdio.h>
#include <string.h>

#ifndef MIC_PIN
  #define MIC_PIN           GPIOA, GPIO_PIN_3
#endif
#ifndef GPIO_PA4
  #define GPIO_PA4          GPIOA, GPIO_PIN_4
#endif
#ifndef LP4086_ISET_PIN
  #define LP4086_ISET_PIN   GPIOB, GPIO_PIN_0
#endif

/* 10 discrete sleep countdown levels (10 s .. 60 s) */
static const uint16_t k_sleep_sec[10] = { 10U, 15U, 20U, 25U, 30U, 35U, 40U, 45U, 50U, 60U };
/* 6 PWM frequency presets for TV1/TV2 */
static const uint32_t k_pwm_freq[6]   = { 100UL, 500UL, 1000UL, 5000UL, 10000UL, 20000UL };
static const char    *k_pwm_lbl[6]    = { "100Hz", "500Hz", " 1kHz", " 5kHz", "10kHz", "20kHz" };

/* 11x5 pixel infinity glyph bitmap (bit 10 = leftmost pixel) */
static const uint16_t k_inf_glyph[5] = {
    0x038EU, /* .###...###. */
    0x0451U, /* #...#.#...# */
    0x0421U, /* #....#....# */
    0x0451U, /* #...#.#...# */
    0x038EU  /* .###...###. */
};

typedef enum {
    SET_BRIGHT = 0,
    SET_MAIN_SLEEP,
    SET_GAL_SLEEP,
    SET_ONEWIRE_EN,
    SET_SER_SLEEP,
    SET_TV1_EN,
    SET_TV1_PWM,
    SET_TV2_EN,
    SET_TV2_PWM,
    SET_PWM_FREQ,
    SET_PA4_EN,
    SET_CHRG_PAUSE,
    SET_PAGE2_NAV,
    SET_P1_COUNT
} SettingPage1Item_t;

typedef enum {
    SET2_HOME_BG = 0,
    SET2_PAD_GPIO,
    SET2_PAGE1_NAV,
    SET2_SAVE_EXIT,
    SET_P2_COUNT
} SettingPage2Item_t;

typedef struct __attribute__((packed)) {
    uint32_t magic;           /* offset 0..3:  SETTINGS_MAGIC ("SET1") */
    uint16_t version;         /* offset 4..5:  SETTINGS_VERSION (1) */
    uint8_t  bright_lvl;      /* offset 6:     1..10 -> 10%..100% */
    uint8_t  main_sleep_idx;  /* offset 7:     0..9 = 10..60s, 10 = NEVER */
    uint8_t  gal_sleep_idx;   /* offset 8:     0..9 = 10..60s, 10 = NEVER */
    uint8_t  ser_sleep_idx;   /* offset 9:     0..9 = 10..60s, 10 = NEVER */
    uint8_t  onewire_en;      /* offset 10:    0 or 1 */
    uint8_t  tv1_pwm_lvl;     /* offset 11:    1..10 -> 10%..100% */
    uint8_t  tv2_pwm_lvl;     /* offset 12:    1..10 -> 10%..100% */
    uint8_t  pwm_freq_idx;    /* offset 13:    0..5 */
    uint8_t  boot_2wire_en;   /* offset 14:    0 = OFF, 1 = auto-start 2-wire UART after boot guard */
    uint8_t  tv_auto_mask;    /* offset 15:    bit 0 = TV1 AUTO, bit 1 = TV2 AUTO */
    uint8_t  home_bg_en;      /* offset 16:    0 = dark bg, 1 = SPI flash wallpaper (0xFF -> 1) */
    uint8_t  pad_gpio_en;     /* offset 17:    0 = disabled, 1 = PC14/PC15 RPC GPIO (0xFF -> 0) */
} SettingsPersist_t;

static SettingsPersist_t s_cfg;
static bool              s_active         = false;
static uint8_t           s_page           = 0U; /* 0 = Page 1, 1 = Page 2 */
static uint8_t           s_cursor         = 0U;
static bool              s_pa4_on         = false;
static bool              s_chrg_pause     = false;
static SerialWireMode_t  s_last_wire_mode = SRPC_WIRE_OFF;

static TvOutMode_t       s_tv1_mode       = TV_MODE_OFF;
static TvOutMode_t       s_tv2_mode       = TV_MODE_OFF;
static bool              s_tv1_auto_live  = false;
static bool              s_tv2_auto_live  = false;

/* Tracked PC14 (FSLP) & PC15 (VPSW) directions when PAD GPIO is enabled */
static PadGpioDir_t      s_pad_dir[2]     = { PAD_DIR_IN_PU, PAD_DIR_IN_PU };

static void settings_load_defaults(void)
{
    memset(&s_cfg, 0, sizeof(s_cfg));
    s_cfg.magic          = SETTINGS_MAGIC;
    s_cfg.version        = SETTINGS_VERSION;
    s_cfg.bright_lvl     = 5U;  /* 50% */
    s_cfg.main_sleep_idx = 0U;  /* 10 s */
    s_cfg.gal_sleep_idx  = 2U;  /* 20 s */
    s_cfg.ser_sleep_idx  = 10U; /* NEVER (infinity) */
    s_cfg.onewire_en     = 0U;  /* OFF */
    s_cfg.tv1_pwm_lvl    = 2U;  /* 20% */
    s_cfg.tv2_pwm_lvl    = 2U;  /* 20% */
    s_cfg.pwm_freq_idx   = 2U;  /* 1 kHz */
    s_cfg.boot_2wire_en  = 0U;  /* OFF */
    s_cfg.tv_auto_mask   = 0U;  /* Both OFF */
    s_cfg.home_bg_en     = 1U;  /* ON (SPI Flash wallpaper) */
    s_cfg.pad_gpio_en    = 0U;  /* OFF (PC14/PC15 locked) */
}

static void pad_gpio_apply_hw(PadGpioId_t id, PadGpioDir_t dir)
{
    GPIO_InitType gpio_init;
    uint16_t pin = (id == PAD_GPIO_PC14) ? GPIO_PIN_14 : GPIO_PIN_15;

    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOC, ENABLE);
    GPIO_InitStruct(&gpio_init);
    gpio_init.Pin = pin;

    switch (dir) {
    case PAD_DIR_IN_PD:
        gpio_init.GPIO_Mode = GPIO_MODE_INPUT;
        gpio_init.GPIO_Pull = GPIO_PULL_DOWN;
        GPIO_InitPeripheral(GPIOC, &gpio_init);
        break;
    case PAD_DIR_IN_FL:
        gpio_init.GPIO_Mode = GPIO_MODE_INPUT;
        gpio_init.GPIO_Pull = GPIO_NO_PULL;
        GPIO_InitPeripheral(GPIOC, &gpio_init);
        break;
    case PAD_DIR_OUT_0:
        gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
        gpio_init.GPIO_Pull = GPIO_NO_PULL;
        GPIO_InitPeripheral(GPIOC, &gpio_init);
        GPIO_ResetBits(GPIOC, pin);
        break;
    case PAD_DIR_OUT_1:
        gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
        gpio_init.GPIO_Pull = GPIO_NO_PULL;
        GPIO_InitPeripheral(GPIOC, &gpio_init);
        GPIO_SetBits(GPIOC, pin);
        break;
    case PAD_DIR_IN_PU:
    default:
        gpio_init.GPIO_Mode = GPIO_MODE_INPUT;
        gpio_init.GPIO_Pull = GPIO_PULL_UP;
        GPIO_InitPeripheral(GPIOC, &gpio_init);
        break;
    }
}

static void pad_gpio_reset_defaults(void)
{
    s_pad_dir[0] = PAD_DIR_IN_PU;
    s_pad_dir[1] = PAD_DIR_IN_PU;
    pad_gpio_apply_hw(PAD_GPIO_PC14, PAD_DIR_IN_PU);
    pad_gpio_apply_hw(PAD_GPIO_PC15, PAD_DIR_IN_PU);
}

bool Settings_PadGpioConfigure(PadGpioId_t id, PadGpioDir_t dir)
{
    if (!Settings_IsPadGpioEnabled() || ((uint8_t)id > 1U)) {
        return false;
    }
    s_pad_dir[(uint8_t)id] = dir;
    pad_gpio_apply_hw(id, dir);
    return true;
}

uint8_t Settings_PadGpioRead(PadGpioId_t id)
{
    if ((uint8_t)id > 1U) {
        return 0U;
    }
    uint16_t pin = (id == PAD_GPIO_PC14) ? GPIO_PIN_14 : GPIO_PIN_15;
    if (s_pad_dir[(uint8_t)id] == PAD_DIR_OUT_1) {
        return 1U;
    }
    if (s_pad_dir[(uint8_t)id] == PAD_DIR_OUT_0) {
        return 0U;
    }
    return (GPIO_ReadInputDataBit(GPIOC, pin) == SET) ? 1U : 0U;
}

bool Settings_PadGpioIsOutput(PadGpioId_t id)
{
    if ((uint8_t)id > 1U) {
        return false;
    }
    PadGpioDir_t d = s_pad_dir[(uint8_t)id];
    return (d == PAD_DIR_OUT_0) || (d == PAD_DIR_OUT_1);
}

void Settings_RestorePadGpio(void)
{
    if (Settings_IsPadGpioEnabled()) {
        pad_gpio_apply_hw(PAD_GPIO_PC14, s_pad_dir[0]);
        pad_gpio_apply_hw(PAD_GPIO_PC15, s_pad_dir[1]);
    }
}

static void settings_apply_outputs(void)
{
    uint32_t freq     = k_pwm_freq[s_cfg.pwm_freq_idx];
    bool     mic_high = (GPIO_ReadInputDataBit(MIC_PIN) == SET);
    bool     tv1_act  = (s_tv1_mode == TV_MODE_ON) || ((s_tv1_mode == TV_MODE_AUTO) && mic_high);
    bool     tv2_act  = (s_tv2_mode == TV_MODE_ON) || ((s_tv2_mode == TV_MODE_AUTO) && mic_high);

    if (tv1_act) {
        SerialRPC_OnPwmCommand(1U, freq, (uint8_t)(s_cfg.tv1_pwm_lvl * 10U));
    } else {
        SerialRPC_OnPwmCommand(1U, freq, 0U);
    }
    s_tv1_auto_live = (s_tv1_mode == TV_MODE_AUTO) && mic_high;

    if (tv2_act) {
        SerialRPC_OnPwmCommand(2U, freq, (uint8_t)(s_cfg.tv2_pwm_lvl * 10U));
    } else {
        SerialRPC_OnPwmCommand(2U, freq, 0U);
    }
    s_tv2_auto_live = (s_tv2_mode == TV_MODE_AUTO) && mic_high;

    if (!tv1_act && !tv2_act) {
        MosfetPWM_AllOff();
    }

    if (s_pa4_on)     GPIO_On(GPIO_PA4);        else GPIO_Off(GPIO_PA4);
    if (s_chrg_pause) GPIO_On(LP4086_ISET_PIN); else GPIO_Off(LP4086_ISET_PIN);
}

static void draw_infinity_symbol(uint8_t x, uint8_t y, uint16_t fg, uint16_t bg)
{
    LCD_FillRect(x, y, 13U, 8U, bg);
    for (uint8_t r = 0U; r < 5U; r++) {
        uint16_t bits = k_inf_glyph[r];
        for (uint8_t c = 0U; c < 11U; c++) {
            if ((bits & (1U << (10U - c))) != 0U) {
                LCD_FillRect((uint8_t)(x + 1U + c), (uint8_t)(y + 1U + r), 1U, 1U, fg);
            }
        }
    }
}

static void draw_row_p1(uint8_t idx)
{
    static const char * const k_names[SET_P1_COUNT] = {
        "BRIGHT   :",
        "MAIN SLP :",
        "GAL SLP  :",
        "1W SERIAL:",
        "SER SLP  :",
        "TV1 (PA5):",
        "TV1 PWM  :",
        "TV2 (PB8):",
        "TV2 PWM  :",
        "PWM FREQ :",
        "PA4 OUT  :",
        "CHRG PAUS:",
        "PAGE 2 >  "
    };
    static const char * const k_tv_labels[3] = { "OFF   ", "AUTO  ", "ON!   " };
    static const uint16_t     k_tv_colors[3] = { COLOR_DARKGREY, COLOR_CYAN, COLOR_RED };

    uint16_t y   = (uint16_t)(11U + (idx * 10U));
    bool     sel = (idx == s_cursor);
    uint16_t bg  = sel ? COLOR_BLUE : COLOR_BLACK;
    uint16_t fg  = sel ? COLOR_WHITE : COLOR_CYAN;
    uint16_t vfg = sel ? COLOR_YELLOW : COLOR_WHITE;

    char val[10];
    bool draw_inf = false;

    switch (idx) {
    case SET_BRIGHT:
        snprintf(val, sizeof(val), "%3u%%  ", (unsigned int)(s_cfg.bright_lvl * 10U));
        break;
    case SET_MAIN_SLEEP:
        if (s_cfg.main_sleep_idx >= 10U) {
            snprintf(val, sizeof(val), "      ");
            draw_inf = true;
            vfg = COLOR_GREEN;
        } else {
            snprintf(val, sizeof(val), "%3us  ", (unsigned int)k_sleep_sec[s_cfg.main_sleep_idx]);
        }
        break;
    case SET_GAL_SLEEP:
        if (s_cfg.gal_sleep_idx >= 10U) {
            snprintf(val, sizeof(val), "      ");
            draw_inf = true;
            vfg = COLOR_GREEN;
        } else {
            snprintf(val, sizeof(val), "%3us  ", (unsigned int)k_sleep_sec[s_cfg.gal_sleep_idx]);
        }
        break;
    case SET_ONEWIRE_EN:
        if (!s_cfg.onewire_en) {
            snprintf(val, sizeof(val), "OFF   ");
            vfg = COLOR_DARKGREY;
        } else {
            SerialWireMode_t wm = SerialRPC_GetWireMode();
            if (wm == SRPC_WIRE_1W_PA13)      snprintf(val, sizeof(val), "ON:A13");
            else if (wm == SRPC_WIRE_1W_PA14) snprintf(val, sizeof(val), "ON:A14");
            else                              snprintf(val, sizeof(val), "ON:SCN");
            vfg = COLOR_GREEN;
        }
        break;
    case SET_SER_SLEEP:
        if (s_cfg.ser_sleep_idx >= 10U) {
            snprintf(val, sizeof(val), "      ");
            draw_inf = true;
            vfg = COLOR_GREEN;
        } else {
            snprintf(val, sizeof(val), "%3us  ", (unsigned int)k_sleep_sec[s_cfg.ser_sleep_idx]);
        }
        break;
    case SET_TV1_EN:
        snprintf(val, sizeof(val), "%s", k_tv_labels[(uint8_t)s_tv1_mode % 3U]);
        vfg = k_tv_colors[(uint8_t)s_tv1_mode % 3U];
        break;
    case SET_TV1_PWM:
        snprintf(val, sizeof(val), "%3u%%  ", (unsigned int)(s_cfg.tv1_pwm_lvl * 10U));
        break;
    case SET_TV2_EN:
        snprintf(val, sizeof(val), "%s", k_tv_labels[(uint8_t)s_tv2_mode % 3U]);
        vfg = k_tv_colors[(uint8_t)s_tv2_mode % 3U];
        break;
    case SET_TV2_PWM:
        snprintf(val, sizeof(val), "%3u%%  ", (unsigned int)(s_cfg.tv2_pwm_lvl * 10U));
        break;
    case SET_PWM_FREQ:
        snprintf(val, sizeof(val), "%s ", k_pwm_lbl[s_cfg.pwm_freq_idx]);
        break;
    case SET_PA4_EN:
        snprintf(val, sizeof(val), s_pa4_on ? "ON    " : "OFF   ");
        vfg = s_pa4_on ? COLOR_GREEN : COLOR_DARKGREY;
        break;
    case SET_CHRG_PAUSE:
        snprintf(val, sizeof(val), s_chrg_pause ? "ON    " : "OFF   ");
        vfg = s_chrg_pause ? COLOR_YELLOW : COLOR_DARKGREY;
        break;
    case SET_PAGE2_NAV:
        snprintf(val, sizeof(val), "[1x]  ");
        fg  = sel ? COLOR_YELLOW : COLOR_CYAN;
        vfg = COLOR_YELLOW;
        break;
    default:
        val[0] = '\0';
        break;
    }

    LCD_FillRect(0U, (uint8_t)y, NV3029_WIDTH, 9U, bg);
    LCD_draw_string(0U, y, sel ? ">" : " ", COLOR_YELLOW, bg, 1U);
    LCD_draw_string(6U, y, k_names[idx], fg, bg, 1U);
    LCD_draw_string(74U, y, val, vfg, bg, 1U);
    if (draw_inf) {
        draw_infinity_symbol(80U, (uint8_t)y, vfg, bg);
    }
}

static void draw_row_p2(uint8_t idx)
{
    static const char * const k_names2[SET_P2_COUNT] = {
        "HOME BG  :",
        "PAD GPIO :",
        "< PAGE 1  ",
        "SAVE&EXIT "
    };

    uint16_t y   = (uint16_t)(15U + (idx * 14U));
    bool     sel = (idx == s_cursor);
    uint16_t bg  = sel ? COLOR_BLUE : COLOR_BLACK;
    uint16_t fg  = sel ? COLOR_WHITE : COLOR_CYAN;
    uint16_t vfg = sel ? COLOR_YELLOW : COLOR_WHITE;

    char val[10];
    switch (idx) {
    case SET2_HOME_BG:
        snprintf(val, sizeof(val), s_cfg.home_bg_en ? "ON    " : "OFF   ");
        vfg = s_cfg.home_bg_en ? COLOR_GREEN : COLOR_DARKGREY;
        break;
    case SET2_PAD_GPIO:
        snprintf(val, sizeof(val), s_cfg.pad_gpio_en ? "ON    " : "OFF   ");
        vfg = s_cfg.pad_gpio_en ? COLOR_GREEN : COLOR_DARKGREY;
        break;
    case SET2_PAGE1_NAV:
        snprintf(val, sizeof(val), "[1x]  ");
        fg  = sel ? COLOR_YELLOW : COLOR_CYAN;
        vfg = COLOR_YELLOW;
        break;
    case SET2_SAVE_EXIT:
        snprintf(val, sizeof(val), "[1x]  ");
        fg  = sel ? COLOR_YELLOW : COLOR_GREEN;
        vfg = COLOR_GREEN;
        break;
    default:
        val[0] = '\0';
        break;
    }

    LCD_FillRect(0U, (uint8_t)y, NV3029_WIDTH, 11U, bg);
    LCD_draw_string(0U,  (uint16_t)(y + 1U), sel ? ">" : " ", COLOR_YELLOW, bg, 1U);
    LCD_draw_string(6U,  (uint16_t)(y + 1U), k_names2[idx], fg, bg, 1U);
    LCD_draw_string(74U, (uint16_t)(y + 1U), val, vfg, bg, 1U);
}

static void draw_row(uint8_t idx)
{
    if (s_page == 0U) {
        draw_row_p1(idx);
    } else {
        draw_row_p2(idx);
    }
}

static void draw_full_page(void)
{
    LCD_fill_screen(COLOR_BLACK);
    LCD_FillRect(0U, 0U, NV3029_WIDTH, 9U, COLOR_CYAN);
    LCD_draw_string(28U, 1U, (s_page == 0U) ? "SETTINGS 1/2" : "SETTINGS 2/2",
                    COLOR_BLACK, COLOR_CYAN, 1U);

    if (s_page == 0U) {
        for (uint8_t i = 0U; i < SET_P1_COUNT; i++) {
            draw_row_p1(i);
        }
    } else {
        for (uint8_t i = 0U; i < SET_P2_COUNT; i++) {
            draw_row_p2(i);
        }
        LCD_FillRect(0U, 78U, NV3029_WIDTH, 1U, COLOR_DARKGREY);
        LCD_draw_string(4U,  84U, "HOME BG: Flash slot0", COLOR_DARKGREY, COLOR_BLACK, 1U);
        LCD_draw_string(4U,  96U, "PAD GPIO: PC14/PC15 ", COLOR_DARKGREY, COLOR_BLACK, 1U);
        LCD_draw_string(4U, 106U, " (FSLP/VPSW) !GPIO  ", COLOR_DARKGREY, COLOR_BLACK, 1U);
        LCD_draw_string(4U, 120U, "Boot PC15 pause safe", COLOR_LIGHTGREY, COLOR_BLACK, 1U);
    }

    LCD_FillRect(0U, 141U, NV3029_WIDTH, 1U, COLOR_DARKGREY);
    LCD_draw_string(0U, 143U, "L:Next   1:+/ON      ", COLOR_DARKGREY, COLOR_BLACK, 1U);
    LCD_draw_string(0U, 152U, "2:-/OFF  3:Save&Exit ", COLOR_DARKGREY, COLOR_BLACK, 1U);
}

void Settings_Init(void)
{
    SettingsPersist_t tmp;
    memset(&tmp, 0xFF, sizeof(tmp));
    sFLASH_ReadBuffer((uint8_t *)&tmp, SETTINGS_FLASH_ADDR, (uint16_t)sizeof(tmp));

    if (tmp.magic == SETTINGS_MAGIC && tmp.version == SETTINGS_VERSION &&
        tmp.bright_lvl >= 1U && tmp.bright_lvl <= 10U &&
        tmp.main_sleep_idx <= 10U && tmp.gal_sleep_idx <= 10U &&
        tmp.ser_sleep_idx <= 10U && tmp.onewire_en <= 1U &&
        tmp.tv1_pwm_lvl >= 1U && tmp.tv1_pwm_lvl <= 10U &&
        tmp.tv2_pwm_lvl >= 1U && tmp.tv2_pwm_lvl <= 10U &&
        tmp.pwm_freq_idx < 6U) {
        s_cfg = tmp;
        if (s_cfg.boot_2wire_en > 1U) {
            s_cfg.boot_2wire_en = 0U;
        }
        if (s_cfg.tv_auto_mask == 0xFFU) {
            s_cfg.tv_auto_mask = 0U;
        }
        /* Backward-compatible defaults for older 16-byte SET1 sectors (0xFF erased) */
        if (s_cfg.home_bg_en > 1U) {
            s_cfg.home_bg_en = 1U;
        }
        if (s_cfg.pad_gpio_en > 1U) {
            s_cfg.pad_gpio_en = 0U;
        }
    } else {
        settings_load_defaults();
    }

    /* Restore persisted AUTO modes; static ON and manual GPIOs always boot OFF */
    s_tv1_mode      = (s_cfg.tv_auto_mask & 0x01U) ? TV_MODE_AUTO : TV_MODE_OFF;
    s_tv2_mode      = (s_cfg.tv_auto_mask & 0x02U) ? TV_MODE_AUTO : TV_MODE_OFF;
    s_tv1_auto_live = false;
    s_tv2_auto_live = false;
    s_pa4_on        = false;
    s_chrg_pause    = false;
    s_active        = false;
    s_page          = 0U;
    s_pad_dir[0]    = PAD_DIR_IN_PU;
    s_pad_dir[1]    = PAD_DIR_IN_PU;

    PWM_SetDutyCycle(Settings_GetBrightnessPct());
    SleepWake_EnableTimeout(Settings_GetMainSleepSec());
}

static bool block_has_non_ff(const uint8_t *buf, uint16_t len)
{
    for (uint16_t i = 0U; i < len; i++) {
        if (buf[i] != 0xFFU) {
            return true;
        }
    }
    return false;
}

void Settings_Save(void)
{
    uint8_t hi_backup[SNAKE_HISCORE_MAX_BYTES];
    sFLASH_ReadBuffer(hi_backup, SNAKE_HISCORE_FLASH_ADDR, SNAKE_HISCORE_MAX_BYTES);
    bool keep_hi = block_has_non_ff(hi_backup, SNAKE_HISCORE_MAX_BYTES);

    s_cfg.tv_auto_mask = ((s_tv1_mode == TV_MODE_AUTO) ? 0x01U : 0x00U) |
                         ((s_tv2_mode == TV_MODE_AUTO) ? 0x02U : 0x00U);
    s_cfg.magic   = SETTINGS_MAGIC;
    s_cfg.version = SETTINGS_VERSION;

    sFLASH_EraseSector(SETTINGS_FLASH_ADDR);
    sFLASH_WriteBuffer((uint8_t *)&s_cfg, SETTINGS_FLASH_ADDR, (uint16_t)sizeof(s_cfg));
    if (keep_hi) {
        sFLASH_WriteBuffer(hi_backup, SNAKE_HISCORE_FLASH_ADDR, SNAKE_HISCORE_MAX_BYTES);
    }
}

void Settings_WriteHiScoreBlock(const uint8_t *data, uint16_t len)
{
    if (!data || len == 0U) {
        return;
    }
    if (len > SNAKE_HISCORE_MAX_BYTES) {
        len = SNAKE_HISCORE_MAX_BYTES;
    }

    SettingsPersist_t set_backup;
    sFLASH_ReadBuffer((uint8_t *)&set_backup, SETTINGS_FLASH_ADDR, (uint16_t)sizeof(set_backup));
    bool keep_set = (set_backup.magic == SETTINGS_MAGIC && set_backup.version == SETTINGS_VERSION);

    sFLASH_EraseSector(SETTINGS_FLASH_ADDR);
    if (keep_set) {
        sFLASH_WriteBuffer((uint8_t *)&set_backup, SETTINGS_FLASH_ADDR, (uint16_t)sizeof(set_backup));
    }
    sFLASH_WriteBuffer((uint8_t *)data, SNAKE_HISCORE_FLASH_ADDR, len);
}

void Settings_Enter(void)
{
    s_active         = true;
    s_page           = 0U;
    s_cursor         = 0U;
    s_last_wire_mode = SerialRPC_GetWireMode();
    SleepWake_EnableTimeout(Settings_GetMainSleepSec());
    SleepWake_ResetTimer();
    draw_full_page();
}

void Settings_Exit(bool save)
{
    if (!s_active) return;
    if (save) {
        Settings_Save();
    }
    s_active = false;
    s_page   = 0U;
    SleepWake_EnableTimeout(Settings_GetMainSleepSec());
    SleepWake_ResetTimer();
    LCD_fill_screen(COLOR_BLACK);
}

bool Settings_IsActive(void)
{
    return s_active;
}

uint8_t Settings_GetPage(void)
{
    return s_page;
}

void Settings_NextItem(void)
{
    if (!s_active) return;
    uint8_t prev  = s_cursor;
    uint8_t count = (s_page == 0U) ? (uint8_t)SET_P1_COUNT : (uint8_t)SET_P2_COUNT;
    s_cursor = (uint8_t)((s_cursor + 1U) % count);
    draw_row(prev);
    draw_row(s_cursor);
}

void Settings_Adjust(int8_t delta)
{
    if (!s_active || delta == 0) return;

    if (s_page == 1U) {
        switch (s_cursor) {
        case SET2_HOME_BG:
            s_cfg.home_bg_en = (delta > 0) ? 1U : 0U;
            break;
        case SET2_PAD_GPIO:
            s_cfg.pad_gpio_en = (delta > 0) ? 1U : 0U;
            if (!s_cfg.pad_gpio_en) {
                pad_gpio_reset_defaults();
            }
            break;
        case SET2_PAGE1_NAV:
            if (delta > 0) {
                s_page   = 0U;
                s_cursor = 0U;
                draw_full_page();
                return;
            }
            break;
        case SET2_SAVE_EXIT:
            Settings_Exit(delta > 0);
            return;
        default:
            break;
        }
        draw_row_p2(s_cursor);
        return;
    }

    switch (s_cursor) {
    case SET_BRIGHT:
        if (delta > 0 && s_cfg.bright_lvl < 10U) s_cfg.bright_lvl++;
        else if (delta < 0 && s_cfg.bright_lvl > 1U) s_cfg.bright_lvl--;
        PWM_SetDutyCycle(Settings_GetBrightnessPct());
        break;

    case SET_MAIN_SLEEP:
        if (delta > 0 && s_cfg.main_sleep_idx < 10U) s_cfg.main_sleep_idx++;
        else if (delta < 0 && s_cfg.main_sleep_idx > 0U) s_cfg.main_sleep_idx--;
        break;

    case SET_GAL_SLEEP:
        if (delta > 0 && s_cfg.gal_sleep_idx < 10U) s_cfg.gal_sleep_idx++;
        else if (delta < 0 && s_cfg.gal_sleep_idx > 0U) s_cfg.gal_sleep_idx--;
        break;

    case SET_ONEWIRE_EN:
        s_cfg.onewire_en = (delta > 0) ? 1U : 0U;
        if (!s_cfg.onewire_en) {
            SerialRPC_ReleaseToSWD();
        }
        break;

    case SET_SER_SLEEP:
        if (delta > 0 && s_cfg.ser_sleep_idx < 10U) s_cfg.ser_sleep_idx++;
        else if (delta < 0 && s_cfg.ser_sleep_idx > 0U) s_cfg.ser_sleep_idx--;
        break;

    case SET_TV1_EN:
        s_tv1_mode = (TvOutMode_t)(((uint8_t)s_tv1_mode + ((delta > 0) ? 1U : 2U)) % 3U);
        settings_apply_outputs();
        break;

    case SET_TV1_PWM:
        if (delta > 0 && s_cfg.tv1_pwm_lvl < 10U) s_cfg.tv1_pwm_lvl++;
        else if (delta < 0 && s_cfg.tv1_pwm_lvl > 1U) s_cfg.tv1_pwm_lvl--;
        settings_apply_outputs();
        break;

    case SET_TV2_EN:
        s_tv2_mode = (TvOutMode_t)(((uint8_t)s_tv2_mode + ((delta > 0) ? 1U : 2U)) % 3U);
        settings_apply_outputs();
        break;

    case SET_TV2_PWM:
        if (delta > 0 && s_cfg.tv2_pwm_lvl < 10U) s_cfg.tv2_pwm_lvl++;
        else if (delta < 0 && s_cfg.tv2_pwm_lvl > 1U) s_cfg.tv2_pwm_lvl--;
        settings_apply_outputs();
        break;

    case SET_PWM_FREQ:
        if (delta > 0 && s_cfg.pwm_freq_idx < 5U) s_cfg.pwm_freq_idx++;
        else if (delta < 0 && s_cfg.pwm_freq_idx > 0U) s_cfg.pwm_freq_idx--;
        settings_apply_outputs();
        break;

    case SET_PA4_EN:
        s_pa4_on = (delta > 0);
        settings_apply_outputs();
        break;

    case SET_CHRG_PAUSE:
        s_chrg_pause = (delta > 0);
        settings_apply_outputs();
        break;

    case SET_PAGE2_NAV:
        if (delta > 0) {
            s_page   = 1U;
            s_cursor = 0U;
            draw_full_page();
        } else {
            Settings_Exit(false);
        }
        return;

    default:
        break;
    }

    draw_row_p1(s_cursor);
}

void Settings_Update(void)
{
    if (!s_active || s_page != 0U) return;
    SerialWireMode_t wm = SerialRPC_GetWireMode();
    if (wm != s_last_wire_mode) {
        s_last_wire_mode = wm;
        draw_row_p1(SET_ONEWIRE_EN);
    }
}

void Settings_ServiceMicAuto(bool low_batt_lockout)
{
    bool     mic_high = (GPIO_ReadInputDataBit(MIC_PIN) == SET);
    bool     want_on  = mic_high && !low_batt_lockout;
    uint32_t freq     = k_pwm_freq[s_cfg.pwm_freq_idx];
    bool     turned_off_any = false;

    if (s_tv1_mode == TV_MODE_AUTO) {
        if (want_on && !s_tv1_auto_live) {
            SerialRPC_OnPwmCommand(1U, freq, (uint8_t)(s_cfg.tv1_pwm_lvl * 10U));
            s_tv1_auto_live = true;
        } else if (!want_on && s_tv1_auto_live) {
            SerialRPC_OnPwmCommand(1U, freq, 0U);
            s_tv1_auto_live = false;
            turned_off_any  = true;
        }
    } else if (s_tv1_auto_live) {
        s_tv1_auto_live = false;
    }

    if (s_tv2_mode == TV_MODE_AUTO) {
        if (want_on && !s_tv2_auto_live) {
            SerialRPC_OnPwmCommand(2U, freq, (uint8_t)(s_cfg.tv2_pwm_lvl * 10U));
            s_tv2_auto_live = true;
        } else if (!want_on && s_tv2_auto_live) {
            SerialRPC_OnPwmCommand(2U, freq, 0U);
            s_tv2_auto_live = false;
            turned_off_any  = true;
        }
    } else if (s_tv2_auto_live) {
        s_tv2_auto_live = false;
    }

    if (turned_off_any &&
        s_tv1_mode != TV_MODE_ON && !s_tv1_auto_live &&
        s_tv2_mode != TV_MODE_ON && !s_tv2_auto_live) {
        MosfetPWM_AllOff();
    }
}

void Settings_ApplyOutputsOff(void)
{
    /* Keep AUTO armed across sleep; reset static ON! and manual GPIOs to OFF */
    if (s_tv1_mode == TV_MODE_ON) s_tv1_mode = TV_MODE_OFF;
    if (s_tv2_mode == TV_MODE_ON) s_tv2_mode = TV_MODE_OFF;
    s_tv1_auto_live = false;
    s_tv2_auto_live = false;
    s_pa4_on        = false;
    s_chrg_pause    = false;

    MosfetPWM_AllOff();
    GPIO_Off(GPIO_PA4);
    GPIO_Off(LP4086_ISET_PIN);
}

TvOutMode_t Settings_GetTv1Mode(void)        { return s_tv1_mode; }
TvOutMode_t Settings_GetTv2Mode(void)        { return s_tv2_mode; }
uint8_t     Settings_GetBrightnessPct(void)  { return (uint8_t)(s_cfg.bright_lvl * 10U); }
uint16_t    Settings_GetMainSleepSec(void)   { return (s_cfg.main_sleep_idx >= 10U) ? 0U : k_sleep_sec[s_cfg.main_sleep_idx]; }
uint16_t    Settings_GetGallerySleepSec(void){ return (s_cfg.gal_sleep_idx >= 10U) ? 0U : k_sleep_sec[s_cfg.gal_sleep_idx]; }
uint16_t    Settings_GetSerialSleepSec(void) { return (s_cfg.ser_sleep_idx >= 10U) ? 0U : k_sleep_sec[s_cfg.ser_sleep_idx]; }
bool        Settings_IsOneWireEnabled(void)  { return (s_cfg.onewire_en != 0U); }
bool        Settings_IsBoot2WireEnabled(void){ return (s_cfg.boot_2wire_en != 0U); }
bool        Settings_IsHomeBgEnabled(void)   { return (s_cfg.home_bg_en != 0U); }
bool        Settings_IsPadGpioEnabled(void)  { return (s_cfg.pad_gpio_en != 0U); }
