#ifndef __N32G031_TIM_H__
#define __N32G031_TIM_H__

#include <stdint.h>

#define TIM_FLAG_UPDATE             0x0001U
#define TIM_CNT_MODE_UP             0x0000U
#define TIM_OCMODE_PWM1             0x0060U
#define TIM_OCMODE_PWM2             0x0070U
#define TIM_OUTPUT_STATE_DISABLE    0x0000U
#define TIM_OUTPUT_STATE_ENABLE     0x0001U
#define TIM_OUTPUT_NSTATE_DISABLE   0x0000U
#define TIM_OC_POLARITY_HIGH        0x0000U
#define TIM_OC_IDLE_STATE_RESET     0x0000U
#define TIM_OC_PRE_LOAD_DISABLE     0x0000U
#define TIM_OC_PRE_LOAD_ENABLE      0x0008U

typedef struct {
    uint16_t Prescaler;
    uint16_t CntMode;
    uint16_t Period;
    uint16_t ClkDiv;
    uint8_t  RepetCnt;
} TIM_TimeBaseInitType;

typedef struct {
    uint16_t OcMode;
    uint16_t OutputState;
    uint16_t OutputNState;
    uint16_t Pulse;
    uint16_t OcPolarity;
    uint16_t OcNPolarity;
    uint16_t OcIdleState;
    uint16_t OcNIdleState;
} OCInitType;

void TIM_InitTimBaseStruct(TIM_TimeBaseInitType* init);
void TIM_InitTimeBase(TIM_Module* TIMx, TIM_TimeBaseInitType* init);
void TIM_ConfigArPreload(TIM_Module* TIMx, FunctionalState cmd);
void TIM_InitOcStruct(OCInitType* init);
void TIM_InitOc1(TIM_Module* TIMx, OCInitType* init);
void TIM_InitOc3(TIM_Module* TIMx, OCInitType* init);
void TIM_ConfigOc1Preload(TIM_Module* TIMx, uint16_t preload);
void TIM_ConfigOc3Preload(TIM_Module* TIMx, uint16_t preload);
void TIM_SetCmp1(TIM_Module* TIMx, uint16_t cmp1);
void TIM_Enable(TIM_Module* TIMx, FunctionalState cmd);
void TIM_EnableCtrlPwmOutputs(TIM_Module* TIMx, FunctionalState cmd);

#endif
