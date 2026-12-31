#ifndef __N32G031_ADC_H__
#define __N32G031_ADC_H__

#include <stdint.h>

#define ADC_CH_0                    0U
#define ADC_CH_1                    1U
#define ADC_CH_2                    2U
#define ADC_CH_3                    3U
#define ADC_CH_4                    4U
#define ADC_CH_6                    6U
#define ADC_CH_10                   10U

#define ADC_CTRL3_CKMOD_AHB         0U
#define ADC_FLAG_ENDC               (1UL << 1)
#define ADC_STS_RESERVE_MASK        0xFFFFFFFFUL

#define ADC_EXT_TRIGCONV_T1_CC1     ((uint32_t)0x00000000UL)
#define ADC_EXT_TRIGCONV_T1_CC2     ((uint32_t)0x00020000UL)
#define ADC_EXT_TRIGCONV_T1_CC3     ((uint32_t)0x00040000UL)
#define ADC_EXT_TRIGCONV_NONE       ((uint32_t)0x000E0000UL)

#define ADC_SAMP_TIME_6CYCLES5      0U
#define ADC_SAMP_TIME_14CYCLES5     1U
#define ADC_SAMP_TIME_29CYCLES5     2U
#define ADC_SAMP_TIME_42CYCLES5     3U
#define ADC_SAMP_TIME_56CYCLES5     4U
#define ADC_SAMP_TIME_88CYCLES5     5U
#define ADC_SAMP_TIME_120CYCLES5    6U

void ADC_ConfigClk(uint32_t ckmod, uint32_t div);
void ADC_ConfigRegularChannel(ADC_Module* ADCx, uint8_t ch, uint8_t rank, uint8_t samp_time);

#endif
