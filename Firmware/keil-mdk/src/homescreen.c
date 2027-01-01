/**
 * @file homescreen.c
 * @brief Phone-style 128x160 Home Screen app launcher
 *
 * Layout (128 x 160, strict non-overlapping zones):
 *   y =   0.. 14 : Top phone status bar (SWD/SER + AUTO, RTC HH:MM, Batt% + icon)
 *   y =  19.. 31 : Selected app title pill (centered full app name)
 *   y =  38.. 77 : Row 0 icon tiles (DIAG, GAL, FFT, OSC) — 4 x (28x40 px)
 *   y =  86..125 : Row 1 icon tiles (TDR, UART, SET, SNK) — 4 x (28x40 px)
 *   y = 144..159 : Bottom navigation bar + 2 px live 1.5s hold progress bar
 */

#include "homescreen.h"
#include "main.h"
#include "nv3029.h"
#include "spi_flash.h"
#include "gallery.h"
#include "settings.h"
#include "voltage_monitor.h"
#include "serial_rpc.h"
#include "sleep_wake.h"
#include "button.h"
#include <stdio.h>
#include <string.h>

#ifndef LP4086_CHRG_PIN
  #define LP4086_CHRG_PIN   GPIOB, GPIO_PIN_1
#endif

extern volatile bool FlashID_error;

/* Compact dark UI palette (RGB565) */
#define HOME_BAR_BG         0x10C4U /* Dark slate #101824 */
#define HOME_BAR_LINE       0x2969U /* Muted slate divider */
#define HOME_BG_SOLID       0x0862U /* Deep navy-black when HOME BG = OFF */
#define HOME_TILE_BG        0x10A4U /* Dark tile card */
#define HOME_TILE_SEL_BG    0x1991U /* Highlighted deep blue tile */
#define HOME_TILE_BDR       0x4228U /* Subtle darkgrey tile frame */

/* Grid geometry */
#define HOME_STATUS_H       15U     /* y = 0..14 (divider at y=14) */
#define HOME_PILL_X         8U
#define HOME_PILL_Y         19U
#define HOME_PILL_W         112U
#define HOME_PILL_H         13U
#define HOME_TILE_W         28U
#define HOME_TILE_H         40U
#define HOME_GRID_X0        4U
#define HOME_GRID_DX        31U     /* 28 px tile + 3 px gap */
#define HOME_GRID_Y0        38U
#define HOME_GRID_DY        48U     /* 40 px tile + 8 px gap */
#define HOME_FOOTER_Y       144U
#define HOME_FOOTER_H       16U

/* ============================================================================
 * Compact 16x16 1-bit Monochrome App Icons (32 B each = 256 B total in Flash)
 * MSB (bit 15) = leftmost pixel
 * ============================================================================ */

