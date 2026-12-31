/* Host simulation mock for N32G031 CMSIS / core definitions */
#ifndef __N32G031_H__
#define __N32G031_H__

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { RESET = 0, SET = !RESET } FlagStatus, INTStatus, Bit_OperateType;
typedef enum { DISABLE = 0, ENABLE = !DISABLE } FunctionalState;
typedef enum { ERROR = 0, SUCCESS = !ERROR } ErrorStatus;

#define __IO volatile
#define __WFI() ((void)0)
#define __disable_irq() ((void)0)
#define __enable_irq() ((void)0)
#define assert_param(expr) ((void)0)

extern uint32_t SystemCoreClock;

typedef struct {
    __IO uint32_t DHCSR;
} CoreDebug_Type;

#define CoreDebug_DHCSR_C_DEBUGEN_Msk (1UL << 0)
extern CoreDebug_Type sim_coredebug_regs;
#define CoreDebug (&sim_coredebug_regs)

/* Peripheral register mocks (with safe padding for direct offset accesses) */
typedef struct {
    __IO uint32_t PMODE;
    __IO uint32_t POTYPE;
    __IO uint32_t SR;
    __IO uint32_t PUPD;
    __IO uint32_t PID;
    __IO uint32_t POD;
    __IO uint32_t PBSC;
    __IO uint32_t PLOCK;
    __IO uint32_t AFL;
    __IO uint32_t AFH;
    __IO uint32_t PBC;
    __IO uint32_t DS;
} GPIO_Module;

typedef struct {
    __IO uint16_t CTRL1;
    __IO uint16_t _pad0;
    __IO uint16_t CTRL2;
    __IO uint16_t _pad1;
    __IO uint16_t STS;
    __IO uint16_t _pad2;
    __IO uint16_t DAT;
    __IO uint16_t _pad3;
} SPI_Module;

typedef struct {
    __IO uint32_t STS;
    __IO uint32_t CTRL1;
    __IO uint32_t CTRL2;
    __IO uint32_t CTRL3;
    __IO uint32_t DAT;
    __IO uint32_t _pad[12];
} ADC_Module;

typedef struct {
    __IO uint16_t CTRL1;     /* 0x00 */
    __IO uint16_t _pad0;
    __IO uint16_t CTRL2;     /* 0x04 */
    __IO uint16_t _pad1;
    __IO uint16_t SMCTRL;    /* 0x08 */
    __IO uint16_t _pad2;
    __IO uint16_t DINTEN;    /* 0x0C */
    __IO uint16_t _pad3;
    __IO uint16_t STS;       /* 0x10 */
    __IO uint16_t _pad4;
    __IO uint16_t EVTGEN;    /* 0x14 */
    __IO uint16_t _pad5;
    __IO uint16_t CCMOD1;    /* 0x18 */
    __IO uint16_t _pad6;
    __IO uint16_t CCMOD2;    /* 0x1C */
    __IO uint16_t _pad7;
    __IO uint16_t CCEN;      /* 0x20 */
    __IO uint16_t _pad8;
    __IO uint16_t CNT;       /* 0x24 */
    __IO uint16_t _pad9;
    __IO uint16_t PSC;       /* 0x28 */
    __IO uint16_t _pad10;
    __IO uint16_t AR;        /* 0x2C */
    __IO uint16_t _pad11;
    __IO uint16_t REPCNT;    /* 0x30 */
    __IO uint16_t _pad12;
    __IO uint16_t CCDAT1;    /* 0x34 */
    __IO uint16_t _pad13;
    __IO uint16_t CCDAT2;    /* 0x38 */
    __IO uint16_t _pad14;
    __IO uint16_t CCDAT3;    /* 0x3C */
    __IO uint16_t _pad15;
    __IO uint16_t CCDAT4;    /* 0x40 */
    __IO uint16_t _pad16;
    __IO uint32_t _pad_tail[4];
} TIM_Module;

typedef struct {
    __IO uint16_t STS;
    __IO uint16_t _pad0;
    __IO uint16_t DAT;
    __IO uint16_t _pad1;
    __IO uint16_t BRCF;
    __IO uint16_t _pad2;
    __IO uint16_t CTRL1;
    __IO uint16_t _pad3;
    __IO uint16_t CTRL2;
    __IO uint16_t _pad4;
    __IO uint16_t CTRL3;
    __IO uint16_t _pad5;
} USART_Module;

typedef struct {
    __IO uint32_t CHCFG;
    __IO uint32_t TXNUM;
    __IO uint32_t PADDR;
    __IO uint32_t MADDR;
} DMA_ChannelType;

typedef struct {
    __IO uint32_t INTSTS;
    __IO uint32_t INTCLR;
} DMA_Module;

typedef struct {
    __IO uint32_t IMASK;
    __IO uint32_t EMASK;
    __IO uint32_t RT_CFG;
    __IO uint32_t FT_CFG;
    __IO uint32_t SWIE;
    __IO uint32_t PEND;
} EXTI_Module;

typedef struct {
    __IO uint32_t TSH;
    __IO uint32_t DATE;
    __IO uint32_t CTRL;
    __IO uint32_t INITSTS;
    __IO uint32_t PRE;
} RTC_Module;

extern GPIO_Module     sim_gpioa, sim_gpiob, sim_gpioc, sim_gpiof;
extern SPI_Module      sim_spi1, sim_spi2;
extern ADC_Module      sim_adc_regs;
extern TIM_Module      sim_tim1_regs, sim_tim3_regs, sim_tim6_regs, sim_tim8_regs;
extern USART_Module    sim_usart1_regs;
extern DMA_Module      sim_dma_regs;
extern DMA_ChannelType sim_dma_ch[5];
extern EXTI_Module     sim_exti_regs;
extern RTC_Module      sim_rtc_regs;

/* Dynamic hooks for timed ADC/TIM1 capture in fft_analyzer.c */
ADC_Module* sim_adc_hook(void);
TIM_Module* sim_tim1_hook(void);

#define GPIOA   (&sim_gpioa)
#define GPIOB   (&sim_gpiob)
#define GPIOC   (&sim_gpioc)
#define GPIOF   (&sim_gpiof)
#define SPI1    (&sim_spi1)
#define SPI2    (&sim_spi2)
#define ADC     (sim_adc_hook())
#define TIM1    (sim_tim1_hook())
#define TIM3    (&sim_tim3_regs)
#define TIM6    (&sim_tim6_regs)
#define TIM8    (&sim_tim8_regs)
#define USART1  (&sim_usart1_regs)
#define DMA     (&sim_dma_regs)
#define DMA_CH1 (&sim_dma_ch[0])
#define DMA_CH2 (&sim_dma_ch[1])
#define DMA_CH3 (&sim_dma_ch[2])
#define DMA_CH4 (&sim_dma_ch[3])
#define DMA_CH5 (&sim_dma_ch[4])
#define EXTI    (&sim_exti_regs)
#define RTC     (&sim_rtc_regs)

#include "n32g031_gpio.h"
#include "n32g031_rcc.h"
#include "n32g031_spi.h"
#include "n32g031_dma.h"
#include "n32g031_adc.h"
#include "n32g031_tim.h"
#include "n32g031_usart.h"
#include "n32g031_rtc.h"
#include "n32g031_exti.h"
#include "n32g031_opamp.h"

#ifdef __cplusplus
}
#endif

#endif /* __N32G031_H__ */
