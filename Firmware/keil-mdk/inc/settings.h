#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdint.h>
#include <stdbool.h>

/* Persistent settings stored in the final 4 KB SPI Flash sector (0x3FF000).
 * Upper half (0x3FF800) holds optional Snake Top-5 high scores ("SNK1"); both
 * blocks are preserved across sector read-modify-write updates. */
#define SETTINGS_FLASH_ADDR       0x3FF000UL
#define SETTINGS_MAGIC            0x31544553UL /* "SET1" */
#define SETTINGS_VERSION          1U

#define SNAKE_HISCORE_FLASH_ADDR  0x3FF800UL
#define SNAKE_HISCORE_MAX_BYTES   64U

typedef enum {
    TV_MODE_OFF  = 0U,
    TV_MODE_AUTO = 1U,  /* Fires at configured PWM only while PA3 (MIC) is HIGH */
    TV_MODE_ON   = 2U   /* Static ON while awake; resets to OFF on sleep/boot   */
} TvOutMode_t;

typedef enum {
    PAD_GPIO_PC14 = 0U, /* FSLP */
    PAD_GPIO_PC15 = 1U  /* VPSW */
} PadGpioId_t;

typedef enum {
    PAD_DIR_IN_PU = 0U, /* Input with internal pull-up (default) */
    PAD_DIR_IN_PD = 1U, /* Input with internal pull-down         */
    PAD_DIR_IN_FL = 2U, /* Floating input                        */
    PAD_DIR_OUT_0 = 3U, /* Push-pull output driven LOW           */
    PAD_DIR_OUT_1 = 4U  /* Push-pull output driven HIGH          */
} PadGpioDir_t;

void        Settings_ServiceMicAuto(bool low_batt_lockout);
TvOutMode_t Settings_GetTv1Mode(void);
TvOutMode_t Settings_GetTv2Mode(void);

void     Settings_Init(void);
void     Settings_Save(void);
void     Settings_WriteHiScoreBlock(const uint8_t *data, uint16_t len);

void     Settings_Enter(void);
void     Settings_Exit(bool save);
bool     Settings_IsActive(void);
uint8_t  Settings_GetPage(void);

void     Settings_NextItem(void);
void     Settings_Adjust(int8_t delta);
void     Settings_Update(void);

/* Live setting getters */
uint8_t  Settings_GetBrightnessPct(void);
uint16_t Settings_GetMainSleepSec(void);
uint16_t Settings_GetGallerySleepSec(void);
uint16_t Settings_GetSerialSleepSec(void); /* 0 = NEVER (infinity) */
bool     Settings_IsOneWireEnabled(void);
bool     Settings_IsBoot2WireEnabled(void);
bool     Settings_IsHomeBgEnabled(void);
bool     Settings_IsPadGpioEnabled(void);

/* User-controlled PC14 (FSLP) / PC15 (VPSW) GPIO helpers (gated by PAD GPIO) */
bool         Settings_PadGpioConfigure(PadGpioId_t id, PadGpioDir_t dir);
uint8_t      Settings_PadGpioRead(PadGpioId_t id);
bool         Settings_PadGpioIsOutput(PadGpioId_t id);
void         Settings_RestorePadGpio(void);

/* Safety helper: turns off all manual MOSFET / GPIO outputs */
void     Settings_ApplyOutputsOff(void);

#endif /* SETTINGS_H */