static const uint16_t k_app_icons[HOME_APP_COUNT][16] = {
    /* 0: DIAG — IC chip + heartbeat pulse */
    {
        0x2424U, 0x2424U, 0x7FFEU, 0x4002U,
        0xC003U, 0x4002U, 0x4042U, 0xC0E3U,
        0x4FA2U, 0x4512U, 0xC103U, 0x4002U,
        0x4002U, 0x7FFEU, 0x2424U, 0x2424U
    },
    /* 1: GAL — Picture frame with sun & mountain */
    {
        0x0000U, 0x7FFEU, 0x4002U, 0x4602U,
        0x4F02U, 0x4602U, 0x4002U, 0x4042U,
        0x40E2U, 0x45F2U, 0x4FFAU, 0x5FFAU,
        0x7FFEU, 0x7FFEU, 0x0000U, 0x0000U
    },
    /* 2: FFT — 4-bar spectrum chart + baseline */
    {
        0x0000U, 0x0000U, 0x0380U, 0x0380U,
        0x0380U, 0x039CU, 0x039CU, 0x3B9CU,
        0x3B9CU, 0x3B9CU, 0x3B9FU, 0xFB9FU,
        0xFB9FU, 0xFFFFU, 0x0000U, 0x0000U
    },
    /* 3: OSC — Sine waveform inside scope frame */
    {
        0x0000U, 0x7FFEU, 0x4002U, 0x4302U,
        0x4482U, 0x4842U, 0x4842U, 0x5022U,
        0x4022U, 0x4012U, 0x4012U, 0x400AU,
        0x4006U, 0x7FFEU, 0x0000U, 0x0000U
    },
    /* 4: TDR — Cable launch step + open reflection pulse */
    {
        0x0000U, 0x0000U, 0x001CU, 0x0014U,
        0x0014U, 0x0014U, 0x0014U, 0x0FF4U,
        0x0804U, 0x0804U, 0x0804U, 0x0807U,
        0xF800U, 0x0000U, 0x5555U, 0x0000U
    },
    /* 5: UART — Terminal window with ">_" prompt */
    {
        0x0000U, 0xFFFFU, 0x8001U, 0xFFFFU,
        0x8001U, 0x9001U, 0x8801U, 0x8401U,
        0x8801U, 0x9001U, 0x80F1U, 0x8001U,
        0x8001U, 0xFFFFU, 0x0000U, 0x0000U
    },
    /* 6: SET — 8-tooth gear */
    {
        0x0180U, 0x0180U, 0x27E4U, 0x3FFCU,
        0x1E78U, 0x1818U, 0x381CU, 0xF81FU,
        0xF81FU, 0x381CU, 0x1818U, 0x1E78U,
        0x3FFCU, 0x27E4U, 0x0180U, 0x0180U
    },
    /* 7: SNK — Coiled snake + food apple */
    {
        0x0000U, 0x0000U, 0x0018U, 0x0018U,
        0x0000U, 0x3FC0U, 0x7FE0U, 0x6060U,
        0x6060U, 0x6000U, 0x7FC0U, 0x3FE0U,
        0x0060U, 0x3FE0U, 0x3FC0U, 0x0000U
    }
};

static const char * const k_app_short[HOME_APP_COUNT] = {
    "DIAG", "GAL", "FFT", "OSC", "TDR", "UART", "SET", "SNK"
};

static const char * const k_app_titles[HOME_APP_COUNT] = {
    "Diagnostics",
    "Gallery",
    "FFT Analyzer",
    "Oscilloscope",
    "TDR Meter",
    "UART Console",
    "Settings",
    "Snake Game"
};

static const uint16_t k_app_colors[HOME_APP_COUNT] = {
    COLOR_GREEN,
    COLOR_MAGENTA,
    COLOR_CYAN,
    COLOR_GREENYELLOW,
    COLOR_ORANGE,
    COLOR_YELLOW,
    COLOR_LIGHTGREY,
    COLOR_GREEN
};

static bool        s_active            = false;
static HomeAppId_t s_selected          = HOME_APP_DIAG;
static uint32_t    s_last_status_ms    = 0U;
static uint8_t     s_last_hh           = 0xFFU;
static uint8_t     s_last_mm           = 0xFFU;
static uint8_t     s_last_batt_pct     = 0xFFU;
static uint8_t     s_last_flags        = 0xFFU;
static uint8_t     s_last_hold_px      = 0U;

/* ============================================================================
 * Drawing Helpers
 * ============================================================================ */

static void draw_rect_outline(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color)
{
    LCD_FillRect(x, y, w, 1U, color);
    LCD_FillRect(x, (uint8_t)(y + h - 1U), w, 1U, color);
    LCD_FillRect(x, y, 1U, h, color);
    LCD_FillRect((uint8_t)(x + w - 1U), y, 1U, h, color);
}

static void draw_icon_16x16(uint8_t x, uint8_t y, const uint16_t rows[16], uint16_t fg, uint16_t bg)
{
    for (uint8_t r = 0U; r < 16U; r++) {
        uint16_t bits = rows[r];
        uint8_t c = 0U;
        while (c < 16U) {
            bool on = ((bits & (uint16_t)(0x8000U >> c)) != 0U);
            uint8_t run = 1U;
            while ((c + run) < 16U &&
                   (((bits & (uint16_t)(0x8000U >> (c + run))) != 0U) == on)) {
                run++;
            }
            if (on) {
                LCD_FillRect((uint8_t)(x + c), (uint8_t)(y + r), run, 1U, fg);
            } else if (bg != fg) {
                LCD_FillRect((uint8_t)(x + c), (uint8_t)(y + r), run, 1U, bg);
            }
            c = (uint8_t)(c + run);
        }
    }
}

