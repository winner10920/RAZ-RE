/**
 * @file sim_hal.c
 * @brief Host-side N32G031 HAL & Virtual 128x160 NV3029 RGB565 Framebuffer
 *        for running actual RAZ-RE XD0011 firmware UI code natively on a PC.
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <setjmp.h>

#include "n32g031.h"
#include "main.h"
#include "nv3029.h"
#include "dma.h"
#include "spi_flash.h"
#include "pwm.h"
#include "mosfet_pwm.h"
#include "iwdg.h"
#include "voltage_monitor.h"
#include "button.h"
#include "sleep_wake.h"
#include "serial_rpc.h"
#include "settings.h"
#include "gallery.h"
#include "serial_boot.h"
#include "oscilloscope.h"
#include "fft_analyzer.h"
#include "tdr.h"
#include "homescreen.h"
#include "snake.h"

/* ============================================================================
 * Global Mock Peripheral Register Instances
 * ============================================================================ */

uint32_t        SystemCoreClock = 48000000UL;
CoreDebug_Type  sim_coredebug_regs;
GPIO_Module     sim_gpioa, sim_gpiob, sim_gpioc, sim_gpiof;
SPI_Module      sim_spi1, sim_spi2;
ADC_Module      sim_adc_regs;
TIM_Module      sim_tim1_regs, sim_tim3_regs, sim_tim6_regs, sim_tim8_regs;
USART_Module    sim_usart1_regs;
DMA_Module      sim_dma_regs;
DMA_ChannelType sim_dma_ch[5];
EXTI_Module     sim_exti_regs;
RTC_Module      sim_rtc_regs;

volatile VoltageReadings g_voltage_readings;
volatile ADC_MeasurementsType g_adc_measurements;
extern volatile uint8_t mainran;

/* ============================================================================
 * Virtual 128x160 NV3029 RGB565 Framebuffer State Machine
 * ============================================================================ */

static uint16_t s_fb[NV3029_HEIGHT * NV3029_WIDTH];
static bool     s_lcd_dc_data   = false;
static uint8_t  s_lcd_cmd       = 0U;
static uint8_t  s_lcd_arg_idx   = 0U;
static uint8_t  s_lcd_args[8];
static uint8_t  s_win_x0        = 0U;
static uint8_t  s_win_y0        = 0U;
static uint8_t  s_win_x1        = NV3029_WIDTH - 1U;
static uint8_t  s_win_y1        = NV3029_HEIGHT - 1U;
static uint16_t s_cur_x         = 0U;
static uint16_t s_cur_y         = 0U;
static bool     s_hi_pending    = false;
static uint8_t  s_hi_byte       = 0U;
static uint32_t s_lcd_oob_count = 0UL;

static void sim_lcd_write_pixel16(uint16_t rgb565)
{
    if (s_cur_x < NV3029_WIDTH && s_cur_y < NV3029_HEIGHT) {
        s_fb[s_cur_y * NV3029_WIDTH + s_cur_x] = rgb565;
    } else {
        s_lcd_oob_count++;
    }
    s_cur_x++;
    if (s_cur_x > s_win_x1) {
        s_cur_x = s_win_x0;
        s_cur_y++;
        if (s_cur_y > s_win_y1) {
            s_cur_y = s_win_y0;
        }
    }
}

static void sim_lcd_spi_byte(uint8_t b)
{
    if (!s_lcd_dc_data) {
        s_lcd_cmd     = b;
        s_lcd_arg_idx = 0U;
        s_hi_pending  = false;
        if (b == LCD_CMD_RAMWR) {
            s_cur_x = s_win_x0;
            s_cur_y = s_win_y0;
        }
        return;
    }

    if (s_lcd_cmd == LCD_CMD_CASET) {
        if (s_lcd_arg_idx < 4U) {
            s_lcd_args[s_lcd_arg_idx++] = b;
        }
        if (s_lcd_arg_idx == 4U) {
            if (s_lcd_args[0] != 0U || s_lcd_args[2] != 0U ||
                s_lcd_args[1] >= NV3029_WIDTH || s_lcd_args[3] >= NV3029_WIDTH) {
                s_lcd_oob_count++;
            }
            s_win_x0 = s_lcd_args[1];
            s_win_x1 = s_lcd_args[3];
            if (s_win_x0 >= NV3029_WIDTH)  s_win_x0 = NV3029_WIDTH - 1U;
            if (s_win_x1 >= NV3029_WIDTH)  s_win_x1 = NV3029_WIDTH - 1U;
            s_cur_x = s_win_x0;
        }
    } else if (s_lcd_cmd == LCD_CMD_RASET) {
        if (s_lcd_arg_idx < 4U) {
            s_lcd_args[s_lcd_arg_idx++] = b;
        }
        if (s_lcd_arg_idx == 4U) {
            if (s_lcd_args[0] != 0U || s_lcd_args[2] != 0U ||
                s_lcd_args[1] >= NV3029_HEIGHT || s_lcd_args[3] >= NV3029_HEIGHT) {
                s_lcd_oob_count++;
            }
            s_win_y0 = s_lcd_args[1];
            s_win_y1 = s_lcd_args[3];
            if (s_win_y0 >= NV3029_HEIGHT) s_win_y0 = NV3029_HEIGHT - 1U;
            if (s_win_y1 >= NV3029_HEIGHT) s_win_y1 = NV3029_HEIGHT - 1U;
            s_cur_y = s_win_y0;
        }
    } else if (s_lcd_cmd == LCD_CMD_RAMWR) {
        if (!s_hi_pending) {
            s_hi_byte    = b;
            s_hi_pending = true;
        } else {
            uint16_t px = (uint16_t)(((uint16_t)s_hi_byte << 8) | (uint16_t)b);
            s_hi_pending = false;
            sim_lcd_write_pixel16(px);
        }
    }
}

/* ============================================================================
 * Virtual 4 MB External SPI Flash
 * ============================================================================ */

