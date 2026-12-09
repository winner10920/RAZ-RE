#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdint.h>
#include <stdbool.h>

/* Persistent settings stored in the final 4 KB SPI Flash sector (0x3FF000) */
#define SETTINGS_FLASH_ADDR   0x3FF000UL
#define SETTINGS_MAGIC        0x31544553UL /* "SET1" */
#define SETTINGS_VERSION      1U

void     Settings_Init(void);
void     Settings_Save(void);

void     Settings_Enter(void);
void     Settings_Exit(bool save);
bool     Settings_IsActive(void);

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

/* Safety helper: turns off all manual MOSFET / GPIO outputs */
void     Settings_ApplyOutputsOff(void);

#endif /* SETTINGS_H */