static void draw_battery_icon(uint8_t x, uint8_t y, uint8_t pct, bool charging)
{
    /* 14x8 body at [x..x+13, y..y+7] + 2x4 positive terminal at [x+14..x+15, y+2..y+5] */
    uint16_t fill_col = (pct <= 10U) ? COLOR_RED
                      : (pct <= 30U) ? COLOR_YELLOW
                      : COLOR_GREEN;

    LCD_FillRect(x, y, 16U, 8U, HOME_BAR_BG);
    draw_rect_outline(x, y, 14U, 8U, COLOR_LIGHTGREY);
    LCD_FillRect((uint8_t)(x + 14U), (uint8_t)(y + 2U), 2U, 4U, COLOR_LIGHTGREY);

    /* Fill interior (10 px wide max: x+2..x+11, y+2..y+5) */
    uint8_t bars = (uint8_t)(((uint16_t)pct * 10U + 50U) / 100U);
    if (bars > 10U) bars = 10U;
    if (bars == 0U && pct > 0U) bars = 1U;

    if (bars > 0U) {
        LCD_FillRect((uint8_t)(x + 2U), (uint8_t)(y + 2U), bars, 4U, fill_col);
    }

    if (charging) {
        /* Crisp 4x6 cyan/white lightning bolt overlay in center */
        LCD_FillRect((uint8_t)(x + 7U), (uint8_t)(y + 1U), 2U, 2U, COLOR_CYAN);
        LCD_FillRect((uint8_t)(x + 5U), (uint8_t)(y + 3U), 4U, 2U, COLOR_WHITE);
        LCD_FillRect((uint8_t)(x + 5U), (uint8_t)(y + 5U), 2U, 2U, COLOR_CYAN);
    }
}

static void draw_status_bar(bool force)
{
    uint8_t ry, rmo, rd, rh, rmi, rs;
    rtcGetDateTime(&ry, &rmo, &rd, &rh, &rmi, &rs);

    uint8_t pct       = g_voltage_readings.batt_percent;
    if (pct > 100U) pct = 100U;
    bool    charging  = (GPIO_ReadInputDataBit(LP4086_CHRG_PIN) == RESET);
    bool    swd_conn  = SleepWake_IsSWDConnected();
    bool    tv_auto   = (Settings_GetTv1Mode() == TV_MODE_AUTO) ||
                        (Settings_GetTv2Mode() == TV_MODE_AUTO);
    SerialWireMode_t wm = SerialRPC_GetWireMode();
    bool    ow_en     = Settings_IsOneWireEnabled();

    uint8_t flags = (uint8_t)(((uint8_t)wm & 0x03U) |
                              (swd_conn ? 0x04U : 0U) |
                              (charging ? 0x08U : 0U) |
                              (tv_auto  ? 0x10U : 0U) |
                              (ow_en    ? 0x20U : 0U));

    if (!force &&
        rh == s_last_hh && rmi == s_last_mm &&
        pct == s_last_batt_pct && flags == s_last_flags) {
        return;
    }

    s_last_hh       = rh;
    s_last_mm       = rmi;
    s_last_batt_pct = pct;
    s_last_flags    = flags;

    LCD_FillRect(0U, 0U, NV3029_WIDTH, (uint8_t)(HOME_STATUS_H - 1U), HOME_BAR_BG);
    LCD_FillRect(0U, (uint8_t)(HOME_STATUS_H - 1U), NV3029_WIDTH, 1U, HOME_BAR_LINE);

    /* Left: SWD / 2W / 1W / A13 / A14 + AUTO indicator */
    const char *link_lbl = "SWD";
    uint16_t    link_col = swd_conn ? COLOR_GREEN : COLOR_LIGHTGREY;
    if (wm == SRPC_WIRE_2WIRE) {
        link_lbl = "2W ";
        link_col = COLOR_CYAN;
    } else if (wm == SRPC_WIRE_1W_PA13) {
        link_lbl = "A13";
        link_col = COLOR_CYAN;
    } else if (wm == SRPC_WIRE_1W_PA14) {
        link_lbl = "A14";
        link_col = COLOR_CYAN;
    } else if (ow_en) {
        link_lbl = "1W ";
        link_col = COLOR_YELLOW;
    }
    LCD_draw_string(2U, 3U, link_lbl, link_col, HOME_BAR_BG, 1U);

    if (tv_auto) {
        LCD_draw_string(22U, 3U, "AU", COLOR_CYAN, HOME_BAR_BG, 1U);
    }

    /* Center: RTC HH:MM */
    char clk[8];
    snprintf(clk, sizeof(clk), "%02u:%02u", (unsigned int)rh, (unsigned int)rmi);
    LCD_draw_string(49U, 3U, clk, COLOR_WHITE, HOME_BAR_BG, 1U);

    /* Right: Battery % + mini icon */
    char bstr[8];
    snprintf(bstr, sizeof(bstr), "%3u%%", (unsigned int)pct);
    uint16_t bcol = charging ? COLOR_CYAN
                  : (pct <= 10U) ? COLOR_RED
                  : (pct <= 30U) ? COLOR_YELLOW
                  : COLOR_WHITE;
    LCD_draw_string(84U, 3U, bstr, bcol, HOME_BAR_BG, 1U);
    draw_battery_icon(110U, 3U, pct, charging);
}