#define SIM_FLASH_SIZE (4U * 1024U * 1024U)
static uint8_t  s_flash[SIM_FLASH_SIZE];
static bool     s_flash_inited      = false;
static uint32_t s_flash_stream_addr = 0UL;

static void ensure_flash_init(void)
{
    if (!s_flash_inited) {
        memset(s_flash, 0xFF, sizeof(s_flash));
        s_flash_inited = true;
    }
}

/* ============================================================================
 * Virtual GPIO, Timers, ADC, RTC, Button, Sleep, UART, & Flow-Control Hooks
 * ============================================================================ */

static uint32_t s_ticks_ms              = 1000UL;
static uint8_t  s_bl_duty               = 50U;
static uint32_t s_bl_freq               = 20000UL;

/* RTC calendar */
static uint8_t  s_rtc_year              = 26U;
static uint8_t  s_rtc_month             = 12U;
static uint8_t  s_rtc_day               = 31U;
static uint8_t  s_rtc_hour              = 11U;
static uint8_t  s_rtc_min               = 30U;
static uint8_t  s_rtc_sec               = 0U;
static uint8_t  s_rtc_wd                = 4U;

/* SleepWake mock */
static uint32_t s_sleep_timeout_sec     = 10U;
static uint32_t s_sleep_remaining_sec   = 8U;
static bool     s_swd_connected         = true;
static bool     s_sleeping              = false;

/* Button mock */
static bool          s_btn_pressed      = false;
static uint32_t      s_btn_press_dur    = 0U;
static bool          s_btn_held_wake    = false;
static ButtonState_t s_btn_last_action  = BUTTON_STATE_NONE;
static uint8_t       s_btn_clicks       = 0U;

/* Main loop simulation hooks */
static bool     s_main_sim_active       = false;
static int      s_main_sim_mode         = 0; /* 0=normal, 1=crit_low_batt, 2=uart_banner, 3=fft_hold */
static int      s_main_step_count       = 0;
static bool     s_stop_on_sleep         = false;
static uint32_t s_stop_on_delay_val     = 0UL;
static jmp_buf  s_main_jmp;

/* FFT / Scope ADC capture mock */
static int16_t  s_fft_samples[256];
static uint16_t s_fft_sample_idx        = 0U;
static bool     s_tim1_enabled          = false;

/* TDR ETS ADC capture mock (indexed by TIM1->CCDAT1) */
static uint16_t s_tdr_trace[128];
static uint8_t  s_tdr_trace_len         = 128U;
static uint8_t  s_tdr_step_ticks        = 1U;
static uint8_t  s_tdr_hw_mode           = 0U;
static bool     s_tdr_mock_enabled      = false;

/* DMA channel tracking */
typedef struct {
    uintptr_t periph_addr;
    uintptr_t mem_addr;
    uint16_t  bufsize;
    uint32_t  direction;
    uint32_t  mem_inc;
    uint32_t  mem_size;
    uint32_t  mode;
    bool      enabled;
} SimDmaCh_t;

static SimDmaCh_t s_dma_state[5];
static uint16_t   s_srpc_rx_write_pos = 0U;
static char       s_srpc_tx_log[4096];
static size_t     s_srpc_tx_len       = 0U;

/* SerialBoot mock UART queue */
static const uint8_t *s_sboot_rx_ptr     = NULL;
static uint32_t       s_sboot_rx_len     = 0UL;
static uint32_t       s_sboot_rx_pos     = 0UL;
static bool           s_sboot_sim_active = false;
static uint32_t       s_sboot_wait_polls = 0UL;
static jmp_buf        s_sboot_jmp;

/* ============================================================================
 * Mock N32G031 StdPeriph Implementations
 * ============================================================================ */

ADC_Module* sim_adc_hook(void)
{
    /* External TIM1_CC1 trigger mode used by TDR ETS engine */
    if (((sim_adc_regs.CTRL2 & (1UL << 20)) != 0UL) &&
        ((sim_adc_regs.CTRL2 & 0x000E0000UL) == ADC_EXT_TRIGCONV_T1_CC1) &&
        s_tim1_enabled) {
        sim_adc_regs.STS |= ADC_FLAG_ENDC;
        if (s_tdr_mock_enabled && s_tdr_trace_len > 0U) {
            uint16_t cc1 = sim_tim1_regs.CCDAT1;
            int32_t idx = 0;
            if (s_tdr_hw_mode == TDR_MODE_COIL) {
                int32_t base = (int32_t)TDR_LAUNCH_TICK - (int32_t)(TDR_PRE_LAUNCH_BINS * s_tdr_step_ticks);
                idx = ((int32_t)cc1 - base) / (int32_t)(s_tdr_step_ticks ? s_tdr_step_ticks : 1U);
            } else {
                if ((sim_gpioa.PBSC & GPIO_PIN_4) == 0UL) {
                    idx = 0;
                } else {
                    idx = (int32_t)TDR_PRE_LAUNCH_BINS +
                          (((int32_t)cc1 - 1) / (int32_t)(s_tdr_step_ticks ? s_tdr_step_ticks : 1U));
                }
            }
            if (idx < 0) idx = 0;
            if (idx >= (int32_t)s_tdr_trace_len) idx = (int32_t)(s_tdr_trace_len - 1U);
            sim_adc_regs.DAT = (uint32_t)(s_tdr_trace[idx] & 0x0FFFU);
        } else {
            sim_adc_regs.DAT = 2048UL;
        }
        return &sim_adc_regs;
    }

    if ((sim_adc_regs.CTRL2 & (1UL << 22)) != 0UL) {
        sim_adc_regs.CTRL2 &= ~(1UL << 22);
        sim_adc_regs.STS   |= ADC_FLAG_ENDC;
        if (s_tim1_enabled) {
            sim_adc_regs.DAT = (uint32_t)(s_fft_samples[s_fft_sample_idx & 0xFFU] & 0x0FFF);
            s_fft_sample_idx++;
        } else {
            sim_adc_regs.DAT = 2048UL;
        }
    }
    return &sim_adc_regs;
}

