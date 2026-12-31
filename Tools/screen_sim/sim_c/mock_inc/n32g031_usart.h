#ifndef __N32G031_USART_H__
#define __N32G031_USART_H__

#include <stdint.h>

#define USART_WL_8B             0U
#define USART_STPB_1            0U
#define USART_PE_NO             0U
#define USART_HFCTRL_NONE       0U
#define USART_MODE_RX           0x0004U
#define USART_MODE_TX           0x0008U

#define USART_DMAREQ_RX         0x0040U
#define USART_DMAREQ_TX         0x0080U

#define USART_FLAG_OREF         0x0008U
#define USART_FLAG_RXDNE        0x0020U
#define USART_FLAG_TXC          0x0040U
#define USART_FLAG_TXDE         0x0080U

typedef struct {
    uint32_t BaudRate;
    uint16_t WordLength;
    uint16_t StopBits;
    uint16_t Parity;
    uint16_t HardwareFlowControl;
    uint16_t Mode;
} USART_InitType;

void       USART_DeInit(USART_Module* USARTx);
void       USART_StructInit(USART_InitType* init);
void       USART_Init(USART_Module* USARTx, USART_InitType* init);
void       USART_Enable(USART_Module* USARTx, FunctionalState cmd);
void       USART_EnableDMA(USART_Module* USARTx, uint16_t req, FunctionalState cmd);
FlagStatus USART_GetFlagStatus(USART_Module* USARTx, uint16_t flag);
void       USART_ClrFlag(USART_Module* USARTx, uint16_t flag);
void       USART_SendData(USART_Module* USARTx, uint16_t data);
uint16_t   USART_ReceiveData(USART_Module* USARTx);

#endif
