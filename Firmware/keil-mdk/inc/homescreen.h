/**
 * @file homescreen.h
 * @brief Phone-style 128x160 App Launcher Home Screen with top status bar,
 *        optional SPI Flash wallpaper, 2x4 monochrome-bitmap icon grid,
 *        and bottom navigation/hold-progress bar.
 */

#ifndef __HOMESCREEN_H__
#define __HOMESCREEN_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HOME_OPEN_HOLD_MS           1000U   /* 1.0 s hold launches selected app */
#define HOME_MULTICLICK_WINDOW_MS   250U    /* Crisp 1x Next / instant 2x Prev window */

typedef enum {
    HOME_APP_DIAG     = 0U, /* 1. Diagnostics (live telemetry dashboard) */
    HOME_APP_GALLERY  = 1U, /* 2. Gallery (SPI Flash images/animations)  */
    HOME_APP_FFT      = 2U, /* 3. Q15 FFT Spectrum Analyzer              */
    HOME_APP_SCOPE    = 3U, /* 4. Single-Channel Oscilloscope            */
    HOME_APP_TDR      = 4U, /* 5. 48 MHz ETS TDR Reflectometer           */
    HOME_APP_UART     = 5U, /* 6. 2-Wire USART1 Terminal / RPC           */
    HOME_APP_SETTINGS = 6U, /* 7. Settings (Page 1 & Page 2)             */
    HOME_APP_SNAKE    = 7U, /* 8. Snake Game + Persistent High Scores    */
    HOME_APP_COUNT    = 8U
} HomeAppId_t;

void        HomeScreen_Enter(void);
void        HomeScreen_Exit(void);
bool        HomeScreen_IsActive(void);

void        HomeScreen_Next(void);
void        HomeScreen_Prev(void);
HomeAppId_t HomeScreen_GetSelected(void);
void        HomeScreen_SetSelected(HomeAppId_t app);

/**
 * @brief Refresh status bar (~1 Hz or on state change) and live 1.5s hold bar.
 *        Does not redraw wallpaper or app grid unless selection changes.
 */
void        HomeScreen_Update(bool force_status);

#ifdef __cplusplus
}
#endif

#endif /* __HOMESCREEN_H__ */