TIM_Module* sim_tim1_hook(void)
{
    if (s_tim1_enabled) {
        sim_tim1_regs.STS |= TIM_FLAG_UPDATE;
    }
    return &sim_tim1_regs;
}

void GPIO_InitStruct(GPIO_InitType* init)
{
    if (init) memset(init, 0, sizeof(*init));
}

void GPIO_InitPeripheral(GPIO_Module* GPIOx, GPIO_InitType* init)
{
    (void)GPIOx; (void)init;
}

void GPIO_SetBits(GPIO_Module* GPIOx, uint16_t Pin)
{
    if (GPIOx) GPIOx->POD |= Pin;
    if (GPIOx == NV3029_DC_GPIO_PORT && (Pin & NV3029_DC_PIN)) {
        s_lcd_dc_data = true;
    }
}

void GPIO_ResetBits(GPIO_Module* GPIOx, uint16_t Pin)
{
    if (GPIOx) GPIOx->POD &= (uint32_t)~Pin;
    if (GPIOx == NV3029_DC_GPIO_PORT && (Pin & NV3029_DC_PIN)) {
        s_lcd_dc_data = false;
    }
}

uint8_t GPIO_ReadInputDataBit(GPIO_Module* GPIOx, uint16_t Pin)
{
    if (!GPIOx) return RESET;
    return ((GPIOx->PID & Pin) != 0U) ? SET : RESET;
}

void RCC_EnableAPB2PeriphClk(uint32_t periph, FunctionalState cmd) { (void)periph; (void)cmd; }
void RCC_EnableAPB1PeriphClk(uint32_t periph, FunctionalState cmd) { (void)periph; (void)cmd; }
void RCC_EnableAHBPeriphClk(uint32_t periph, FunctionalState cmd)  { (void)periph; (void)cmd; }
uint32_t RCC_GetRTCClkSrc(void)                                    { return RCC_RTCCLK_SRC_LSI; }
void RCC_EnableLsi(FunctionalState cmd)                            { (void)cmd; }
FlagStatus RCC_GetFlagStatus(uint8_t flag)                         { (void)flag; return SET; }
void RCC_ConfigRtcClk(uint32_t src)                                { (void)src; }
void RCC_EnableRtcClk(FunctionalState cmd)                         { (void)cmd; }

void SPI_InitStruct(SPI_InitType* init) { if (init) memset(init, 0, sizeof(*init)); }
void SPI_Init(SPI_Module* SPIx, SPI_InitType* init) { (void)SPIx; (void)init; }
void SPI_Enable(SPI_Module* SPIx, FunctionalState cmd)
{
    if (!SPIx) return;
    if (cmd == ENABLE) SPIx->CTRL1 |= 0x0040U;
    else               SPIx->CTRL1 &= (uint16_t)~0x0040U;
}
void SPI_I2S_EnableDma(SPI_Module* SPIx, uint16_t req, FunctionalState cmd)
{
    (void)SPIx; (void)req; (void)cmd;
}
FlagStatus SPI_I2S_GetStatus(SPI_Module* SPIx, uint16_t flag)
{
    (void)SPIx;
    if (flag == SPI_I2S_TE_FLAG)   return SET;
    if (flag == SPI_I2S_BUSY_FLAG) return RESET;
    if (flag == SPI_I2S_RNE_FLAG)  return RESET;
    return RESET;
}
void SPI_I2S_TransmitData(SPI_Module* SPIx, uint16_t data)
{
    if (SPIx == NV3029_SPI) {
        sim_lcd_spi_byte((uint8_t)(data & 0xFFU));
    }
}
uint16_t SPI_I2S_ReceiveData(SPI_Module* SPIx) { (void)SPIx; return 0U; }

void ADC_ConfigClk(uint32_t ckmod, uint32_t div) { (void)ckmod; (void)div; }
void ADC_ConfigRegularChannel(ADC_Module* ADCx, uint8_t ch, uint8_t rank, uint8_t samp_time)
{
    (void)ADCx; (void)ch; (void)rank; (void)samp_time;
}

void TIM_InitTimBaseStruct(TIM_TimeBaseInitType* init) { if (init) memset(init, 0, sizeof(*init)); }
void TIM_InitTimeBase(TIM_Module* TIMx, TIM_TimeBaseInitType* init)
{
    if (TIMx && init) {
        TIMx->PSC = init->Prescaler;
        TIMx->AR  = init->Period;
    }
}
void TIM_ConfigArPreload(TIM_Module* TIMx, FunctionalState cmd) { (void)TIMx; (void)cmd; }
void TIM_InitOcStruct(OCInitType* init) { if (init) memset(init, 0, sizeof(*init)); }
void TIM_InitOc1(TIM_Module* TIMx, OCInitType* init) { if (TIMx && init) TIMx->CCDAT1 = init->Pulse; }
void TIM_InitOc3(TIM_Module* TIMx, OCInitType* init) { if (TIMx && init) TIMx->CCDAT3 = init->Pulse; }
void TIM_ConfigOc1Preload(TIM_Module* TIMx, uint16_t preload) { (void)TIMx; (void)preload; }
void TIM_ConfigOc3Preload(TIM_Module* TIMx, uint16_t preload) { (void)TIMx; (void)preload; }
void TIM_SetCmp1(TIM_Module* TIMx, uint16_t cmp1) { if (TIMx) TIMx->CCDAT1 = cmp1; }

void TIM_Enable(TIM_Module* TIMx, FunctionalState cmd)
{
    if (TIMx == &sim_tim1_regs) {
        s_tim1_enabled = (cmd == ENABLE);
        if (s_tim1_enabled) {
            s_fft_sample_idx = 0U;
            sim_tim1_regs.STS |= TIM_FLAG_UPDATE;
            if ((sim_gpioa.PBC & GPIO_PIN_4) != 0UL) {
                sim_gpioa.PBSC &= ~(uint32_t)GPIO_PIN_4;
                sim_gpioa.PBC  &= ~(uint32_t)GPIO_PIN_4;
            }
        }
    }
}
void TIM_EnableCtrlPwmOutputs(TIM_Module* TIMx, FunctionalState cmd) { (void)TIMx; (void)cmd; }