static void draw_title_pill(HomeAppId_t app)
{
    const char *title = k_app_titles[(uint8_t)app % HOME_APP_COUNT];
    uint16_t    col   = k_app_colors[(uint8_t)app % HOME_APP_COUNT];
    size_t      len   = strlen(title);
    uint16_t    tx    = (uint16_t)(HOME_PILL_X + ((HOME_PILL_W - (len * 6U)) / 2U));

    LCD_FillRect(HOME_PILL_X, HOME_PILL_Y, HOME_PILL_W, HOME_PILL_H, HOME_BAR_BG);
    draw_rect_outline(HOME_PILL_X, HOME_PILL_Y, HOME_PILL_W, HOME_PILL_H, col);
    LCD_draw_string(tx, (uint16_t)(HOME_PILL_Y + 3U), title, COLOR_WHITE, HOME_BAR_BG, 1U);
}

static void draw_app_tile(uint8_t idx, bool selected)
{
    uint8_t  col_i = idx & 3U;
    uint8_t  row_i = idx >> 2;
    uint8_t  tx    = (uint8_t)(HOME_GRID_X0 + col_i * HOME_GRID_DX);
    uint8_t  ty    = (uint8_t)(HOME_GRID_Y0 + row_i * HOME_GRID_DY);
    uint16_t bg    = selected ? HOME_TILE_SEL_BG : HOME_TILE_BG;
    uint16_t bdr   = selected ? COLOR_YELLOW     : HOME_TILE_BDR;
    uint16_t ic_c  = k_app_colors[idx];

    /* Dark rounded-look tile card (1 px corner cut preserves border clarity over wallpaper) */
    LCD_FillRect((uint8_t)(tx + 1U), (uint8_t)(ty + 1U),
                 (uint8_t)(HOME_TILE_W - 2U), (uint8_t)(HOME_TILE_H - 2U), bg);
    draw_rect_outline(tx, ty, HOME_TILE_W, HOME_TILE_H, bdr);
    if (selected) {
        draw_rect_outline((uint8_t)(tx + 1U), (uint8_t)(ty + 1U),
                          (uint8_t)(HOME_TILE_W - 2U), (uint8_t)(HOME_TILE_H - 2U), COLOR_CYAN);
    }

    /* 16x16 pixel-art monochrome icon */
    draw_icon_16x16((uint8_t)(tx + 6U), (uint8_t)(ty + 5U), k_app_icons[idx], ic_c, bg);

    /* Centered short label (<= 4 chars = <= 24 px inside 28 px tile) */
    const char *lbl = k_app_short[idx];
    size_t      len = strlen(lbl);
    uint16_t    lx  = (uint16_t)(tx + ((HOME_TILE_W - (len * 6U)) / 2U));
    LCD_draw_string(lx, (uint16_t)(ty + 27U), lbl,
                    selected ? COLOR_YELLOW : COLOR_WHITE, bg, 1U);
}

