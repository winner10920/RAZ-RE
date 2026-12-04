/**
 * @file serial_rpc.h
 * @brief DMA-backed USART1 (PA13 RX / PA14 TX) auto-scrolling terminal & '!' RPC engine
 *
 * Pin mapping (N32G031 AF4):
 *   PA13 = USART1_RX (shared with SWDIO / USB-C CC1)
 *   PA14 = USART1_TX (shared with SWCLK / USB-C CC2)
 *
 * DMA isolation:
 *   DMA_CH1 = USART1_RX (circular 256 B buffer, VERY_HIGH priority)
 *   DMA_CH2 = USART1_TX (normal 128 B buffer, MEDIUM priority)
 *   DMA_CH3/4/5 remain exclusively owned by SPI1 LCD & SPI2 Flash.
 *
 * Protocol:
 *   - Plain lines (no leading '!') print & auto-scroll directly on the 21x20 TFT terminal
 *   - Lines starting with '!' execute RPC commands:
 *       !PING                         -> OK PONG
 *       !CLR [hex565]                 -> Clear screen & reset terminal
 *       !COLOR fg565 [bg565]          -> Set terminal text/background RGB565 colors
 *       !TXT x y scale fg bg text...  -> Draw positioned string
 *       !RECT x y w h color565        -> Draw filled rectangle
 *       !IMG x y w h hex_addr         -> Stream RGB565 sprite from SPI2 Flash
 *       !BL duty                      -> Set backlight PWM (0..100)
 *       !PWM ch freq duty             -> Hook for MOSFET 1 (PA5) / 2 (PB8) PWM
 *       !STAT                         -> Reply with live BAT/VDD/TMP/MIC/CHRG/BTN telemetry
 *       !WAKE                         -> Reset sleep inactivity timer
 *       !SLEEP                        -> Request immediate sleep
 *       !SWD                          -> Release PA13/PA14 back to AF0 SWD for reflashing
 */

#ifndef __SERIAL_RPC_H__
#define __SERIAL_RPC_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Set to 1 to test hardware vertical scroll (0x33/0x37); 0 uses universal 21x20 text redraw */
#define SERIAL_RPC_USE_HW_SCROLL    0

/* Terminal geometry for 128x160 display with 5x8 font (6x8 cells) */
#define TERM_COLS                   21U
#define TERM_ROWS                   20U

/* DMA buffer sizes (~960 B total SRAM footprint across all buffers) */
#define SERIAL_RX_DMA_SIZE          256U
#define SERIAL_TX_DMA_SIZE          128U
#define SERIAL_LINE_MAX             96U

/**
 * @brief Start USART1 + DMA_CH1/CH2 on PA13/PA14 (AF4)
 * @param baudrate Baud rate (e.g. 115200)
 * @note Only call after your boot SWD safety delay so SWD remains accessible at power-on.
 */
void SerialRPC_Init(uint32_t baudrate);

/**
 * @brief Non-blocking boot guard helper: keeps PA13/PA14 in AF0 (SWD) for `swd_hold_ms`
 *        after boot (or indefinitely while an active debugger is attached or PA7 is held).
 *        Automatically switches to USART1 DMA once the window expires.
 * @param baudrate    Desired UART baud rate (e.g. 115200)
 * @param swd_hold_ms Milliseconds to keep SWD active at boot (e.g. 3000)
 * @return true once USART1 is active, false while still in SWD window
 */
bool SerialRPC_ServiceBootGuard(uint32_t baudrate, uint32_t swd_hold_ms);

/**
 * @brief Release PA13/PA14 back to AF0 (SWD) and stop USART1 DMA (for remote flashing)
 */
void SerialRPC_ReleaseToSWD(void);

/**
 * @brief Check whether USART1 RPC mode is currently active on PA13/PA14
 */
bool SerialRPC_IsActive(void);

/**
 * @brief Drain DMA_CH1 RX ring buffer, assemble lines, and print or execute '!' RPCs
 * Call frequently in your main loop.
 * @return true if any bytes were processed (caller can use this to reset sleep timer)
 */
bool SerialRPC_Poll(void);

/**
 * @brief Queue a NUL-terminated string for DMA TX on DMA_CH2
 */
void SerialRPC_SendString(const char *str);

/**
 * @brief Wait for any in-flight USART1 DMA TX transfer to finish clocking out
 */
void SerialRPC_WaitTxDone(void);

/**
 * @brief Terminal helpers (callable locally or via RPC)
 */
void SerialRPC_TermClear(uint16_t bg_color);
void SerialRPC_TermSetColors(uint16_t fg_color, uint16_t bg_color);
void SerialRPC_TermPrintLine(const char *line);

/**
 * @brief Optional hook called by `!PWM ch freq duty` (weak default returns false)
 * Implement this in your MOSFET PWM module to handle TIM8 (ch=1) & TIM1 (ch=2).
 */
bool SerialRPC_OnPwmCommand(uint8_t ch, uint32_t freq_hz, uint8_t duty_pct);

void SerialRPC_Suspend(void);
void SerialRPC_Resume(void);


#ifdef __cplusplus
}
#endif

#endif /* __SERIAL_RPC_H__ */