void EXTI_ClrITPendBit(uint32_t line) { (void)line; }
void OPAMP_StructInit(OPAMP_InitType* init) { if (init) memset(init, 0, sizeof(*init)); }
void OPAMP_Init(OPAMP_InitType* init) { (void)init; }
void OPAMP_Enable(FunctionalState cmd) { (void)cmd; }
void OPAMP_SetVpSel(uint32_t vpsel) { (void)vpsel; }

void RTC_EnableWriteProtection(FunctionalState cmd) { (void)cmd; }
void RTC_EnableBypassShadow(FunctionalState cmd)    { (void)cmd; }
ErrorStatus RTC_ConfigCalendar(uint32_t fmt, RTC_InitType* init, RTC_DateType* date,
                               RTC_TimeType* time, FunctionalState delay_cmd)
{
    (void)fmt; (void)init; (void)delay_cmd;
    if (date) {
        s_rtc_year  = date->Year;
        s_rtc_month = date->Month;
        s_rtc_day   = date->Date;
        s_rtc_wd    = date->WeekDay;
    }
    if (time) {
        s_rtc_hour  = time->Hours;
        s_rtc_min   = time->Minutes;
        s_rtc_sec   = time->Seconds;
    }
    return SUCCESS;
}
void RTC_GetTime(uint32_t fmt, RTC_TimeType* time)
{
    (void)fmt;
    if (time) {
        time->Hours   = s_rtc_hour;
        time->Minutes = s_rtc_min;
        time->Seconds = s_rtc_sec;
        time->H12     = RTC_AM_H12;
    }
}
void RTC_GetDate(uint32_t fmt, RTC_DateType* date)
{
    (void)fmt;
    if (date) {
        date->Year    = s_rtc_year;
        date->Month   = s_rtc_month;
        date->Date    = s_rtc_day;
        date->WeekDay = s_rtc_wd;
    }
}

/* USART1 mock (used by serial_rpc.c & serial_boot.c) */
void USART_DeInit(USART_Module* USARTx)             { (void)USARTx; }
void USART_StructInit(USART_InitType* init)         { if (init) memset(init, 0, sizeof(*init)); }
void USART_Init(USART_Module* USARTx, USART_InitType* init) { (void)USARTx; (void)init; }
void USART_Enable(USART_Module* USARTx, FunctionalState cmd) { (void)USARTx; (void)cmd; }
void USART_EnableDMA(USART_Module* USARTx, uint16_t req, FunctionalState cmd)
{
    (void)USARTx; (void)req; (void)cmd;
}
void USART_ClrFlag(USART_Module* USARTx, uint16_t flag) { (void)USARTx; (void)flag; }

FlagStatus USART_GetFlagStatus(USART_Module* USARTx, uint16_t flag)
{
    (void)USARTx;
    if (flag == USART_FLAG_TXDE || flag == USART_FLAG_TXC) {
        return SET;
    }
    if (flag == USART_FLAG_OREF) {
        return RESET;
    }
    if (flag == USART_FLAG_RXDNE) {
        if (s_sboot_sim_active) {
            if (s_sboot_rx_ptr && s_sboot_rx_pos < s_sboot_rx_len) {
                return SET;
            }
            /* Queue drained: let caller see 1 poll tick then cleanly jump out */
            s_sboot_wait_polls++;
            if (s_sboot_wait_polls >= 2UL) {
                longjmp(s_sboot_jmp, 1);
            }
        }
        return RESET;
    }
    return RESET;
}

void USART_SendData(USART_Module* USARTx, uint16_t data)
{
    (void)USARTx;
    if (s_srpc_tx_len + 1U < sizeof(s_srpc_tx_log)) {
        s_srpc_tx_log[s_srpc_tx_len++] = (char)(data & 0xFFU);
        s_srpc_tx_log[s_srpc_tx_len]   = '\0';
    }
}

uint16_t USART_ReceiveData(USART_Module* USARTx)
{
    (void)USARTx;
    if (s_sboot_sim_active && s_sboot_rx_ptr && s_sboot_rx_pos < s_sboot_rx_len) {
        return (uint16_t)s_sboot_rx_ptr[s_sboot_rx_pos++];
    }
    return 0U;
}

/* ============================================================================
 * Mock DMA Driver (handles SPI1 LCD TX, SPI2 Flash RX, USART1 RX/TX)
 * ============================================================================ */

static int dma_ch_idx(DMA_ChannelType* ch)
{
    for (int i = 0; i < 5; i++) {
        if (ch == &sim_dma_ch[i]) return i;
    }
    return -1;
}

static void dma_execute_channel(int idx)
{
    if (idx < 0 || idx >= 5) return;
    SimDmaCh_t *c = &s_dma_state[idx];
    if (!c->enabled || c->bufsize == 0U || c->mem_addr == 0U) return;

    if (idx == 1) {
        /* DMA_CH2: USART1 TX */
        const char *src = (const char *)c->mem_addr;
        for (uint16_t i = 0U; i < c->bufsize; i++) {
            if (s_srpc_tx_len + 1U < sizeof(s_srpc_tx_log)) {
                s_srpc_tx_log[s_srpc_tx_len++] = src[i];
            }
        }
        s_srpc_tx_log[s_srpc_tx_len] = '\0';
    } else if (idx == 2) {
        /* DMA_CH3: SPI1 TX (LCD pixels or bytes) */
        if (c->mem_size == DMA_MemoryDataSize_HalfWord) {
            const uint16_t *p16 = (const uint16_t *)c->mem_addr;
            if (c->mem_inc == DMA_MEM_INC_DISABLE) {
                uint16_t color = p16[0];
                for (uint32_t i = 0U; i < c->bufsize; i++) {
                    sim_lcd_write_pixel16(color);
                }
            } else {
                for (uint32_t i = 0U; i < c->bufsize; i++) {
                    sim_lcd_write_pixel16(p16[i]);
                }
            }
        } else {
            const uint8_t *p8 = (const uint8_t *)c->mem_addr;
            for (uint32_t i = 0U; i < c->bufsize; i++) {
                sim_lcd_spi_byte(p8[i]);
            }
        }
    } else if (idx == 3) {
        /* DMA_CH4: SPI2 RX (External SPI Flash read into RAM buffer) */
        ensure_flash_init();
        uint8_t *dst = (uint8_t *)c->mem_addr;
        sFLASH_ReadBuffer(dst, s_flash_stream_addr, c->bufsize);
        s_flash_stream_addr += c->bufsize;
    }
}

