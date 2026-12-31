#ifndef __N32G031_GPIO_H__
#define __N32G031_GPIO_H__

#include <stdint.h>

#define GPIO_PIN_0      ((uint16_t)0x0001U)
#define GPIO_PIN_1      ((uint16_t)0x0002U)
#define GPIO_PIN_2      ((uint16_t)0x0004U)
#define GPIO_PIN_3      ((uint16_t)0x0008U)
#define GPIO_PIN_4      ((uint16_t)0x0010U)
#define GPIO_PIN_5      ((uint16_t)0x0020U)
#define GPIO_PIN_6      ((uint16_t)0x0040U)
#define GPIO_PIN_7      ((uint16_t)0x0080U)
#define GPIO_PIN_8      ((uint16_t)0x0100U)
#define GPIO_PIN_9      ((uint16_t)0x0200U)
#define GPIO_PIN_10     ((uint16_t)0x0400U)
#define GPIO_PIN_11     ((uint16_t)0x0800U)
#define GPIO_PIN_12     ((uint16_t)0x1000U)
#define GPIO_PIN_13     ((uint16_t)0x2000U)
#define GPIO_PIN_14     ((uint16_t)0x4000U)
#define GPIO_PIN_15     ((uint16_t)0x8000U)
#define GPIO_PIN_ALL    ((uint16_t)0xFFFFU)

#define GPIO_MODE_INPUT     0U
#define GPIO_MODE_OUTPUT_PP 1U
#define GPIO_MODE_OUTPUT_OD 2U
#define GPIO_MODE_AF_PP     3U
#define GPIO_MODE_AF_OD     4U
#define GPIO_MODE_ANALOG    5U

#define GPIO_NO_PULL        0U
#define GPIO_PULL_UP        1U
#define GPIO_PULL_DOWN      2U

#define GPIO_SPEED_LOW      0U
#define GPIO_SPEED_HIGH     1U
#define GPIO_DC_HIGH        1U

#define GPIO_AF0_SPI1       0U
#define GPIO_AF4_USART1     4U

#define IS_GPIO_ALL_PERIPH(PERIPH) ((PERIPH) != 0)

typedef struct {
    uint16_t Pin;
    uint32_t GPIO_Mode;
    uint32_t GPIO_Pull;
    uint32_t GPIO_Speed;
    uint32_t GPIO_Current;
    uint8_t  GPIO_Alternate;
} GPIO_InitType;

void    GPIO_InitStruct(GPIO_InitType* GPIO_InitStruct);
void    GPIO_InitPeripheral(GPIO_Module* GPIOx, GPIO_InitType* GPIO_InitStruct);
void    GPIO_SetBits(GPIO_Module* GPIOx, uint16_t Pin);
void    GPIO_ResetBits(GPIO_Module* GPIOx, uint16_t Pin);
uint8_t GPIO_ReadInputDataBit(GPIO_Module* GPIOx, uint16_t Pin);

#endif
