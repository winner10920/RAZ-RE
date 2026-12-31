#ifndef __N32G031_SPI_H__
#define __N32G031_SPI_H__

#include <stdint.h>

#define SPI_I2S_TE_FLAG                 0x0002U
#define SPI_I2S_RNE_FLAG                0x0001U
#define SPI_I2S_BUSY_FLAG               0x0080U
#define SPI_I2S_DMA_TX                  0x0002U
#define SPI_I2S_DMA_RX                  0x0001U

#define SPI_DIR_DOUBLELINE_FULLDUPLEX   0U
#define SPI_MODE_MASTER                 1U
#define SPI_DATA_SIZE_8BITS             0U
#define SPI_DATA_SIZE_16BITS            1U
#define SPI_CLKPOL_HIGH                 1U
#define SPI_CLKPHA_SECOND_EDGE          1U
#define SPI_NSS_SOFT                    1U
#define SPI_BR_PRESCALER_2              0U
#define SPI_FB_MSB                      0U

typedef struct {
    uint16_t DataDirection;
    uint16_t SpiMode;
    uint16_t DataLen;
    uint16_t CLKPOL;
    uint16_t CLKPHA;
    uint16_t NSS;
    uint16_t BaudRatePres;
    uint16_t FirstBit;
    uint16_t CRCPoly;
} SPI_InitType;

void       SPI_InitStruct(SPI_InitType* init);
void       SPI_Init(SPI_Module* SPIx, SPI_InitType* init);
void       SPI_Enable(SPI_Module* SPIx, FunctionalState cmd);
void       SPI_I2S_EnableDma(SPI_Module* SPIx, uint16_t dma_req, FunctionalState cmd);
FlagStatus SPI_I2S_GetStatus(SPI_Module* SPIx, uint16_t flag);
void       SPI_I2S_TransmitData(SPI_Module* SPIx, uint16_t data);
uint16_t   SPI_I2S_ReceiveData(SPI_Module* SPIx);

#endif