void dma_init(void) { memset(s_dma_state, 0, sizeof(s_dma_state)); }
void DMA_RequestRemap(uint32_t remap, DMA_Module* DMAx, DMA_ChannelType* ch, FunctionalState cmd)
{
    (void)remap; (void)DMAx; (void)ch; (void)cmd;
}
void DMA_ClearFlag(uint32_t flag, DMA_Module* DMAx) { (void)flag; (void)DMAx; }
FlagStatus DMA_GetFlagStatus(uint32_t flag, DMA_Module* DMAx) { (void)flag; (void)DMAx; return SET; }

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
                          uint32_t m2m)
{
    (void)periph_inc; (void)periph_size; (void)priority; (void)m2m;
    int idx = dma_ch_idx(channel);
    if (idx < 0) return;
    s_dma_state[idx].periph_addr = periph_addr;
    s_dma_state[idx].mem_addr    = mem_addr;
    s_dma_state[idx].bufsize     = bufsize;
    s_dma_state[idx].direction   = direction;
    s_dma_state[idx].mem_inc     = mem_inc;
    s_dma_state[idx].mem_size    = mem_size;
    s_dma_state[idx].mode        = mode;
    s_dma_state[idx].enabled     = false;
    if (idx == 0) {
        s_srpc_rx_write_pos = 0U;
    }
}

void DMA_EnableChannel(DMA_ChannelType* ch, FunctionalState cmd)
{
    int idx = dma_ch_idx(ch);
    if (idx < 0) return;
    s_dma_state[idx].enabled = (cmd == ENABLE);
    if (cmd == ENABLE && idx != 0) {
        dma_execute_channel(idx);
    }
}

void dma_reload_and_start(DMA_ChannelType* channel, uintptr_t mem_addr, uint16_t count)
{
    int idx = dma_ch_idx(channel);
    if (idx < 0) return;
    s_dma_state[idx].mem_addr = mem_addr;
    s_dma_state[idx].bufsize  = count;
    s_dma_state[idx].enabled  = true;
    dma_execute_channel(idx);
}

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
                        uint32_t m2m)
{
    dma_prepare_transfer(channel, periph_addr, mem_addr, bufsize, direction,
                         periph_inc, mem_inc, periph_size, mem_size, mode, priority, m2m);
    DMA_EnableChannel(channel, ENABLE);
}

void dma_stop_transfer(DMA_ChannelType* channel) { DMA_EnableChannel(channel, DISABLE); }
void dma_clear_flags(uint32_t flags, DMA_Module* DMAx) { (void)flags; (void)DMAx; }
FlagStatus dma_get_flag(uint32_t flag, DMA_Module* DMAx) { (void)flag; (void)DMAx; return SET; }
bool dma_wait_complete(DMA_ChannelType* channel, uint32_t timeout_ms) { (void)channel; (void)timeout_ms; return true; }

uint16_t dma_get_remaining_count(DMA_ChannelType* channel)
{
    int idx = dma_ch_idx(channel);
    if (idx == 0 && s_dma_state[0].bufsize > 0U) {
        return (uint16_t)(s_dma_state[0].bufsize - (s_srpc_rx_write_pos % s_dma_state[0].bufsize));
    }
    return 0U;
}

/* ============================================================================
 * Mock SPI Flash Driver
 * ============================================================================ */

void sFLASH_DeInit(void) {}
void sFLASH_Init(void)   { ensure_flash_init(); }

void sFLASH_EraseSector(uint32_t SectorAddr)
{
    ensure_flash_init();
    uint32_t base = SectorAddr & ~0xFFFUL;
    if (base + 4096UL <= SIM_FLASH_SIZE) {
        memset(&s_flash[base], 0xFF, 4096U);
    }
}

void sFLASH_EraseBulk(void)
{
    ensure_flash_init();
    memset(s_flash, 0xFF, sizeof(s_flash));
}

void sFLASH_WritePage(uint8_t* pBuffer, uint32_t WriteAddr, uint16_t NumByteToWrite)
{
    sFLASH_WriteBuffer(pBuffer, WriteAddr, NumByteToWrite);
}

void sFLASH_WriteBuffer(uint8_t* pBuffer, uint32_t WriteAddr, uint16_t NumByteToWrite)
{
    ensure_flash_init();
    if (!pBuffer) return;
    for (uint16_t i = 0U; i < NumByteToWrite; i++) {
        uint32_t a = WriteAddr + i;
        if (a < SIM_FLASH_SIZE) {
            s_flash[a] = pBuffer[i];
        }
    }
}

void sFLASH_ReadBuffer(uint8_t* pBuffer, uint32_t ReadAddr, uint16_t NumByteToRead)
{
    ensure_flash_init();
    if (!pBuffer) return;
    for (uint16_t i = 0U; i < NumByteToRead; i++) {
        uint32_t a = ReadAddr + i;
        pBuffer[i] = (a < SIM_FLASH_SIZE) ? s_flash[a] : 0xFFU;
    }
}

