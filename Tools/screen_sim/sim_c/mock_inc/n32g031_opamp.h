#ifndef __N32G031_OPAMP_H__
#define __N32G031_OPAMP_H__

#include <stdint.h>

#define OPAMP_CS_PGA_EN         2U
#define OPAMP_CS_PGA_GAIN_2     0U
#define OPAMP_CS_PGA_GAIN_4     1U
#define OPAMP_CS_PGA_GAIN_8     2U
#define OPAMP_CS_PGA_GAIN_16    3U
#define OPAMP_CS_PGA_GAIN_32    4U

#define OPAMP_CS_VPSEL_PA0      1U
#define OPAMP_CS_VPSEL_PA1      2U
#define OPAMP_CS_VPSEL_PA4      3U

typedef struct {
    FunctionalState TimeAutoMuxEn;
    uint32_t        Mod;
    uint32_t        Gain;
} OPAMP_InitType;

void OPAMP_StructInit(OPAMP_InitType* init);
void OPAMP_Init(OPAMP_InitType* init);
void OPAMP_Enable(FunctionalState cmd);
void OPAMP_SetVpSel(uint32_t vpsel);

#endif