static void draw_footer(void)
{
    LCD_FillRect(0U, HOME_FOOTER_Y, NV3029_WIDTH, HOME_FOOTER_H, HOME_BAR_BG);
    LCD_FillRect(0U, HOME_FOOTER_Y, NV3029_WIDTH, 1U, HOME_BAR_LINE);
    LCD_draw_string(13U, (uint16_t)(HOME_FOOTER_Y + 5U), "1:Nxt 2:Prv 1s:Go",
                    COLOR_LIGHTGREY, HOME_BAR_BG, 1U);
    s_last_hold_px = 0U;
}

static void update_hold_bar(void)
{
    uint8_t target_px = 0U;
    if (Button_IsPressed() && !Button_WasPressedOnWakeup()) {
        uint32_t dur = Button_GetPressDuration();
        if (dur >= 120U) {
            if (dur >= HOME_OPEN_HOLD_MS) {
                target_px = NV3029_WIDTH;
            } else {
                target_px = (uint8_t)((dur * NV3029_WIDTH) / HOME_OPEN_HOLD_MS);
            }
        }
    }

    if (target_px == s_last_hold_px) {
        return;
    }

    if (target_px > s_last_hold_px) {
        uint16_t col = (target_px >= (NV3029_WIDTH - 4U)) ? COLOR_GREEN : COLOR_CYAN;
        LCD_FillRect(s_last_hold_px, (uint8_t)(HOME_FOOTER_Y + 1U),
                     (uint8_t)(target_px - s_last_hold_px), 2U, col);
    } else {
        LCD_FillRect(target_px, (uint8_t)(HOME_FOOTER_Y + 1U),
                     (uint8_t)(s_last_hold_px - target_px), 2U, HOME_BAR_BG);
    }
    s_last_hold_px = target_px;
}

static bool flash_slot_looks_valid(uint32_t addr)
{
    uint8_t sample[16];
    sFLASH_ReadBuffer(sample, addr, (uint16_t)sizeof(sample));
    bool all_ff = true;
    for (uint8_t i = 0U; i < sizeof(sample); i++) {
        if (sample[i] != 0xFFU) {
            all_ff = false;
            break;
        }
    }
    return !all_ff;
}

static bool home_find_wallpaper_addr(uint32_t *out_addr)
{
    if (FlashID_error || !Settings_IsHomeBgEnabled()) {
        return false;
    }

    /* 1. Check GRAZ TOC at 0x3FE000 for first full-screen (128x160) slot */
    GalleryHeader_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    sFLASH_ReadBuffer((uint8_t *)&hdr, GALLERY_TOC_ADDR, (uint16_t)sizeof(hdr));

    if (hdr.magic == GALLERY_MAGIC &&
        hdr.version == GALLERY_VERSION &&
        hdr.entry_count > 0U) {
        uint16_t count = (hdr.entry_count > GALLERY_MAX_ENTRIES)
                             ? GALLERY_MAX_ENTRIES
                             : hdr.entry_count;
        for (uint16_t i = 0U; i < count; i++) {
            GalleryEntry_t ent;
            uint32_t eaddr = GALLERY_TOC_ADDR +
                             (uint32_t)sizeof(GalleryHeader_t) +
                             ((uint32_t)i * (uint32_t)sizeof(GalleryEntry_t));
            sFLASH_ReadBuffer((uint8_t *)&ent, eaddr, (uint16_t)sizeof(ent));
            if (ent.w == NV3029_WIDTH && ent.h == NV3029_HEIGHT &&
                flash_slot_looks_valid(ent.flash_addr)) {
                *out_addr = ent.flash_addr;
                return true;
            }
        }
    }

    /* 2. Fallback to stock background (detect 8-byte "XD00xxxx" header vs raw 0x000000) */
    uint8_t head[8];
    sFLASH_ReadBuffer(head, 0x000000UL, (uint16_t)sizeof(head));
    uint32_t fallback = (head[0] == 'X' && head[1] == 'D' && head[2] == '0' && head[3] == '0')
                            ? 0x000008UL
                            : 0x000000UL;
    if (flash_slot_looks_valid(fallback)) {
        *out_addr = fallback;
        return true;
    }

    return false;
}