uint32_t sFLASH_ReadID(void) { return sFlash_unk_ID; }
void sFLASH_StartReadSequence(uint32_t ReadAddr) { s_flash_stream_addr = ReadAddr; }
uint8_t sFLASH_ReadRegister(uint8_t reg) { (void)reg; return 0U; }
uint8_t sFLASH_ReadByte(void) { return 0U; }
uint8_t sFLASH_SendByte(uint8_t byte) { (void)byte; return 0U; }
uint16_t sFLASH_SendHalfWord(uint16_t hw) { (void)hw; return 0U; }
void sFLASH_WriteEnable(void) {}
void sFLASH_WaitForWriteEnd(void) {}

/* ============================================================================
 * Mock PWM, MOSFET PWM, IWDG, VoltageMonitor, Button, SleepWake
 * ============================================================================ */

void     PWM_Init(uint32_t frequency) { s_bl_freq = frequency; }
void     PWM_SetDutyCycle(uint8_t duty_cycle) { s_bl_duty = duty_cycle; }
void     PWM_SetFrequency(uint32_t frequency) { s_bl_freq = frequency; }
uint8_t  PWM_GetDutyCycle(void) { return s_bl_duty; }
uint32_t PWM_GetFrequency(void) { return s_bl_freq; }
void     PWM_Enable(uint8_t enable) { (void)enable; }
bool     PWM_FadeStep(uint8_t target_duty, uint8_t step) { (void)step; s_bl_duty = target_duty; return true; }

void     MosfetPWM_Init(void) {}
bool     MosfetPWM_Set(uint8_t ch, uint32_t freq_hz, uint8_t duty_pct) { (void)ch; (void)freq_hz; (void)duty_pct; return true; }
bool     MosfetPWM_SetDuty(uint8_t ch, uint8_t duty_pct) { (void)ch; (void)duty_pct; return true; }
void     MosfetPWM_AllOff(void) {}
uint32_t MosfetPWM_GetFrequency(uint8_t ch) { (void)ch; return 1000UL; }
uint8_t  MosfetPWM_GetDuty(uint8_t ch) { (void)ch; return 0U; }
bool     MosfetPWM_IsActive(uint8_t ch) { (void)ch; return false; }

void     IWDG_Init(uint32_t timeout_ms) { (void)timeout_ms; }
void     IWDG_Feed(void) {}
uint8_t  IWDG_IsEnabled(void) { return 0U; }

void     VoltageMonitor_Init(void) {}
void     VoltageMonitor_UpdateReadings(void) {}
uint16_t VoltageMonitor_ReadChannel(uint8_t channel) { (void)channel; return 2048U; }
uint16_t VoltageMonitor_ConvertToMillivolts(uint16_t adc_value) { return (uint16_t)((adc_value * 3000UL) / 4095UL); }

void Button_Init(void) {}
void Button_Update(void)
{
    if (!s_main_sim_active) return;

    s_main_step_count++;
    if (s_main_sim_mode == 0) {
        /* Boot -> Home Screen (DIAG selected) -> 1.5s hold launches Diagnostics -> 160ms UI draw */
        if (s_main_step_count == 1) {
            s_btn_pressed   = true;
            s_btn_press_dur = HOME_OPEN_HOLD_MS + 50U;
            sim_gpioa.PID  &= ~GPIO_PIN_7;
        } else if (s_main_step_count == 2) {
            s_btn_pressed   = false;
            s_btn_press_dur = 0U;
            sim_gpioa.PID  |= GPIO_PIN_7;
            s_ticks_ms     += 160UL;
        } else {
            mainran = 0U;
        }
    } else if (s_main_sim_mode == 1) {
        /* Low-batt critical cutoff triggers directly on 160ms telemetry pass */
        if (s_main_step_count == 1) {
            s_ticks_ms += 160UL;
        } else {
            mainran = 0U;
        }
    } else if (s_main_sim_mode == 2) {
        /* 7-second hold -> UART MODE banner from Home Screen */
        if (s_main_step_count == 1) {
            s_btn_pressed   = true;
            s_btn_press_dur = 7100U;
            s_stop_on_delay_val = 500UL;
        } else {
            mainran = 0U;
        }
    } else if (s_main_sim_mode == 3) {
        /* Home Screen mid-hold (730ms / 1000ms) progress bar preview */
        if (s_main_step_count == 1) {
            s_btn_pressed   = true;
            s_btn_press_dur = 730U;
            sim_gpioa.PID  &= ~GPIO_PIN_7;
        } else {
            mainran = 0U;
        }
    }
}
ButtonState_t Button_GetLastAction(void)            { return s_btn_last_action; }
void          Button_ClearAction(void)              { s_btn_last_action = BUTTON_STATE_NONE; }
uint32_t      Button_GetPressDuration(void)         { return s_btn_press_dur; }
bool          Button_IsPressed(void)                { return s_btn_pressed; }
bool          Button_WasPressedOnWakeup(void)       { return s_btn_held_wake; }
void          Button_SetPressedOnWakeup(void)       { s_btn_held_wake = true; }
void          Button_ClearPressedOnWakeup(void)     { s_btn_held_wake = false; }
uint8_t       Button_GetMultiClickCount(void)       { return s_btn_clicks; }
void          Button_ClearMultiClickCount(void)     { s_btn_clicks = 0U; }
void          Button_SetMultiClickWindow(uint16_t w){ (void)w; }
void          Button_SetMultiClickMax(uint8_t m)    { (void)m; }
void          Button_IgnoreUntilRelease(void)       { s_btn_clicks = 0U; s_btn_last_action = BUTTON_STATE_NONE; }
bool          Button_HasPendingInput(void)          { return s_btn_pressed || (s_btn_clicks > 0U) || (s_btn_last_action != BUTTON_STATE_NONE); }
uint32_t      Button_GetTicks(void)                 { return s_ticks_ms; }

