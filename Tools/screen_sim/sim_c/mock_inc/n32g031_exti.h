#ifndef __N32G031_EXTI_H__
#define __N32G031_EXTI_H__

#include <stdint.h>

#define EXTI_LINE3      (1UL << 3)
#define EXTI_LINE7      (1UL << 7)

void EXTI_ClrITPendBit(uint32_t line);

#endif
