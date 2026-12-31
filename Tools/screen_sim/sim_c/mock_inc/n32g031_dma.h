#ifndef __N32G031_DMA_H__
#define __N32G031_DMA_H__

#include <stdint.h>

#define DMA_REMAP_USART1_RX             1U
#define DMA_REMAP_USART1_TX             2U
#define DMA_REMAP_SPI1_TX               3U
#define DMA_REMAP_SPI2_RX               4U
#define DMA_REMAP_SPI2_TX               5U

#define DMA_DIR_PERIPH_SRC              0U
#define DMA_DIR_PERIPH_DST              1U
#define DMA_PERIPH_INC_DISABLE          0U
#define DMA_PERIPH_INC_ENABLE           1U
#define DMA_MEM_INC_DISABLE             0U
#define DMA_MEM_INC_ENABLE              1U
#define DMA_PERIPH_DATA_SIZE_BYTE       0U
#define DMA_PERIPH_DATA_SIZE_HALFWORD   1U
#define DMA_MemoryDataSize_Byte         0U
#define DMA_MemoryDataSize_HalfWord     1U
#define DMA_MODE_NORMAL                 0U
#define DMA_MODE_CIRCULAR               1U
#define DMA_PRIORITY_MEDIUM             1U
#define DMA_PRIORITY_HIGH               2U
#define DMA_PRIORITY_VERY_HIGH          3U
#define DMA_M2M_DISABLE                 0U

#define DMA_FLAG_TC2                    (1UL << 5)
#define DMA_FLAG_HT2                    (1UL << 6)
#define DMA_FLAG_TE2                    (1UL << 7)
#define DMA_FLAG_TC3                    (1UL << 9)
#define DMA_FLAG_HT3                    (1UL << 10)
#define DMA_FLAG_TE3                    (1UL << 11)
#define DMA_FLAG_TC4                    (1UL << 13)
#define DMA_FLAG_HT4                    (1UL << 14)
#define DMA_FLAG_TE4                    (1UL << 15)
#define DMA_FLAG_TC5                    (1UL << 17)
#define DMA_FLAG_HT5                    (1UL << 18)
#define DMA_FLAG_TE5                    (1UL << 19)

void       DMA_RequestRemap(uint32_t remap, DMA_Module* DMAx, DMA_ChannelType* ch, FunctionalState cmd);
void       DMA_EnableChannel(DMA_ChannelType* ch, FunctionalState cmd);
void       DMA_ClearFlag(uint32_t flag, DMA_Module* DMAx);
FlagStatus DMA_GetFlagStatus(uint32_t flag, DMA_Module* DMAx);

#endif