void     SleepWake_Init(uint32_t timeout_sec)         { s_sleep_timeout_sec = timeout_sec; }
void     SleepWake_EnableTimeout(uint32_t timeout_sec){ s_sleep_timeout_sec = timeout_sec; }
void     SleepWake_DisableTimeout(void)               { s_sleep_timeout_sec = 0U; }
void     SleepWake_ResetTimer(void)                   {}
void     SleepWake_GoToSleep(void)                    { s_sleeping = true; }
bool     SleepWake_CheckTimeout(void)                 { return false; }
bool     SleepWake_IsSleeping(void)                   { return s_sleeping; }
void     SleepWake_WakeUp(void)                       { s_sleeping = false; }
uint32_t SleepWake_GetTimeRemaining(void)             { return s_sleep_remaining_sec; }
bool     SleepWake_IsTimeoutEnabled(void)             { return s_sleep_timeout_sec > 0U; }
bool     SleepWake_IsWakeInterruptTriggered(void)     { return false; }
void     SleepWake_ClearWakeInterrupt(void)           {}
void     SleepWake_SetDebugMode(bool enable)          { (void)enable; }
bool     SleepWake_IsDebugMode(void)                  { return false; }
bool     SleepWake_IsSWDConnected(void)               { return s_swd_connected; }
void     SleepWake_RestoreFullPower(void)             {}
bool     SleepWake_HandleUltraLowPowerWake(void)      { return true; }
void     SleepWake_EnterUltraLowPower(void)
{
    if (s_stop_on_sleep) {
        longjmp(s_main_jmp, 1);
    }
}

/* Override Delay() in main.c via -DDelay=fw_Delay so our Delay() stays fast & hookable */
void Delay(volatile uint32_t count)
{
    if (s_stop_on_delay_val != 0UL && count == s_stop_on_delay_val) {
        s_stop_on_delay_val = 0UL;
        longjmp(s_main_jmp, 2);
    }
}

/* Hook called right before serial_boot.c tries to reset MCU or jump into ARM SRAM stub */
void sim_sboot_intercept_exit(void)
{
    if (s_sboot_sim_active) {
        longjmp(s_sboot_jmp, 2);
    }
}

/* ============================================================================
 * Exported Python ctypes API
 * ============================================================================ */

void sim_reset_all(void)
{
    memset(s_fb, 0, sizeof(s_fb));
    s_lcd_dc_data       = false;
    s_lcd_cmd           = 0U;
    s_lcd_arg_idx       = 0U;
    s_win_x0            = 0U;
    s_win_y0            = 0U;
    s_win_x1            = NV3029_WIDTH - 1U;
    s_win_y1            = NV3029_HEIGHT - 1U;
    s_cur_x             = 0U;
    s_cur_y             = 0U;
    s_hi_pending        = false;

    s_ticks_ms          = 10000UL;
    s_sleep_timeout_sec = 10U;
    s_sleep_remaining_sec = 8U;
    s_swd_connected     = true;
    s_sleeping          = false;

    s_btn_pressed       = false;
    s_btn_press_dur     = 0U;
    s_btn_held_wake     = false;
    s_btn_last_action   = BUTTON_STATE_NONE;
    s_btn_clicks        = 0U;

    s_main_sim_active   = false;
    s_main_sim_mode     = 0;
    s_main_step_count   = 0;
    s_stop_on_sleep     = false;
    s_stop_on_delay_val = 0UL;

    s_sboot_sim_active  = false;
    s_srpc_tx_len       = 0U;
    s_srpc_tx_log[0]    = '\0';
    s_lcd_oob_count     = 0UL;
    s_tdr_mock_enabled  = false;
    sim_adc_regs.CTRL2  = ADC_EXT_TRIGCONV_NONE;
    sim_adc_regs.STS    = 0UL;
    sim_gpioa.PBSC      = 0UL;
    sim_gpioa.PBC       = 0UL;

    /* Default GPIO input idle states: PA7 BUTTON HIGH (released), PB1 CHRG HIGH (unplugged),
     * PA3 MIC LOW (no puff), PC15 VPSW HIGH */
    sim_gpioa.PID = GPIO_PIN_7;
    sim_gpiob.PID = GPIO_PIN_1;
    sim_gpioc.PID = GPIO_PIN_14 | GPIO_PIN_15;

    /* Default observed XD0011 LCD ID: 333025-333025 */
    spi_rx_data_04[0] = 0x33; spi_rx_data_04[1] = 0x30; spi_rx_data_04[2] = 0x25;
    spi_rx_data_d3[0] = 0x33; spi_rx_data_d3[1] = 0x30; spi_rx_data_d3[2] = 0x25;

    /* Default realistic telemetry */
    g_voltage_readings.batt_mv      = 3920U;
    g_voltage_readings.batt_percent = 78U;
    g_voltage_readings.vdd_mv       = 3012U;
    g_voltage_readings.pa0_mv       = 1495U;
    g_voltage_readings.pa1_tv1_mv   = 0U;
    g_voltage_readings.pa2_tv2_mv   = 0U;
    g_voltage_readings.temp_c_x100  = 2745;

    /* Ensure all active firmware modes are cleanly exited */
    if (TDR_IsActive())          TDR_Exit();
    if (Oscilloscope_IsActive()) Oscilloscope_Exit();
    if (FFTAnalyzer_IsActive())  FFTAnalyzer_Exit();
    if (Snake_IsActive())        Snake_Exit();
    if (Settings_IsActive())     Settings_Exit(false);
    if (Gallery_IsActive())      Gallery_Exit();
    if (HomeScreen_IsActive())   HomeScreen_Exit();
    if (SerialRPC_IsActive())    SerialRPC_ReleaseToSWD();
    HomeScreen_SetSelected(HOME_APP_DIAG);

    /* Reset LCD framebuffer back to black and clear any reset-phase OOB counter */
    memset(s_fb, 0, sizeof(s_fb));
    s_lcd_oob_count = 0UL;
}