/* ============================================================================
 * Public API
 * ============================================================================ */

void HomeScreen_Enter(void)
{
    s_active         = true;
    s_last_status_ms = Button_GetTicks();
    s_last_hh        = 0xFFU;
    s_last_mm        = 0xFFU;
    s_last_batt_pct  = 0xFFU;
    s_last_flags     = 0xFFU;
    s_last_hold_px   = 0U;

    /* Snappy Home Screen controls: instant 2x Prev, crisp 250 ms 1x Next */
    Button_SetMultiClickMax(2U);
    Button_SetMultiClickWindow(HOME_MULTICLICK_WINDOW_MS);

    uint32_t bg_addr = 0UL;
    if (home_find_wallpaper_addr(&bg_addr)) {
        LCD_StreamFromFlash(0U, 0U, NV3029_WIDTH, NV3029_HEIGHT, bg_addr);
    } else {
        LCD_fill_screen(HOME_BG_SOLID);
    }

    draw_status_bar(true);
    draw_title_pill(s_selected);
    for (uint8_t i = 0U; i < HOME_APP_COUNT; i++) {
        draw_app_tile(i, (i == (uint8_t)s_selected));
    }
    draw_footer();
}

void HomeScreen_Exit(void)
{
    if (!s_active) {
        return;
    }
    s_active = false;
    Button_SetMultiClickMax(BUTTON_MULTICLICK_MAX);
    Button_SetMultiClickWindow(BUTTON_MULTICLICK_WINDOW_MS);
}

bool HomeScreen_IsActive(void)
{
    return s_active;
}

void HomeScreen_Next(void)
{
    if (!s_active) {
        return;
    }
    uint8_t prev = (uint8_t)s_selected;
    s_selected   = (HomeAppId_t)((prev + 1U) % HOME_APP_COUNT);
    /* Incremental redraw ONLY: previous tile, new tile, and title pill */
    draw_app_tile(prev, false);
    draw_app_tile((uint8_t)s_selected, true);
    draw_title_pill(s_selected);
}

void HomeScreen_Prev(void)
{
    if (!s_active) {
        return;
    }
    uint8_t prev = (uint8_t)s_selected;
    s_selected   = (HomeAppId_t)((prev + HOME_APP_COUNT - 1U) % HOME_APP_COUNT);
    /* Incremental redraw ONLY: previous tile, new tile, and title pill */
    draw_app_tile(prev, false);
    draw_app_tile((uint8_t)s_selected, true);
    draw_title_pill(s_selected);
}

HomeAppId_t HomeScreen_GetSelected(void)
{
    return s_selected;
}

void HomeScreen_SetSelected(HomeAppId_t app)
{
    if ((uint8_t)app >= HOME_APP_COUNT) {
        return;
    }
    if (s_active && app != s_selected) {
        uint8_t prev = (uint8_t)s_selected;
        s_selected   = app;
        draw_app_tile(prev, false);
        draw_app_tile((uint8_t)s_selected, true);
        draw_title_pill(s_selected);
    } else {
        s_selected = app;
    }
}

void HomeScreen_Update(bool force_status)
{
    if (!s_active) {
        return;
    }

    update_hold_bar();

    uint32_t now = Button_GetTicks();
    if (force_status || ((now - s_last_status_ms) >= 1000U)) {
        s_last_status_ms = now;
        draw_status_bar(force_status);
    }
}
