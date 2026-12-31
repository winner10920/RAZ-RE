#ifndef __N32G031_RCC_H__
#define __N32G031_RCC_H__

#include <stdint.h>

#define RCC_APB2_PERIPH_AFIO    (1UL << 0)
#define RCC_APB2_PERIPH_GPIOA   (1UL << 2)
#define RCC_APB2_PERIPH_GPIOB   (1UL << 3)
#define RCC_APB2_PERIPH_GPIOC   (1UL << 4)
#define RCC_APB2_PERIPH_GPIOF   (1UL << 7)
#define RCC_APB2_PERIPH_TIM1    (1UL << 11)
#define RCC_APB2_PERIPH_SPI1    (1UL << 12)
#define RCC_APB2_PERIPH_SPI2    (1UL << 13)
#define RCC_APB2_PERIPH_USART1  (1UL << 14)

#define RCC_APB1_PERIPH_PWR     (1UL << 28)
#define RCC_APB1_PERIPH_OPAMP   (1UL << 31)

#define RCC_AHB_PERIPH_DMA      (1UL << 0)

#define RCC_RTCCLK_SRC_NONE     0U
#define RCC_RTCCLK_SRC_LSI      1U
#define RCC_LSCTRL_FLAG_LSIRD   1U

#define RCC_ADCHCLK_DIV3        3U
#define RCC_ADCHCLK_DIV4        4U
#define RCC_ADCHCLK_DIV6        6U

void       RCC_EnableAPB2PeriphClk(uint32_t periph, FunctionalState cmd);
void       RCC_EnableAPB1PeriphClk(uint32_t periph, FunctionalState cmd);
void       RCC_EnableAHBPeriphClk(uint32_t periph, FunctionalState cmd);
uint32_t   RCC_GetRTCClkSrc(void);
void       RCC_EnableLsi(FunctionalState cmd);
FlagStatus RCC_GetFlagStatus(uint8_t flag);
void       RCC_ConfigRtcClk(uint32_t src);
void       RCC_EnableRtcClk(FunctionalState cmd);

#endif