uint32_t sim_get_lcd_oob_count(void)
{
    return s_lcd_oob_count;
}

void sim_tdr_set_trace(const uint16_t *trace, uint8_t count, uint8_t step_ticks, uint8_t hw_mode)
{
    if (!trace) {
        s_tdr_mock_enabled = false;
        return;
    }
    if (count > 128U) count = 128U;
    memcpy(s_tdr_trace, trace, (size_t)count * sizeof(uint16_t));
    s_tdr_trace_len    = count;
    s_tdr_step_ticks   = step_ticks ? step_ticks : 1U;
    s_tdr_hw_mode      = hw_mode;
    s_tdr_mock_enabled = true;
}

const uint16_t* sim_get_framebuffer(void)
{
    return s_fb;
}

void sim_flash_clear(void)
{
    s_flash_inited = true;
    memset(s_flash, 0xFF, sizeof(s_flash));
}

void sim_flash_load(const uint8_t *data, uint32_t len, uint32_t offset)
{
    ensure_flash_init();
    if (!data || offset >= SIM_FLASH_SIZE) return;
    if (offset + len > SIM_FLASH_SIZE) len = SIM_FLASH_SIZE - offset;
    memcpy(&s_flash[offset], data, len);
}

void sim_set_ticks(uint32_t ms)     { s_ticks_ms = ms; }
void sim_advance_ticks(uint32_t ms) { s_ticks_ms += ms; }

void sim_set_telemetry(uint16_t batt_mv, uint8_t batt_pct, uint16_t vdd_mv,
                       uint16_t pa0_mv, uint16_t tv1_mv, uint16_t tv2_mv,
                       int16_t temp_c_x100)
{
    g_voltage_readings.batt_mv      = batt_mv;
    g_voltage_readings.batt_percent = batt_pct;
    g_voltage_readings.vdd_mv       = vdd_mv;
    g_voltage_readings.pa0_mv       = pa0_mv;
    g_voltage_readings.pa1_tv1_mv   = tv1_mv;
    g_voltage_readings.pa2_tv2_mv   = tv2_mv;
    g_voltage_readings.temp_c_x100  = temp_c_x100;
}

void sim_set_rtc(uint8_t year, uint8_t month, uint8_t day,
                 uint8_t hour, uint8_t min, uint8_t sec)
{
    s_rtc_year  = year;
    s_rtc_month = month;
    s_rtc_day   = day;
    s_rtc_hour  = hour;
    s_rtc_min   = min;
    s_rtc_sec   = sec;
}

void sim_set_lcd_id(uint8_t a0, uint8_t a1, uint8_t a2,
                    uint8_t b0, uint8_t b1, uint8_t b2)
{
    spi_rx_data_04[0] = a0; spi_rx_data_04[1] = a1; spi_rx_data_04[2] = a2;
    spi_rx_data_d3[0] = b0; spi_rx_data_d3[1] = b1; spi_rx_data_d3[2] = b2;
}

void sim_set_button_hold(bool pressed, uint32_t dur_ms)
{
    s_btn_pressed   = pressed;
    s_btn_press_dur = dur_ms;
    if (pressed) sim_gpioa.PID &= ~GPIO_PIN_7;
    else         sim_gpioa.PID |= GPIO_PIN_7;
}

void sim_set_board_state(bool charging, bool mic_high, bool swd_connected,
                         bool timeout_enabled, uint32_t sleep_remaining_sec)
{
    if (charging) sim_gpiob.PID &= ~GPIO_PIN_1; else sim_gpiob.PID |= GPIO_PIN_1;
    if (mic_high) sim_gpioa.PID |= GPIO_PIN_3;  else sim_gpioa.PID &= ~GPIO_PIN_3;
    s_swd_connected       = swd_connected;
    s_sleep_timeout_sec   = timeout_enabled ? 10U : 0U;
    s_sleep_remaining_sec = sleep_remaining_sec;
}

void sim_run_main_dashboard(int mode)
{
    s_main_sim_active   = true;
    s_main_sim_mode     = mode;
    s_main_step_count   = 0;
    s_stop_on_sleep     = (mode == 1);
    s_stop_on_delay_val = 0UL;
    mainran             = 1U;

    if (setjmp(s_main_jmp) == 0) {
        mainScreen();
    }

    s_main_sim_active   = false;
    s_stop_on_sleep     = false;
    s_stop_on_delay_val = 0UL;
    mainran             = 0U;
}

void sim_fft_set_samples(const int16_t *samples, uint16_t count)
{
    if (!samples) return;
    if (count > 256U) count = 256U;
    memcpy(s_fft_samples, samples, count * sizeof(int16_t));
}

void sim_srpc_push_rx(const uint8_t *data, uint32_t len)
{
    if (!data || s_dma_state[0].mem_addr == 0U || s_dma_state[0].bufsize == 0U) return;
    uint8_t *buf = (uint8_t *)s_dma_state[0].mem_addr;
    uint16_t sz  = s_dma_state[0].bufsize;
    for (uint32_t i = 0UL; i < len; i++) {
        buf[s_srpc_rx_write_pos % sz] = data[i];
        s_srpc_rx_write_pos = (uint16_t)((s_srpc_rx_write_pos + 1U) % sz);
    }
}

const char* sim_srpc_get_tx_log(void)
{
    return s_srpc_tx_log;
}

void sim_sboot_run_scenario(uint32_t baud, const uint8_t *rx_bytes, uint32_t rx_len,
                            uint32_t start_ticks_ms)
{
    s_ticks_ms         = start_ticks_ms;
    s_sboot_rx_ptr     = rx_bytes;
    s_sboot_rx_len     = rx_len;
    s_sboot_rx_pos     = 0UL;
    s_sboot_wait_polls = 0UL;
    s_sboot_sim_active = true;

    if (setjmp(s_sboot_jmp) == 0) {
        SerialBoot_Run(baud);
    }

    s_sboot_sim_active = false;
    s_sboot_rx_ptr     = NULL;
}
