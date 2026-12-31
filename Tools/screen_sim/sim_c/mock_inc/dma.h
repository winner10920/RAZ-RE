/* Host-safe 64-bit DMA wrapper mock (uses uintptr_t instead of uint32_t for pointers) */
#ifndef N32G031_DMA_WRAPPER_H
#define N32G031_DMA_WRAPPER_H

#include <stdint.h>
#include <stdbool.h>
#include "n32g031.h"
#include "n32g031_dma.h"

void dma_init(void);

void dma_prepare_transfer(DMA_ChannelType* channel,
                          uintptr_t periph_addr,
                          uintptr_t mem_addr,
                          uint16_t bufsize,
                          uint32_t direction,
                          uint32_t periph_inc,
                          uint32_t mem_inc,
                          uint32_t periph_size,
                          uint32_t mem_size,
                          uint32_t mode,
                          uint32_t priority,
                          uint32_t m2m);

void dma_reload_and_start(DMA_ChannelType* channel, uintptr_t mem_addr, uint16_t count);

void dma_start_transfer(DMA_ChannelType* channel,
                        uintptr_t periph_addr,
                        uintptr_t mem_addr,
                        uint16_t bufsize,
                        uint32_t direction,
                        uint32_t periph_inc,
                        uint32_t mem_inc,
                        uint32_t periph_size,
                        uint32_t mem_size,
                        uint32_t mode,
                        uint32_t priority,
                        uint32_t m2m);

void       dma_stop_transfer(DMA_ChannelType* channel);
void       dma_clear_flags(uint32_t flags, DMA_Module* DMAx);
FlagStatus dma_get_flag(uint32_t flag, DMA_Module* DMAx);
bool       dma_wait_complete(DMA_ChannelType* channel, uint32_t timeout_ms);
uint16_t   dma_get_remaining_count(DMA_ChannelType* channel);

#endif
