#ifndef __N32G031_TIM_H__
#define __N32G031_TIM_H__

#include <stdint.h>

#define TIM_FLAG_UPDATE     0x0001U

void TIM_Enable(TIM_Module* TIMx, FunctionalState cmd);
void TIM_EnableCtrlPwmOutputs(TIM_Module* TIMx, FunctionalState cmd);

#endif
