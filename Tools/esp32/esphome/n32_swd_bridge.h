#pragma once

#include "esphome.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <cstring>
#include <cstdlib>

#define BITBANG_PORT 3335
#define RPC_PORT     3336
#define WEB_PORT     8080

// 1us delay = ~500kHz SWD (reliable over USB-C CC breakout cables).
// Once verified working, you can test setting this to 0 for faster 4MB SPI dumps.
#define SWD_DELAY_US 1

// ARM CoreSight DAP Register Encodings
#define SWD_DP_IDCODE_R    0xA5
#define SWD_DP_ABORT_W     0x81
#define SWD_DP_CTRL_STAT_R 0x8D
#define SWD_DP_CTRL_STAT_W 0xA9
#define SWD_DP_SELECT_W    0xB1
#define SWD_DP_RDBUFF_R    0xBD

#define SWD_AP_CSW_W       0xA3
#define SWD_AP_TAR_W       0x8B
#define SWD_AP_DRW_R       0x9F
#define SWD_AP_DRW_W       0xBB

// AHB-AP CSW Size & Auto-Increment Encodings (ARM ADIv5)
#define CSW_SIZE_8BIT      0x23000000UL // 8-bit, no auto-inc
#define CSW_SIZE_16BIT     0x23000001UL // 16-bit, no auto-inc
#define CSW_SIZE_32BIT     0x23000002UL // 32-bit, no auto-inc
#define CSW_SIZE_32BIT_INC 0x23000012UL // 32-bit, single auto-increment

// Cortex-M0 Core Debug Registers
#define CORTEX_M_DHCSR_ADDR     0xE000EDF0UL
#define CORTEX_M_DHCSR_HALT     0xA05F0003UL
#define CORTEX_M_DHCSR_RUN      0xA05F0001UL
#define CORTEX_M_DCRSR_ADDR     0xE000EDF4UL
#define CORTEX_M_DCRDR_ADDR     0xE000EDF8UL
#define CORTEX_M_AIRCR_ADDR     0xE000ED0CUL
#define CORTEX_M_AIRCR_SYSRESET 0x05FA0004UL

// N32G031K8 Flash Memory Controller (FMC) Registers
#define N32_FLASH_KEYR_ADDR     0x40022004UL
#define N32_FLASH_STS_ADDR      0x4002200CUL
#define N32_FLASH_CTRL_ADDR     0x40022010UL
#define N32_FLASH_ADDR_REG      0x40022014UL
#define N32_FLASH_OPT_ADDR      0x4002201CUL

#define N32_FLASH_KEY1          0x45670123UL
#define N32_FLASH_KEY2          0xCDEF89ABUL
#define N32_FLASH_STS_BUSY      (1UL << 0)
#define N32_FLASH_STS_CLEAR_ERR 0x00000034UL
#define N32_FLASH_CTRL_PG       (1UL << 0)
#define N32_FLASH_CTRL_PER      (1UL << 1)
#define N32_FLASH_CTRL_MER      (1UL << 2)
#define N32_FLASH_CTRL_START    (1UL << 6)
#define N32_FLASH_CTRL_LOCK     (1UL << 7)

// N32G031 RCC, GPIOA, GPIOB & IWDG Registers (Verified from EN_UM_N32G031)
#define N32_RCC_APB2PCLKEN_ADDR 0x40021018UL
#define N32_GPIOA_BASE          0x40010800UL
#define N32_GPIOB_BASE          0x40010C00UL
#define N32_GPIO_PMODE_OFF      0x00UL
#define N32_GPIO_POTYPE_OFF     0x04UL
#define N32_GPIO_PUPD_OFF       0x0CUL
#define N32_GPIO_PID_OFF        0x10UL
#define N32_GPIO_POD_OFF        0x14UL
#define N32_GPIO_PBSC_OFF       0x18UL
#define N32_GPIO_PBC_OFF        0x28UL

#define N32_IWDG_KEY_ADDR       0x40003000UL
#define N32_IWDG_PREDIV_ADDR    0x40003004UL
#define N32_IWDG_RELV_ADDR      0x40003008UL
#define N32_IWDG_STS_ADDR       0x4000300CUL

// RAZ Vape Helper Firmware SRAM Addresses
#define RAZ_DATA_BUFFER_ADDR    0x20000015UL
#define RAZ_CONTINUE_FLAG_ADDR  0x20001018UL
#define RAZ_LEVEL_BUFFER_ADDR   0x20001071UL
#define RAZ_LVL_RESET_FLAG_ADDR 0x2000107CUL
#define RAZ_MAINRAN_ADDR        0x20001081UL
#define RAZ_PAGE_ADDR           0x20001084UL
#define RAZ_STATUS_REG_ADDR     0x2000116CUL
#define RAZ_WRITE_FLAG_ADDR     0x20001170UL

// SRAM-Resident SPI Loader Memory Map (fits cleanly inside N32G031 8KB SRAM)
#define SRAM_LOADER_CODE_ADDR   0x20000000UL
#define SRAM_LOADER_MB_ADDR     0x20000400UL
#define SRAM_LOADER_TX1_ADDR    0x20000428UL
#define SRAM_LOADER_BUF_ADDR    0x20000800UL // 4096 bytes (0x20000800 - 0x200017FF)
#define SRAM_LOADER_STACK_TOP   0x20001FFCUL

namespace n32_swd {

static gpio_num_t pin_swclk = GPIO_NUM_6;
static gpio_num_t pin_swdio = GPIO_NUM_7;
static gpio_num_t pin_nrst  = GPIO_NUM_4;

static volatile bool remote_debugger_active = false;
static volatile bool fast_mode = false; // false = Slow (~500kHz, 1us), true = Fast (~1.7MHz, 0us)
static volatile bool keep_wdt_fed           = false;
static uint32_t cached_dpidr = 0;
static uint32_t current_csw  = 0;

static bool     spi_loader_running = false;
static bool     spi_pins_swapped   = false;
static uint32_t cached_jedec_id    = 0;
static uint32_t cached_spi_size    = 4194304UL;

static SemaphoreHandle_t swd_mutex = nullptr;

struct SwdLock {
  bool locked = false;
  SwdLock() {
    if (swd_mutex != nullptr) {
      locked = (xSemaphoreTakeRecursive(swd_mutex, pdMS_TO_TICKS(5000)) == pdTRUE);
    }
  }
  ~SwdLock() {
    if (locked && swd_mutex != nullptr) {
      xSemaphoreGiveRecursive(swd_mutex);
    }
  }
};

// --- 156-Byte ARMv6-M Thumb-1 SRAM SPI Mode-0 Loader ---
static const uint16_t SPI_SRAM_LOADER[78] = {
  0x4C23, 0x6A65, 0x4823, 0x4924, 0x6001, 0x6820, 0x2800, 0xD0F9,
  0x6A65, 0x6960, 0x62A8, 0x1C26, 0x3628, 0x6867, 0x2F00, 0xD005,
  0x7830, 0x3601, 0xF000, 0xF81C, 0x3F01, 0xE7F7, 0x6926, 0x68A7,
  0x2F00, 0xD005, 0x7830, 0x3601, 0xF000, 0xF812, 0x3F01, 0xE7F7,
  0x6926, 0x68E7, 0x2F00, 0xD006, 0x20FF, 0xF000, 0xF809, 0x7030,
  0x3601, 0x3F01, 0xE7F6, 0x6960, 0x61A8, 0x2000, 0x6020, 0xE7D1,
  0xB5C0, 0x0600, 0x2100, 0x2208, 0x6A26, 0x69A7, 0x69E3, 0x0040,
  0xD301, 0x61AB, 0xE000, 0x62AB, 0x61AF, 0x0049, 0x692B, 0x4233,
  0xD000, 0x3101, 0x62AF, 0x3A01, 0xD1F0, 0x1C08, 0xBDC0, 0x46C0,
  0x0400, 0x2000, // 0x20000400 (mailbox base)
  0x3000, 0x4000, // 0x40003000 (IWDG_KEY)
  0xAAAA, 0x0000  // 0x0000AAAA (IWDG reload key)
};

// --- Low-Level SWD Bit-Banging ---

inline void swd_delay() {
  if (!fast_mode) {
    esp_rom_delay_us(1);                                                                                    }                                                                                                       }                                                                                                                                                                                                                   inline void swd_pins_init() {                                                                               gpio_reset_pin(pin_swclk);                                                                                gpio_set_direction(pin_swclk, GPIO_MODE_OUTPUT);                                                          gpio_set_level(pin_swclk, 0);                                                                                                                                                                                       gpio_reset_pin(pin_swdio);                                                                                gpio_set_direction(pin_swdio, GPIO_MODE_OUTPUT);                                                          gpio_set_level(pin_swdio, 1);                                                                                                                                                                                       if (pin_nrst != GPIO_NUM_NC && (int)pin_nrst >= 0) {                                                        gpio_reset_pin(pin_nrst);                                                                                 gpio_set_direction(pin_nrst, GPIO_MODE_OUTPUT);                                                           gpio_set_level(pin_nrst, 1);                                                                            }                                                                                                       }                                                                                                                                                                                                                   inline void swd_write_bit(uint8_t bit) {                                                                    gpio_set_level(pin_swdio, bit & 1);                                                                       gpio_set_level(pin_swclk, 0);                                                                             swd_delay();                                                                                              gpio_set_level(pin_swclk, 1);                                                                             swd_delay();                                                                                            }                                                                                                                                                                                                                   inline uint8_t swd_read_bit() {                                                                             gpio_set_level(pin_swclk, 0);                                                                             swd_delay();                                                                                              uint8_t bit = gpio_get_level(pin_swdio);                                                                  gpio_set_level(pin_swclk, 1);                                                                             swd_delay();                                                                                              return bit;                                                                                             }                                                                                                                                                                                                                   inline void swd_clock_cycles(int count) {                                                                   for (int i = 0; i < count; i++) {                                                                           gpio_set_level(pin_swclk, 0);                                                                             swd_delay();                                                                                              gpio_set_level(pin_swclk, 1);                                                                             swd_delay();                                                                                            }                                                                                                       }                                                                                                                                                                                                                   inline void swd_line_reset() {                                                                              gpio_set_direction(pin_swdio, GPIO_MODE_OUTPUT);                                                          gpio_set_level(pin_swdio, 1);                                                                             swd_clock_cycles(56);                                                                                                                                                                                               uint16_t seq = 0xE79E;                                                                                    for (int i = 0; i < 16; i++) {                                                                              swd_write_bit((seq >> i) & 1);                                                                          }                                                                                                                                                                                                                   gpio_set_level(pin_swdio, 1);                                                                             swd_clock_cycles(56);                                                                                     gpio_set_level(pin_swdio, 0);                                                                             swd_clock_cycles(8);                                                                                      current_csw = 0;                                                                                        }                                                                                                                                                                                                                   // Non-recursive DP->ABORT sticky error clear (prevents STICKYERR from poisoning the bus)                 inline void swd_clear_sticky_errors() {                                                                     uint32_t abort_val = 0x0000001EUL;                                                                        gpio_set_direction(pin_swdio, GPIO_MODE_OUTPUT);
  for (int i = 0; i < 8; i++) {
    swd_write_bit((SWD_DP_ABORT_W >> i) & 1);
  }
  gpio_set_direction(pin_swdio, GPIO_MODE_INPUT);
  gpio_set_pull_mode(pin_swdio, GPIO_PULLUP_ONLY);
  swd_clock_cycles(1);

  uint8_t ack = swd_read_bit() | (swd_read_bit() << 1) | (swd_read_bit() << 2);
  swd_clock_cycles(1);
  gpio_set_direction(pin_swdio, GPIO_MODE_OUTPUT);

  if (ack == 0x01) {
    uint8_t parity = 0;
    for (int i = 0; i < 32; i++) {
      uint8_t b = (abort_val >> i) & 1;
      swd_write_bit(b);
      parity ^= b;
    }
    swd_write_bit(parity);
  }
  gpio_set_level(pin_swdio, 0);
  swd_clock_cycles(8);
}

inline uint8_t swd_transfer(uint8_t req_byte, uint32_t *data) {
  bool is_read = (req_byte >> 2) & 1;

  for (int retries = 0; retries < 10; retries++) {
    gpio_set_direction(pin_swdio, GPIO_MODE_OUTPUT);

    for (int i = 0; i < 8; i++) {
      swd_write_bit((req_byte >> i) & 1);
    }

    gpio_set_direction(pin_swdio, GPIO_MODE_INPUT);
    gpio_set_pull_mode(pin_swdio, GPIO_PULLUP_ONLY);
    swd_clock_cycles(1);

    uint8_t ack = 0;
    ack |= (swd_read_bit() << 0);
    ack |= (swd_read_bit() << 1);
    ack |= (swd_read_bit() << 2);

    if (ack == 0x01) {
      if (is_read) {
        uint32_t val = 0;
        uint8_t parity = 0;
        for (int i = 0; i < 32; i++) {
          uint8_t b = swd_read_bit();
          val |= ((uint32_t)b << i);
          parity ^= b;
        }
        uint8_t rx_parity = swd_read_bit();
        swd_clock_cycles(1);
        gpio_set_direction(pin_swdio, GPIO_MODE_OUTPUT);
        gpio_set_level(pin_swdio, 0);
        swd_clock_cycles(4);

        if (parity != rx_parity) return 0xFF;
        if (data) *data = val;
        return ack;
      } else {
        swd_clock_cycles(1);
        gpio_set_direction(pin_swdio, GPIO_MODE_OUTPUT);

        uint32_t val = data ? *data : 0;
        uint8_t parity = 0;
        for (int i = 0; i < 32; i++) {
          uint8_t b = (val >> i) & 1;
          swd_write_bit(b);
          parity ^= b;
        }
        swd_write_bit(parity);
        gpio_set_level(pin_swdio, 0);
        swd_clock_cycles(4);
        return ack;
      }
    }

    swd_clock_cycles(1);
    gpio_set_direction(pin_swdio, GPIO_MODE_OUTPUT);
    gpio_set_level(pin_swdio, 0);
    swd_clock_cycles(8);

    if (ack == 0x02) { // WAIT
      esp_rom_delay_us(25);
      continue;
    }
    if (ack == 0x04 && req_byte != SWD_DP_ABORT_W) { // FAULT: clear sticky flags so bus recovers
      swd_clear_sticky_errors();
      current_csw = 0;
    }
    return ack;
  }
  return 0xFF;
}

inline bool swd_set_csw(uint32_t csw_val) {
  if (current_csw == csw_val) return true;
  if (swd_transfer(SWD_AP_CSW_W, &csw_val) != 0x01) {
    current_csw = 0;
    return false;
  }
  current_csw = csw_val;
  return true;
}

inline bool swd_connect_and_init_dap() {
  SwdLock lock;
  swd_line_reset();
  uint32_t dpidr = 0;
  if (swd_transfer(SWD_DP_IDCODE_R, &dpidr) != 0x01) {
    cached_dpidr = 0;
    return false;
  }
  cached_dpidr = dpidr;

  uint32_t abort_val = 0x0000001EUL;
  swd_transfer(SWD_DP_ABORT_W, &abort_val);

  uint32_t select_val = 0x00000000UL;
  swd_transfer(SWD_DP_SELECT_W, &select_val);

  uint32_t ctrl_val = 0x50000000UL;
  if (swd_transfer(SWD_DP_CTRL_STAT_W, &ctrl_val) != 0x01) return false;

  // Wait briefly for CDBGPWRUPACK & CSYSPWRUPACK
  for (int i = 0; i < 20; i++) {
    uint32_t stat = 0;
    if (swd_transfer(SWD_DP_CTRL_STAT_R, &stat) == 0x01 && (stat & 0xA0000000UL) == 0xA0000000UL) {
      break;
    }
    esp_rom_delay_us(100);
  }

  return swd_set_csw(CSW_SIZE_32BIT);
}

// --- Memory Read/Write Primitives ---

inline bool swd_read_mem32(uint32_t address, uint32_t *out_val, bool reinit = true) {
  SwdLock lock;
  if (reinit && !swd_connect_and_init_dap()) return false;
  if (!swd_set_csw(CSW_SIZE_32BIT)) return false;
  if (swd_transfer(SWD_AP_TAR_W, &address) != 0x01) return false;
  uint32_t dummy = 0;
  if (swd_transfer(SWD_AP_DRW_R, &dummy) != 0x01) return false;
  return (swd_transfer(SWD_DP_RDBUFF_R, out_val) == 0x01);
}

inline bool swd_write_mem32(uint32_t address, uint32_t value, bool reinit = true) {
  SwdLock lock;
  if (reinit && !swd_connect_and_init_dap()) return false;
  if (!swd_set_csw(CSW_SIZE_32BIT)) return false;
  if (swd_transfer(SWD_AP_TAR_W, &address) != 0x01) return false;
  if (swd_transfer(SWD_AP_DRW_W, &value) != 0x01) return false;
  uint32_t dummy = 0;
  return (swd_transfer(SWD_DP_RDBUFF_R, &dummy) == 0x01);
}

inline bool swd_read_mem8(uint32_t address, uint8_t *out_val, bool reinit = true) {
  SwdLock lock;
  if (reinit && !swd_connect_and_init_dap()) return false;
  if (!swd_set_csw(CSW_SIZE_8BIT)) return false;
  if (swd_transfer(SWD_AP_TAR_W, &address) != 0x01) return false;
  uint32_t raw = 0;
  if (swd_transfer(SWD_AP_DRW_R, &raw) != 0x01) return false;
  if (swd_transfer(SWD_DP_RDBUFF_R, &raw) != 0x01) return false;
  *out_val = (uint8_t)((raw >> ((address & 0x03) * 8)) & 0xFF);
  return true;
}

inline bool swd_write_mem8(uint32_t address, uint8_t value, bool reinit = true) {
  SwdLock lock;
  if (reinit && !swd_connect_and_init_dap()) return false;
  if (!swd_set_csw(CSW_SIZE_8BIT)) return false;
  if (swd_transfer(SWD_AP_TAR_W, &address) != 0x01) return false;
  uint32_t lane_val = (uint32_t)value * 0x01010101UL;
  if (swd_transfer(SWD_AP_DRW_W, &lane_val) != 0x01) return false;
  uint32_t dummy = 0;
  return (swd_transfer(SWD_DP_RDBUFF_R, &dummy) == 0x01);
}

inline bool swd_read_block(uint32_t addr, uint8_t *buf, uint32_t len, bool reinit = true) {
  SwdLock lock;
  if (reinit && !swd_connect_and_init_dap()) return false;

  uint32_t offset = 0;
  while (offset < len && ((addr + offset) & 3) != 0) {
    if (!swd_read_mem8(addr + offset, &buf[offset], false)) return false;
    offset++;
  }

  if (offset + 4 <= len) {
    if (!swd_set_csw(CSW_SIZE_32BIT_INC)) return false;
    while (offset + 4 <= len) {
      uint32_t cur_addr = addr + offset;
      if (swd_transfer(SWD_AP_TAR_W, &cur_addr) != 0x01) return false;

      uint32_t rem_in_page = 0x400 - (cur_addr & 0x3FF);
      uint32_t rem_total   = (len - offset) & ~3UL;
      uint32_t chunk_bytes = (rem_total < rem_in_page) ? rem_total : rem_in_page;
      uint32_t words       = chunk_bytes / 4;

      uint32_t val = 0;
      if (swd_transfer(SWD_AP_DRW_R, &val) != 0x01) return false;

      for (uint32_t w = 0; w < words - 1; w++) {
        if (swd_transfer(SWD_AP_DRW_R, &val) != 0x01) return false;
        memcpy(&buf[offset], &val, 4);
        offset += 4;
      }
      if (swd_transfer(SWD_DP_RDBUFF_R, &val) != 0x01) return false;
      memcpy(&buf[offset], &val, 4);
      offset += 4;
    }
  }

  while (offset < len) {
    if (!swd_read_mem8(addr + offset, &buf[offset], false)) return false;
    offset++;
  }
  return true;
}

inline bool swd_write_block(uint32_t addr, const uint8_t *buf, uint32_t len, bool reinit = true) {
  SwdLock lock;
  if (reinit && !swd_connect_and_init_dap()) return false;

  uint32_t offset = 0;
  while (offset < len && ((addr + offset) & 3) != 0) {
    if (!swd_write_mem8(addr + offset, buf[offset], false)) return false;
    offset++;
  }

  if (offset + 4 <= len) {
    if (!swd_set_csw(CSW_SIZE_32BIT_INC)) return false;
    while (offset + 4 <= len) {
      uint32_t cur_addr = addr + offset;
      if (swd_transfer(SWD_AP_TAR_W, &cur_addr) != 0x01) return false;

      uint32_t rem_in_page = 0x400 - (cur_addr & 0x3FF);
      uint32_t rem_total   = (len - offset) & ~3UL;
      uint32_t chunk_bytes = (rem_total < rem_in_page) ? rem_total : rem_in_page;
      uint32_t words       = chunk_bytes / 4;

      for (uint32_t w = 0; w < words; w++) {
        uint32_t val = 0;
        memcpy(&val, &buf[offset], 4);
        if (swd_transfer(SWD_AP_DRW_W, &val) != 0x01) return false;
        offset += 4;
      }
      uint32_t dummy = 0;
      if (swd_transfer(SWD_DP_RDBUFF_R, &dummy) != 0x01) return false;
    }
  }

  while (offset < len) {
    if (!swd_write_mem8(addr + offset, buf[offset], false)) return false;
    offset++;
  }
  return true;
}

// --- Core Control (Halt, Go, Reset, Core Register Write) ---

inline bool swd_halt_core() {
  SwdLock lock;
  if (!swd_write_mem32(CORTEX_M_DHCSR_ADDR, CORTEX_M_DHCSR_HALT, true)) return false;
  for (int i = 0; i < 50; i++) {
    uint32_t dhcsr = 0;
    if (swd_read_mem32(CORTEX_M_DHCSR_ADDR, &dhcsr, false) && (dhcsr & (1UL << 17))) {
      return true;
    }
    esp_rom_delay_us(500);
  }
  return true;
}

inline bool swd_run_core() {
  SwdLock lock;
  keep_wdt_fed = false;
  return swd_write_mem32(CORTEX_M_DHCSR_ADDR, CORTEX_M_DHCSR_RUN, true);
}

inline bool swd_write_core_reg(uint8_t reg_idx, uint32_t val) {
  SwdLock lock;
  if (!swd_write_mem32(CORTEX_M_DCRDR_ADDR, val, false)) return false;
  if (!swd_write_mem32(CORTEX_M_DCRSR_ADDR, 0x00010000UL | (reg_idx & 0x1F), false)) return false;
  for (int i = 0; i < 50; i++) {
    uint32_t dhcsr = 0;
    if (swd_read_mem32(CORTEX_M_DHCSR_ADDR, &dhcsr, false) && (dhcsr & (1UL << 16))) {
      return true;
    }
    esp_rom_delay_us(100);
  }
  return false;
}

inline bool swd_reset_target() {
  SwdLock lock;
  spi_loader_running = false;
  keep_wdt_fed       = false;
  if (pin_nrst != GPIO_NUM_NC && (int)pin_nrst >= 0) {
    gpio_set_level(pin_nrst, 0);
    esp_rom_delay_us(10000);
    gpio_set_level(pin_nrst, 1);
    esp_rom_delay_us(5000);
  }
  return swd_write_mem32(CORTEX_M_AIRCR_ADDR, CORTEX_M_AIRCR_SYSRESET, true);
}

// --- N32G031 Watchdog Stretch & Continuous Feeder ---

inline void n32_feed_watchdog() {
  SwdLock lock;
  swd_write_mem32(N32_IWDG_KEY_ADDR, 0x0000AAAAUL, false);
}

// Halt CPU + stretch IWDG to max (~35s on 30kHz LSI) + feed counter
inline bool n32_disarm_and_stretch_watchdog(bool enable_bg_feeder = false) {
  SwdLock lock;
  if (!swd_halt_core()) return false;

  // Immediate feed before touching prescaler/reload
  swd_write_mem32(N32_IWDG_KEY_ADDR, 0x0000AAAAUL, false);

  // Unlock IWDG and wait for PVU (bit 0) to clear, then set max prescaler (/256 = 6)
  swd_write_mem32(N32_IWDG_KEY_ADDR, 0x00005555UL, false);
  for (int i = 0; i < 40; i++) {
    uint32_t sts = 0;
    if (swd_read_mem32(N32_IWDG_STS_ADDR, &sts, false) && (sts & 0x01) == 0) break;
    esp_rom_delay_us(200);
  }
  swd_write_mem32(N32_IWDG_PREDIV_ADDR, 0x00000006UL, false);

  // Unlock IWDG and wait for CRVU (bit 1) to clear, then set max reload (0x0FFF)
  swd_write_mem32(N32_IWDG_KEY_ADDR, 0x00005555UL, false);
  for (int i = 0; i < 40; i++) {
    uint32_t sts = 0;
    if (swd_read_mem32(N32_IWDG_STS_ADDR, &sts, false) && (sts & 0x02) == 0) break;
    esp_rom_delay_us(200);
  }
  swd_write_mem32(N32_IWDG_RELV_ADDR, 0x00000FFFUL, false);

  // Wait for registers to synchronize, then reload counter with new 35s value
  for (int i = 0; i < 40; i++) {
    uint32_t sts = 0;
    if (swd_read_mem32(N32_IWDG_STS_ADDR, &sts, false) && (sts & 0x03) == 0) break;
    esp_rom_delay_us(200);
  }
  swd_write_mem32(N32_IWDG_KEY_ADDR, 0x0000AAAAUL, false);

  if (enable_bg_feeder) {
    keep_wdt_fed = true;
  }
  return true;
}

// Background task: feeds IWDG every 1.5s while CPU is held halted
inline void wdt_keepalive_task(void *pvParameters) {
  while (true) {
    vTaskDelay(pdMS_TO_TICKS(1500));
    if (keep_wdt_fed && !remote_debugger_active) {
      SwdLock lock;
      if (swd_connect_and_init_dap()) {
        swd_write_mem32(N32_IWDG_KEY_ADDR, 0x0000AAAAUL, false);
      }
    }
  }
}

// --- SRAM-Resident External 4MB SPI Flash Driver (Zero Internal Flash Modification) ---

inline bool spi_config_gpio_pins(bool swap_miso_mosi) {
  SwdLock lock;
  // 1. Enable GPIOA (bit 2) and GPIOB (bit 3) clocks on APB2
  uint32_t apb2 = 0;
  if (!swd_read_mem32(N32_RCC_APB2PCLKEN_ADDR, &apb2, false)) return false;                                 if (!swd_write_mem32(N32_RCC_APB2PCLKEN_ADDR, apb2 | 0x0000000CUL, false)) return false;

  // 2. Configure PB4 (LCD_FLASH_PWR_EN) = Output PP, LOW (Power ON SPI Flash)
  uint32_t pb_mode = 0, pb_otype = 0;
  if (!swd_read_mem32(N32_GPIOB_BASE + N32_GPIO_PMODE_OFF,  &pb_mode,  false)) return false;
  if (!swd_read_mem32(N32_GPIOB_BASE + N32_GPIO_POTYPE_OFF, &pb_otype, false)) return false;
  pb_mode  = (pb_mode  & ~0x00000300UL) | 0x00000100UL;
  pb_otype = (pb_otype & ~0x00000010UL);
  if (!swd_write_mem32(N32_GPIOB_BASE + N32_GPIO_PMODE_OFF,  pb_mode,  false)) return false;
  if (!swd_write_mem32(N32_GPIOB_BASE + N32_GPIO_POTYPE_OFF, pb_otype, false)) return false;
  if (!swd_write_mem32(N32_GPIOB_BASE + N32_GPIO_PBC_OFF,    (1UL << 4), false)) return false;

  // 3. Configure PA8(CS), PA9(SCLK), PA10(MISO), PA11(MOSI), PA12(LV_CUTOFF_EN)
  //    Preserve bits [29:26] so PA13 (SWDIO) & PA14 (SWCLK) stay untouched!
  uint32_t pa_mode = 0, pa_otype = 0, pa_pupd = 0;
  if (!swd_read_mem32(N32_GPIOA_BASE + N32_GPIO_PMODE_OFF,  &pa_mode,  false)) return false;
  if (!swd_read_mem32(N32_GPIOA_BASE + N32_GPIO_POTYPE_OFF, &pa_otype, false)) return false;
  if (!swd_read_mem32(N32_GPIOA_BASE + N32_GPIO_PUPD_OFF,   &pa_pupd,  false)) return false;

  pa_mode &= ~0x03FF0000UL;
  pa_pupd &= ~0x00F00000UL;
  if (!swap_miso_mosi) {
    // Standard XD011: PA8=CS(OUT), PA9=SCLK(OUT), PA10=MISO(IN PU), PA11=MOSI(OUT), PA12=LV_EN(OUT)
    pa_mode |= 0x01450000UL;
    pa_pupd |= 0x00100000UL;
    pa_otype &= ~0x00001B00UL;
  } else {
    // Swapped fallback: PA10=MOSI(OUT), PA11=MISO(IN PU)
    pa_mode |= 0x01150000UL;
    pa_pupd |= 0x00400000UL;
    pa_otype &= ~0x00001700UL;                                                                              }
                                                                                                            if (!swd_write_mem32(N32_GPIOA_BASE + N32_GPIO_PMODE_OFF,  pa_mode,  false)) return false;
  if (!swd_write_mem32(N32_GPIOA_BASE + N32_GPIO_POTYPE_OFF, pa_otype, false)) return false;
  if (!swd_write_mem32(N32_GPIOA_BASE + N32_GPIO_PUPD_OFF,   pa_pupd,  false)) return false;

  uint32_t mosi_bit = swap_miso_mosi ? (1UL << 10) : (1UL << 11);
  if (!swd_write_mem32(N32_GPIOA_BASE + N32_GPIO_PBSC_OFF, (1UL << 8) | (1UL << 12), false)) return false;
  if (!swd_write_mem32(N32_GPIOA_BASE + N32_GPIO_PBC_OFF,  (1UL << 9) | mosi_bit,    false)) return false;

  uint32_t miso_bit = swap_miso_mosi ? (1UL << 11) : (1UL << 10);
  uint32_t pin_cfg[5] = { (1UL << 8), (1UL << 9), mosi_bit, miso_bit, N32_GPIOA_BASE };
  return swd_write_block(SRAM_LOADER_MB_ADDR + 0x14, reinterpret_cast<const uint8_t *>(pin_cfg), sizeof(pin_cfg), false);                                                                                           }

inline bool spi_loader_xfer(const uint8_t *tx1, uint32_t tx1_len,
                            uint32_t tx2_len, uint32_t rx_len,
                            uint32_t data_ptr = SRAM_LOADER_BUF_ADDR,
                            uint32_t timeout_ms = 2000) {
  SwdLock lock;
  if (!spi_loader_running || tx1_len > 16) return false;

  if (tx1_len > 0 && tx1 != nullptr) {
    if (!swd_write_block(SRAM_LOADER_TX1_ADDR, tx1, tx1_len, false)) return false;
  }

  uint32_t mb_params[4] = { tx1_len, tx2_len, rx_len, data_ptr };
  if (!swd_write_block(SRAM_LOADER_MB_ADDR + 0x04, reinterpret_cast<const uint8_t *>(mb_params), sizeof(mb_params), false)) {
    return false;
  }

  if (!swd_write_mem32(SRAM_LOADER_MB_ADDR, 1UL, false)) return false;

  uint32_t loops = timeout_ms * 5;
  for (uint32_t i = 0; i < loops; i++) {
    uint32_t cmd = 1;
    if (!swd_read_mem32(SRAM_LOADER_MB_ADDR, &cmd, false)) return false;
    if (cmd == 0) return true;
    esp_rom_delay_us(200);
  }
  return false;
}

inline bool spi_flash_read_jedec(uint32_t *out_id) {
  uint8_t wake_cmd = 0xAB;
  if (!spi_loader_xfer(&wake_cmd, 1, 0, 0)) return false;
  vTaskDelay(pdMS_TO_TICKS(2));

  uint8_t id_cmd = 0x9F;
  if (!spi_loader_xfer(&id_cmd, 1, 0, 3, SRAM_LOADER_BUF_ADDR)) return false;

  uint8_t id_bytes[4] = {0};
  if (!swd_read_block(SRAM_LOADER_BUF_ADDR, id_bytes, 4, false)) return false;
  *out_id = ((uint32_t)id_bytes[0] << 16) | ((uint32_t)id_bytes[1] << 8) | id_bytes[2];
  return true;
}

inline bool spi_loader_boot(uint32_t *out_jedec = nullptr, uint32_t *out_size = nullptr) {
  SwdLock lock;
  keep_wdt_fed = false;
  if (!n32_disarm_and_stretch_watchdog(false)) return false;

  // 1. Zero mailbox header and upload 156-byte Thumb-1 loader into 0x20000000
  uint32_t zero_mb[5] = { 0, 0, 0, 0, SRAM_LOADER_BUF_ADDR };
  if (!swd_write_block(SRAM_LOADER_MB_ADDR, reinterpret_cast<const uint8_t *>(zero_mb), sizeof(zero_mb), false)) return false;
  if (!swd_write_block(SRAM_LOADER_CODE_ADDR, reinterpret_cast<const uint8_t *>(SPI_SRAM_LOADER), sizeof(SPI_SRAM_LOADER), false)) return false;

  // 2. Configure GPIOA/GPIOB & power on SPI Flash rail (PB4 LOW, PA12 HIGH)
  if (!spi_config_gpio_pins(false)) return false;
  vTaskDelay(pdMS_TO_TICKS(15));

  // 3. Redirect Cortex-M0 registers to SRAM loader (interrupts masked, Thread mode)
  if (!swd_write_core_reg(20, 0x00000001UL)) return false; // PRIMASK=1, CONTROL=0
  if (!swd_write_core_reg(13, SRAM_LOADER_STACK_TOP)) return false;
  if (!swd_write_core_reg(17, SRAM_LOADER_STACK_TOP)) return false;
  if (!swd_write_core_reg(15, SRAM_LOADER_CODE_ADDR)) return false;
  if (!swd_write_core_reg(16, 0x01000000UL)) return false;

  // 4. Resume CPU running out of SRAM (the loader continuously feeds IWDG in its idle loop)
  if (!swd_write_mem32(CORTEX_M_DHCSR_ADDR, CORTEX_M_DHCSR_RUN, false)) return false;
  spi_loader_running = true;
  spi_pins_swapped   = false;

  // 5. Probe JEDEC ID; if invalid, auto-swap PA10/PA11 and retry
  uint32_t jedec = 0;
  if (!spi_flash_read_jedec(&jedec)) {
    spi_loader_running = false;
    return false;
  }

  if (jedec == 0x000000UL || jedec == 0xFFFFFFUL) {
    ESP_LOGW("swd", "JEDEC=0x%06lX on PA10=MISO/PA11=MOSI; retrying swapped...", (unsigned long)jedec);
    if (spi_config_gpio_pins(true)) {
      spi_pins_swapped = true;
      spi_flash_read_jedec(&jedec);
    }
  }

  cached_jedec_id = jedec;
  uint8_t cap_code = jedec & 0xFF;
  if (cap_code >= 0x11 && cap_code <= 0x19) {
    cached_spi_size = (1UL << cap_code); // 0x14=1MB, 0x16=4MB (0xC46016, 0x856016), 0x17=8MB, 0x18=16MB
  } else {
    cached_spi_size = 4194304UL;
  }

  if (out_jedec) *out_jedec = cached_jedec_id;
  if (out_size)  *out_size  = cached_spi_size;
  ESP_LOGI("swd", "SRAM SPI Loader Active! JEDEC=0x%06lX, Size=%lu bytes, Swapped=%d",
           (unsigned long)cached_jedec_id, (unsigned long)cached_spi_size, (int)spi_pins_swapped);
  return (jedec != 0x000000UL && jedec != 0xFFFFFFUL);
}

inline bool spi_flash_wait_wip(uint32_t timeout_ms = 2000) {
  uint8_t rdsr_cmd = 0x05;
  for (uint32_t i = 0; i < timeout_ms; i++) {
    if (!spi_loader_xfer(&rdsr_cmd, 1, 0, 1, SRAM_LOADER_BUF_ADDR)) return false;
    uint8_t sr = 0xFF;
    if (!swd_read_mem8(SRAM_LOADER_BUF_ADDR, &sr, false)) return false;
    if ((sr & 0x01) == 0) return true;
    vTaskDelay(pdMS_TO_TICKS(1));
  }
  return false;
}

inline bool spi_flash_write_enable() {
  uint8_t wren_cmd = 0x06;
  return spi_loader_xfer(&wren_cmd, 1, 0, 0);
}

inline bool spi_flash_read_sector(uint32_t spi_addr, uint8_t *out_buf, uint32_t len) {
  SwdLock lock;
  if (!spi_loader_running || len > 4096) return false;
  uint8_t cmd[4] = {
    0x03,
    (uint8_t)((spi_addr >> 16) & 0xFF),
    (uint8_t)((spi_addr >>  8) & 0xFF),
    (uint8_t)( spi_addr        & 0xFF)
  };
  if (!spi_loader_xfer(cmd, 4, 0, len, SRAM_LOADER_BUF_ADDR)) return false;
  return swd_read_block(SRAM_LOADER_BUF_ADDR, out_buf, len, false);
}

inline bool spi_flash_write_sector(uint32_t spi_addr, const uint8_t *data, uint32_t len) {
  SwdLock lock;
  if (!spi_loader_running || len == 0 || len > 4096) return false;

  if (!swd_write_block(SRAM_LOADER_BUF_ADDR, data, len, false)) return false;

  if (!spi_flash_write_enable()) return false;
  uint8_t erase_cmd[4] = {
    0x20,
    (uint8_t)((spi_addr >> 16) & 0xFF),
    (uint8_t)((spi_addr >>  8) & 0xFF),
    (uint8_t)( spi_addr        & 0xFF)
  };
  if (!spi_loader_xfer(erase_cmd, 4, 0, 0)) return false;
  if (!spi_flash_wait_wip(1000)) return false;

  for (uint32_t off = 0; off < len; off += 256) {
    uint32_t plen = (len - off >= 256) ? 256 : (len - off);
    bool all_ff = true;
    for (uint32_t j = 0; j < plen; j++) {
      if (data[off + j] != 0xFF) { all_ff = false; break; }
    }
    if (all_ff) continue;

    if (!spi_flash_write_enable()) return false;
    uint32_t p_addr = spi_addr + off;
    uint8_t prog_cmd[4] = {
      0x02,
      (uint8_t)((p_addr >> 16) & 0xFF),
      (uint8_t)((p_addr >>  8) & 0xFF),
      (uint8_t)( p_addr        & 0xFF)
    };
    if (!spi_loader_xfer(prog_cmd, 4, plen, 0, SRAM_LOADER_BUF_ADDR + off)) return false;
    if (!spi_flash_wait_wip(200)) return false;
  }
  return true;
}

// --- N32G031K8 Internal Flash Memory Controller (FMC) Operations ---

inline bool n32_wait_flash_ready(uint32_t timeout_ms = 2000) {
  uint32_t loops = timeout_ms * 10;
  for (uint32_t i = 0; i < loops; i++) {
    uint32_t sts = 0;
    if (!swd_read_mem32(N32_FLASH_STS_ADDR, &sts, false)) return false;
    if ((sts & N32_FLASH_STS_BUSY) == 0) return true;
    esp_rom_delay_us(100);
  }
  return false;
}

inline bool n32_unlock_flash(uint32_t *out_ctrl = nullptr) {
  SwdLock lock;
  if (!swd_connect_and_init_dap()) return false;
  if (!swd_write_mem32(N32_FLASH_KEYR_ADDR, N32_FLASH_KEY1, false)) return false;
  if (!swd_write_mem32(N32_FLASH_KEYR_ADDR, N32_FLASH_KEY2, false)) return false;
  swd_write_mem32(N32_FLASH_STS_ADDR, N32_FLASH_STS_CLEAR_ERR, false);

  uint32_t ctrl = 0;
  if (!swd_read_mem32(N32_FLASH_CTRL_ADDR, &ctrl, false)) return false;
  if (out_ctrl) *out_ctrl = ctrl;
  return ((ctrl & N32_FLASH_CTRL_LOCK) == 0);
}

inline bool n32_mass_erase_flash() {
  SwdLock lock;
  spi_loader_running = false;
  if (!n32_disarm_and_stretch_watchdog(false)) return false;
  if (!n32_unlock_flash()) return false;

  if (!swd_write_mem32(N32_FLASH_CTRL_ADDR, N32_FLASH_CTRL_MER, false)) return false;
  if (!swd_write_mem32(N32_FLASH_CTRL_ADDR, N32_FLASH_CTRL_MER | N32_FLASH_CTRL_START, false)) return false;
  if (!n32_wait_flash_ready(3000)) return false;

  n32_feed_watchdog();
  return swd_write_mem32(N32_FLASH_CTRL_ADDR, 0x00000000UL, false);
}

inline bool n32_program_flash_block(uint32_t flash_addr, const uint8_t *data, uint32_t len, bool skip_erased_words = true) {
  SwdLock lock;
  if (!n32_disarm_and_stretch_watchdog(false)) return false;
  if (!n32_unlock_flash()) return false;
  if (!swd_write_mem32(N32_FLASH_CTRL_ADDR, N32_FLASH_CTRL_PG, false)) return false;

  for (uint32_t offset = 0; offset < len; offset += 4) {
    uint32_t word = 0xFFFFFFFFUL;
    uint32_t copy_len = (len - offset >= 4) ? 4 : (len - offset);
    memcpy(&word, &data[offset], copy_len);

    if (skip_erased_words && word == 0xFFFFFFFFUL) continue;

    if (!swd_write_mem32(flash_addr + offset, word, false)) {
      swd_write_mem32(N32_FLASH_CTRL_ADDR, 0x00000000UL, false);
      return false;
    }
    if (!n32_wait_flash_ready(100)) {
      swd_write_mem32(N32_FLASH_CTRL_ADDR, 0x00000000UL, false);
      return false;
    }
  }

  n32_feed_watchdog();
  return swd_write_mem32(N32_FLASH_CTRL_ADDR, 0x00000000UL, false);
}

// --- Socket Helper Functions ---

inline bool recv_exact(int fd, void *buf, size_t len) {
  uint8_t *p = static_cast<uint8_t *>(buf);
  while (len > 0) {
    int r = ::lwip_recv(fd, p, len, 0);
    if (r <= 0) return false;
    p += r;
    len -= r;
  }
  return true;
}

inline bool send_all(int fd, const void *buf, size_t len) {
  const uint8_t *p = static_cast<const uint8_t *>(buf);
  while (len > 0) {
    int s = ::lwip_send(fd, p, len, 0);
    if (s <= 0) return false;
    p += s;
    len -= s;
  }
  return true;
}
                                                                                                          // --- Port 8080 Standalone Mobile Web Flasher & Dumper UI ---

static const char WEB_FLASHER_HTML[] = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>N32G031 SWD + SPI Web Flasher</title>
<style>
  :root { --bg:#0f172a; --card:#1e293b; --accent:#38bdf8; --ok:#22c55e; --warn:#f59e0b; --purp:#a78bfa; --txt:#f1f5f9; }
  body { font-family:system-ui,-apple-system,sans-serif; background:var(--bg); color:var(--txt); margin:0; padding:14px; }
  .wrap { max-width:540px; margin:0 auto; }
  h1 { font-size:1.2rem; margin:0 0 10px; display:flex; align-items:center; justify-content:space-between; }
  .badge { font-size:0.78rem; padding:4px 10px; border-radius:99px; background:#334155; }
  .card { background:var(--card); border-radius:10px; padding:14px; margin-bottom:14px; border:1px solid #334155; }
  .card h2 { font-size:0.98rem; margin:0 0 10px; color:var(--accent); }
  .card.spi h2 { color:var(--purp); }
  .btn-row { display:flex; gap:8px; flex-wrap:wrap; margin-top:8px; }
  button, .btn { flex:1; min-width:125px; padding:10px 12px; border:none; border-radius:7px; font-weight:600; font-size:0.88rem;
                 cursor:pointer; text-align:center; text-decoration:none; color:#0f172a; background:var(--accent); }
  button.warn { background:var(--warn); }
  button.ok { background:var(--ok); }
  button.purp, .btn.purp { background:var(--purp); }
  button.sec, .btn.sec { background:#475569; color:var(--txt); }
  button:disabled { opacity:0.5; cursor:not-allowed; }
  input[type="file"], input[type="text"] { width:100%; box-sizing:border-box; padding:8px; border-radius:6px;
                 border:1px solid #475569; background:#0f172a; color:var(--txt); margin-bottom:8px; font-family:monospace; }
  .row2 { display:grid; grid-template-columns:1fr 1fr; gap:8px; }
  .bar-bg { width:100%; height:13px; background:#0f172a; border-radius:7px; overflow:hidden; margin:8px 0; border:1px solid #334155; }
  .bar-fill { height:100%; width:0%; background:var(--ok); transition:width 0.15s; }
  .bar-fill.purp { background:var(--purp); }
  .hint { font-size:0.78rem; color:#94a3b8; margin-bottom:6px; }
  pre { background:#020617; padding:10px; border-radius:6px; font-size:0.78rem; overflow-x:auto; max-height:210px; margin:0; color:#94a3b8; }
</style>
</head>
<body>
<div class="wrap">
  <h1>N32G031 SWD Flasher <span id="stBadge" class="badge">Checking...</span></h1>

  <div class="card spi">
    <h2>External 4MB SPI Flash (Zero-Mod SRAM Loader)</h2>
    <div class="hint" id="spiInfo">Runs a 156B loader in SRAM without altering stock MCU firmware.</div>
    <div class="btn-row">
      <button class="sec" onclick="probeSpi()">Probe JEDEC ID</button>
      <button class="sec" id="btnSpeed" onclick="toggleSpeed()">Speed: Slow (500kHz)</button>
      <a class="btn purp" id="btnDumpSpi" href="/dump_spiflash.bin">Download 4MB SPI</a>
    </div>
    <div style="margin-top:12px;">
      <input type="file" id="spiFile" accept=".bin,.binF">
      <div class="row2">
        <input type="text" id="spiStartAddr" value="000000" placeholder="SPI Offset Hex (000000)">
        <button class="purp" id="btnSpiUpload" onclick="uploadSpiFlash()">Upload to SPI Flash</button>
      </div>
      <div class="bar-bg"><div id="spiBar" class="bar-fill purp"></div></div>
    </div>
  </div>

  <div class="card">
    <h2>Internal 64KB MCU Flash &amp; 8KB SRAM Backup</h2>
    <div class="btn-row">
      <a class="btn" href="/dump_flash.bin">Download 64KB Flash</a>
      <a class="btn sec" href="/dump_sram.bin">Download 8KB SRAM</a>
    </div>
    <div class="row2" style="margin-top:10px;">
      <input type="text" id="cAddr" value="08000000" placeholder="Addr (Hex)">
      <input type="text" id="cLen" value="10000" placeholder="Length (Hex)">
    </div>
    <div class="btn-row">
      <button class="sec" onclick="dumpCustom()">Download Custom Region</button>
    </div>
  </div>

  <div class="card">
    <h2>Reflash Internal 64KB MCU Firmware (0x08000000)</h2>
    <input type="file" id="fwFile" accept=".bin,.binF">
    <div class="bar-bg"><div id="pBar" class="bar-fill"></div></div>
    <div class="btn-row">
      <button class="ok" id="btnFlash" onclick="flashFirmware()">Unlock, Mass Erase &amp; Flash MCU</button>
    </div>
  </div>

  <div class="card">
    <h2>Quick SWD Controls &amp; Diagnostics</h2>
    <div class="btn-row">
      <button class="sec" onclick="apiAct('/api/halt','Halt+KeepWDT')">Halt CPU (+Feed WDT)</button>
      <button class="sec" onclick="apiAct('/api/go','Run')">Run (Go)</button>
      <button class="sec" onclick="apiAct('/api/unlock','Unlock FMC')">Unlock FMC</button>
      <button class="warn" onclick="apiAct('/api/reset','Reset')">Reset MCU</button>
    </div>
    <div class="btn-row">
      <button class="sec" onclick="runDiag()">Run SWD Diagnostics</button>
    </div>
  </div>

  <div class="card">
    <h2>Console Log</h2>
    <pre id="logBox">Ready.</pre>
  </div>
</div>

<script>
function log(msg) {
  const b = document.getElementById('logBox');
  const t = new Date().toLocaleTimeString();
  b.textContent = `[${t}] ${msg}\n` + b.textContent;
}
async function checkStatus() {
  try {
    const r = await fetch('/api/status');
    const j = await r.json();
    const b = document.getElementById('stBadge');
    if (j.connected) {
      b.textContent = 'DPIDR: ' + j.dpidr;
      b.style.background = '#166534';
    } else {
      b.textContent = 'Target Offline';
      b.style.background = '#991b1b';
    }
    const sb = document.getElementById('btnSpeed');
    sb.textContent = j.fast_mode ? 'Speed: Fast (1.7MHz)' : 'Speed: Slow (500kHz)';
    sb.style.background = j.fast_mode ? '#f59e0b' : '#475569';

  } catch(e) {}
}
async function apiAct(url, label) {
  try {
    const r = await fetch(url, {method:'POST'});
    log(`${label}: ${await r.text()}`);
    checkStatus();
  } catch(e) { log(`Error: ${e}`); }
}
async function toggleSpeed() {
  try {
    const r = await fetch('/api/fast_mode', {method:'POST'});
    log(`SWD Speed: ${await r.text()}`);
    checkStatus();
  } catch(e) { log(`Speed Error: ${e}`); }
}

async function runDiag() {
  log('Running SWD memory readback diagnostics...');
  try {
    const r = await fetch('/api/diag');
    log(await r.text());
    checkStatus();
  } catch(e) { log(`Diag Error: ${e}`); }
}
async function probeSpi() {
  log('Booting 156B SRAM SPI loader & reading JEDEC ID...');
  try {
    const r = await fetch('/api/spi_init', {method:'POST'});
    const j = await r.json();
    if (j.ok) {
      const mb = (j.size_bytes / 1048576).toFixed(1);
      document.getElementById('spiInfo').textContent =
        `Detected JEDEC ${j.jedec} (${mb} MB, pins ${j.swapped ? 'PA10=MOSI/PA11=MISO' : 'PA10=MISO/PA11=MOSI'})`;
      document.getElementById('btnDumpSpi').textContent = `Download ${mb}MB SPI`;
      log(`SPI Probe OK: JEDEC=${j.jedec}, Size=${j.size_bytes} B`);
    } else {
      log(`SPI Probe Failed: JEDEC=${j.jedec || 'NONE'}`);
    }
  } catch(e) { log(`SPI Probe Error: ${e}`); }
}
async function uploadSpiFlash() {
  const fi = document.getElementById('spiFile');
  if (!fi.files || !fi.files[0]) { alert('Select a SPI flash binary first.'); return; }
  const file = fi.files[0];
  const baseAddr = parseInt(document.getElementById('spiStartAddr').value.trim().replace(/^0x/i,'') || '0', 16);
  if (isNaN(baseAddr) || (baseAddr & 0xFFF) !== 0) {
    alert('SPI Start Offset must be 4KB aligned (multiple of 0x1000).');
    return;
  }
  const btn = document.getElementById('btnSpiUpload');
  btn.disabled = true;
  document.getElementById('spiBar').style.width = '0%';
  try {
    const buf = new Uint8Array(await file.arrayBuffer());
    log(`SPI Upload: ${file.name} (${buf.length} B) @ 0x${baseAddr.toString(16)}`);
    let r = await fetch('/api/spi_init', {method:'POST'});
    let j = await r.json();
    if (!j.ok) throw new Error('SRAM SPI loader failed to detect flash JEDEC ID');
    log(`SRAM Loader active (JEDEC=${j.jedec}). Streaming 4KB sectors...`);

    const sectorSize = 4096;
    const t0 = Date.now();
    const totalSectors = Math.ceil(buf.length / sectorSize);
    for (let s = 0; s < totalSectors; s++) {
      const off = s * sectorSize;
      const slice = buf.subarray(off, Math.min(off + sectorSize, buf.length));
      r = await fetch(`/api/spi_write_sector?addr=${baseAddr + off}`, {
        method: 'POST',
        headers: {'Content-Type': 'application/octet-stream'},
        body: slice
      });
      if (!r.ok) throw new Error(`Sector ${s} failed: ` + await r.text());
      const pct = Math.round(((s + 1) / totalSectors) * 100);
      document.getElementById('spiBar').style.width = pct + '%';
      if (s % 16 === 0 || s + 1 === totalSectors) {
        log(`SPI Wrote ${s + 1}/${totalSectors} sectors (${pct}%)`);
      }
    }
    await fetch('/api/spi_finish', {method:'POST'});
    log(`SPI UPLOAD DONE in ${((Date.now()-t0)/1000).toFixed(1)}s! Stock MCU firmware rebooted.`);
  } catch (e) {
    log(`SPI UPLOAD ERROR: ${e.message || e}`);
  } finally {
    btn.disabled = false;
    checkStatus();
  }
}
function dumpCustom() {
  const a = document.getElementById('cAddr').value.trim().replace(/^0x/i,'');
  const l = document.getElementById('cLen').value.trim().replace(/^0x/i,'');
  window.location.href = `/dump_custom.bin?addr=${a}&len=${l}`;
}
async function flashFirmware() {
  const fi = document.getElementById('fwFile');
  if (!fi.files || !fi.files[0]) { alert('Select a .bin firmware file first.'); return; }
  const file = fi.files[0];
  if (file.size === 0 || file.size > 65536) {
    alert(`Invalid size (${file.size} B). N32G031 max internal flash is 65536 B.`);
    return;
  }
  const btn = document.getElementById('btnFlash');
  btn.disabled = true;
  document.getElementById('pBar').style.width = '0%';
  try {
    const buf = new Uint8Array(await file.arrayBuffer());
    log(`MCU Flash: ${file.name} (${buf.length} B). Erasing...`);
    let r = await fetch('/api/erase', {method:'POST'});
    if (!r.ok) throw new Error(await r.text());

    const chunkSize = 1024;
    const t0 = Date.now();
    for (let off = 0; off < buf.length; off += chunkSize) {
      const slice = buf.subarray(off, Math.min(off + chunkSize, buf.length));
      r = await fetch(`/api/write_chunk?offset=${off}`, {
        method: 'POST',
        headers: {'Content-Type': 'application/octet-stream'},
        body: slice
      });
      if (!r.ok) throw new Error(`Write failed @ 0x${(0x08000000+off).toString(16)}: ` + await r.text());
      const pct = Math.round(((off + slice.length) / buf.length) * 100);
      document.getElementById('pBar').style.width = pct + '%';
      if ((off / chunkSize) % 8 === 0 || off + slice.length === buf.length) {
        log(`MCU Flashed ${off + slice.length}/${buf.length} B (${pct}%)`);
      }
    }
    await fetch('/api/finish_flash', {method:'POST'});
    log(`MCU FLASH SUCCESS in ${((Date.now()-t0)/1000).toFixed(1)}s!`);
  } catch (e) {
    log(`FLASH ERROR: ${e.message || e}`);
  } finally {
    btn.disabled = false;
    checkStatus();
  }
}
checkStatus();
setInterval(checkStatus, 4000);
</script>
</body>
</html>)rawliteral";

inline void send_http_text(int fd, int code, const char *status, const char *content_type, const char *body) {
  char hdr[256];
  size_t blen = strlen(body);
  int hlen = snprintf(hdr, sizeof(hdr),
                      "HTTP/1.1 %d %s\r\n"
                      "Content-Type: %s\r\n"
                      "Content-Length: %u\r\n"
                      "Access-Control-Allow-Origin: *\r\n"
                      "Connection: close\r\n\r\n",
                      code, status, content_type, (unsigned)blen);
  send_all(fd, hdr, hlen);
  if (blen > 0) send_all(fd, body, blen);
}

inline void stream_memory_download(int fd, uint32_t start_addr, uint32_t total_len, const char *filename, bool resume_after) {
  uint8_t *chunk_buf = static_cast<uint8_t *>(malloc(1024));
  if (!chunk_buf) {
    send_http_text(fd, 500, "Internal Error", "text/plain", "Out of memory");
    return;
  }

  remote_debugger_active = true;
  if (!n32_disarm_and_stretch_watchdog(false)) {
    remote_debugger_active = false;
    free(chunk_buf);
    send_http_text(fd, 503, "Service Unavailable", "text/plain", "SWD Target Not Connected");
    return;
  }

  char hdr[320];
  int hlen = snprintf(hdr, sizeof(hdr),
                      "HTTP/1.1 200 OK\r\n"
                      "Content-Type: application/octet-stream\r\n"
                      "Content-Disposition: attachment; filename=\"%s\"\r\n"
                      "Content-Length: %lu\r\n"
                      "Connection: close\r\n\r\n",
                      filename, (unsigned long)total_len);
  send_all(fd, hdr, hlen);

  uint32_t offset = 0;
  while (offset < total_len) {
    uint32_t clen = (total_len - offset > 1024) ? 1024 : (total_len - offset);
    bool ok = swd_read_block(start_addr + offset, chunk_buf, clen, false);
    if (!ok) {
      // Retry once with full DAP re-init
      ESP_LOGW("swd", "Read retry @ 0x%08lX", (unsigned long)(start_addr + offset));
      ok = swd_read_block(start_addr + offset, chunk_buf, clen, true);
    }
    if (!ok) {
      ESP_LOGE("swd", "SWD read aborted @ 0x%08lX", (unsigned long)(start_addr + offset));
      break;
    }
    n32_feed_watchdog();
    if (!send_all(fd, chunk_buf, clen)) break;
    offset += clen;
    vTaskDelay(pdMS_TO_TICKS(1));
  }

  if (resume_after) swd_run_core();
  remote_debugger_active = false;
  free(chunk_buf);
}

inline void stream_spiflash_download(int fd, uint32_t override_size = 0) {
  uint8_t *sector_buf = static_cast<uint8_t *>(malloc(4096));
  if (!sector_buf) {
    send_http_text(fd, 500, "Internal Error", "text/plain", "Out of memory");
    return;
  }

  remote_debugger_active = true;
  uint32_t jedec = 0, detected_size = 4194304UL;
  if (!spi_loader_boot(&jedec, &detected_size)) {
    swd_reset_target();
    remote_debugger_active = false;
    free(sector_buf);
    send_http_text(fd, 503, "Service Unavailable", "text/plain", "Failed to boot SRAM SPI loader or detect JEDEC ID");
    return;
  }

  uint32_t total_len = (override_size > 0) ? override_size : detected_size;
  char fname[64];
  snprintf(fname, sizeof(fname), "raz_spiflash_%06lX_%luKB.bin",
           (unsigned long)jedec, (unsigned long)(total_len / 1024));

  char hdr[320];
  int hlen = snprintf(hdr, sizeof(hdr),
                      "HTTP/1.1 200 OK\r\n"
                      "Content-Type: application/octet-stream\r\n"
                      "Content-Disposition: attachment; filename=\"%s\"\r\n"
                      "Content-Length: %lu\r\n"
                      "Connection: close\r\n\r\n",
                      fname, (unsigned long)total_len);
  send_all(fd, hdr, hlen);

  uint32_t offset = 0;
  while (offset < total_len) {
    uint32_t clen = (total_len - offset > 4096) ? 4096 : (total_len - offset);
    if (!spi_flash_read_sector(offset, sector_buf, clen)) {
      break;
    }
    if (!send_all(fd, sector_buf, clen)) break;
    offset += clen;
    vTaskDelay(pdMS_TO_TICKS(1));
  }

  swd_reset_target();
  swd_run_core();
  remote_debugger_active = false;
  free(sector_buf);
}

inline void web_flasher_server_task(void *pvParameters) {
  int server_fd = ::lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
  if (server_fd < 0) {
    vTaskDelete(nullptr);
    return;
  }
  int opt = 1;
  ::lwip_setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

  struct sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(WEB_PORT);

  if (::lwip_bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
    ::lwip_close(server_fd);
    vTaskDelete(nullptr);
    return;
  }
  ::lwip_listen(server_fd, 2);
  ESP_LOGI("swd", "Web Flasher UI listening on http://0.0.0.0:%d/", WEB_PORT);

  char    *req_buf    = static_cast<char *>(malloc(2048));
  uint8_t *sector_buf = static_cast<uint8_t *>(malloc(4096));

  while (true) {
    struct sockaddr_in client_addr;
    socklen_t addr_len = sizeof(client_addr);
    int client_fd = ::lwip_accept(server_fd, (struct sockaddr *)&client_addr, &addr_len);
    if (client_fd < 0) {
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }

    struct timeval tv = { 15, 0 };
    ::lwip_setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    int total_read = 0;
    int header_end = -1;
    while (total_read < 2040) {
      int r = ::lwip_recv(client_fd, req_buf + total_read, 2040 - total_read, 0);
      if (r <= 0) break;
      total_read += r;
      req_buf[total_read] = '\0';
      char *p = strstr(req_buf, "\r\n\r\n");
      if (p) {
        header_end = (p - req_buf) + 4;
        break;
      }
    }
                                                                                                              if (header_end < 0) {
      ::lwip_close(client_fd);
      continue;
    }

    uint32_t content_len = 0;
    char *cl_ptr = strcasestr(req_buf, "Content-Length:");
    if (cl_ptr && cl_ptr < req_buf + header_end) {
      content_len = strtoul(cl_ptr + 15, nullptr, 10);
    }

    if (strncmp(req_buf, "GET / ", 6) == 0 || strncmp(req_buf, "GET /index.html", 15) == 0) {
      send_http_text(client_fd, 200, "OK", "text/html; charset=utf-8", WEB_FLASHER_HTML);

    } else if (strncmp(req_buf, "GET /api/status", 15) == 0) {
      bool ok = remote_debugger_active ? (cached_dpidr != 0) : swd_connect_and_init_dap();
      char json[160];
      snprintf(json, sizeof(json), "{\"connected\":%s,\"dpidr\":\"0x%08lX\",\"fast_mode\":%s}",
               ok ? "true" : "false", (unsigned long)cached_dpidr, fast_mode ? "true" : "false");
      send_http_text(client_fd, 200, "OK", "application/json", json);

    } else if (strncmp(req_buf, "POST /api/fast_mode", 19) == 0) {
      fast_mode = !fast_mode;
      send_http_text(client_fd, 200, "OK", "text/plain",
                     fast_mode ? "FAST (~1.7MHz, 0us delay)" : "SLOW (~500kHz, 1us delay)");

    } else if (strncmp(req_buf, "GET /api/diag", 13) == 0) {
      SwdLock lock;
      bool conn = swd_connect_and_init_dap();
      uint32_t dp_stat = 0, dhcsr = 0, sp = 0, rv = 0, sram0 = 0, optr = 0, iwdg_sts = 0;
      swd_transfer(SWD_DP_CTRL_STAT_R, &dp_stat);                                                               bool ok_dh  = swd_read_mem32(CORTEX_M_DHCSR_ADDR, &dhcsr, false);
      bool ok_sp  = swd_read_mem32(0x08000000UL, &sp, false);                                                   bool ok_rv  = swd_read_mem32(0x08000004UL, &rv, false);
      bool ok_sr  = swd_read_mem32(0x20000000UL, &sram0, false);
      bool ok_opt = swd_read_mem32(N32_FLASH_OPT_ADDR, &optr, false);
      bool ok_wd  = swd_read_mem32(N32_IWDG_STS_ADDR, &iwdg_sts, false);
      char msg[320];
      snprintf(msg, sizeof(msg),
               "CONN=%d DPIDR=0x%08lX DP_STAT=0x%08lX\n"
               "DHCSR=%s(0x%08lX) FLASH_OPT=%s(0x%08lX)\n"
               "FLASH[0]=%s(0x%08lX) RESET_VEC=%s(0x%08lX)\n"
               "SRAM[0]=%s(0x%08lX) IWDG_STS=%s(0x%08lX)",
               (int)conn, (unsigned long)cached_dpidr, (unsigned long)dp_stat,
               ok_dh ? "OK" : "ERR", (unsigned long)dhcsr,                                                               ok_opt ? "OK" : "ERR", (unsigned long)optr,
               ok_sp ? "OK" : "ERR", (unsigned long)sp,
               ok_rv ? "OK" : "ERR", (unsigned long)rv,
               ok_sr ? "OK" : "ERR", (unsigned long)sram0,
               ok_wd ? "OK" : "ERR", (unsigned long)iwdg_sts);
      send_http_text(client_fd, 200, "OK", "text/plain", msg);

    } else if (strncmp(req_buf, "POST /api/spi_init", 18) == 0) {
      remote_debugger_active = true;
      uint32_t jedec = 0, sz = 0;
      bool ok = spi_loader_boot(&jedec, &sz);
      if (!ok) remote_debugger_active = false;
      char json[160];
      snprintf(json, sizeof(json),
               "{\"ok\":%s,\"jedec\":\"0x%06lX\",\"size_bytes\":%lu,\"swapped\":%s}",
               ok ? "true" : "false", (unsigned long)jedec,
               (unsigned long)sz, spi_pins_swapped ? "true" : "false");
      send_http_text(client_fd, 200, "OK", "application/json", json);

    } else if (strncmp(req_buf, "GET /dump_spiflash.bin", 22) == 0) {
      uint32_t ov_size = 0;
      char *ps = strstr(req_buf, "size=");
      if (ps && ps < req_buf + header_end) ov_size = strtoul(ps + 5, nullptr, 10);
      stream_spiflash_download(client_fd, ov_size);

    } else if (strncmp(req_buf, "POST /api/spi_write_sector", 26) == 0) {
      uint32_t spi_addr = 0;
      char *pa = strstr(req_buf, "addr=");
      if (pa && pa < req_buf + header_end) spi_addr = strtoul(pa + 5, nullptr, 10);

      if (!spi_loader_running || content_len == 0 || content_len > 4096 || sector_buf == nullptr) {
        remote_debugger_active = false;
        send_http_text(client_fd, 400, "Bad Request", "text/plain", "Loader not active or invalid sector size");
      } else {
        int already_in_buf = total_read - header_end;
        if (already_in_buf > (int)content_len) already_in_buf = content_len;
        if (already_in_buf > 0) memcpy(sector_buf, req_buf + header_end, already_in_buf);

        bool rx_ok = true;
        if ((uint32_t)already_in_buf < content_len) {
          rx_ok = recv_exact(client_fd, sector_buf + already_in_buf, content_len - already_in_buf);
        }
        bool wr_ok = rx_ok && spi_flash_write_sector(spi_addr, sector_buf, content_len);
        if (!wr_ok) remote_debugger_active = false;
        send_http_text(client_fd, wr_ok ? 200 : 500, wr_ok ? "OK" : "ERR", "text/plain",
                       wr_ok ? "SECTOR_OK" : "SPI Sector Write Failed");
      }

    } else if (strncmp(req_buf, "POST /api/spi_finish", 20) == 0) {
      swd_reset_target();
      swd_run_core();
      remote_debugger_active = false;
      send_http_text(client_fd, 200, "OK", "text/plain", "SPI_DONE_REBOOTED");

    } else if (strncmp(req_buf, "GET /dump_flash.bin", 19) == 0) {
      stream_memory_download(client_fd, 0x08000000UL, 0x10000UL, "n32g031_flash_08000000.bin", true);

    } else if (strncmp(req_buf, "GET /dump_sram.bin", 18) == 0) {
      stream_memory_download(client_fd, 0x20000000UL, 0x2000UL, "n32g031_sram_20000000.bin", true);

    } else if (strncmp(req_buf, "GET /dump_custom.bin", 20) == 0) {
      uint32_t c_addr = 0x08000000UL, c_len = 0x1000UL;
      char *pa = strstr(req_buf, "addr=");
      char *pl = strstr(req_buf, "len=");
      if (pa && pa < req_buf + header_end) c_addr = strtoul(pa + 5, nullptr, 16);
      if (pl && pl < req_buf + header_end) c_len  = strtoul(pl + 4, nullptr, 16);
      if (c_len == 0 || c_len > 0x40000UL) c_len = 0x1000UL;
      char fname[64];
      snprintf(fname, sizeof(fname), "n32g031_%08lX_%lX.bin", (unsigned long)c_addr, (unsigned long)c_len);
      stream_memory_download(client_fd, c_addr, c_len, fname, true);

    } else if (strncmp(req_buf, "POST /api/halt", 14) == 0) {
      bool ok = n32_disarm_and_stretch_watchdog(true);
      send_http_text(client_fd, ok ? 200 : 500, ok ? "OK" : "ERR", "text/plain",
                     ok ? "HALTED (IWDG stretched to 35s + auto-fed)" : "FAIL");

    } else if (strncmp(req_buf, "POST /api/go", 12) == 0) {
      bool ok = swd_run_core();
      send_http_text(client_fd, ok ? 200 : 500, ok ? "OK" : "ERR", "text/plain", ok ? "RUNNING" : "FAIL");

    } else if (strncmp(req_buf, "POST /api/unlock", 16) == 0) {
      uint32_t ctrl = 0;
      bool ok = n32_unlock_flash(&ctrl);
      char msg[64];
      snprintf(msg, sizeof(msg), "%s (FLASH_CTRL=0x%08lX)", ok ? "UNLOCKED" : "FAIL", (unsigned long)ctrl);
      send_http_text(client_fd, ok ? 200 : 500, ok ? "OK" : "ERR", "text/plain", msg);

    } else if (strncmp(req_buf, "POST /api/reset", 15) == 0) {
      bool ok = swd_reset_target();
      send_http_text(client_fd, ok ? 200 : 500, ok ? "OK" : "ERR", "text/plain", ok ? "RESET_OK" : "FAIL");

    } else if (strncmp(req_buf, "POST /api/erase", 15) == 0) {
      remote_debugger_active = true;
      bool ok = n32_mass_erase_flash();
      if (!ok) remote_debugger_active = false;
      send_http_text(client_fd, ok ? 200 : 500, ok ? "OK" : "ERR", "text/plain",
                     ok ? "MASS_ERASE_OK" : "Unlock/Mass Erase Failed");

    } else if (strncmp(req_buf, "POST /api/write_chunk", 21) == 0) {
      uint32_t offset = 0;
      char *po = strstr(req_buf, "offset=");
      if (po && po < req_buf + header_end) offset = strtoul(po + 7, nullptr, 10);

      if (content_len == 0 || content_len > 1024 || (offset + content_len) > 0x10000UL || sector_buf == nullptr) {
        remote_debugger_active = false;
        send_http_text(client_fd, 400, "Bad Request", "text/plain", "Invalid chunk size or offset");
      } else {
        int already_in_buf = total_read - header_end;
        if (already_in_buf > (int)content_len) already_in_buf = content_len;
        if (already_in_buf > 0) memcpy(sector_buf, req_buf + header_end, already_in_buf);

        bool rx_ok = true;
        if ((uint32_t)already_in_buf < content_len) {
          rx_ok = recv_exact(client_fd, sector_buf + already_in_buf, content_len - already_in_buf);
        }
        bool flash_ok = rx_ok && n32_program_flash_block(0x08000000UL + offset, sector_buf, content_len, true);
        if (!flash_ok) remote_debugger_active = false;
        send_http_text(client_fd, flash_ok ? 200 : 500, flash_ok ? "OK" : "ERR", "text/plain",
                       flash_ok ? "CHUNK_OK" : "SWD Flash Write Failed");
      }

    } else if (strncmp(req_buf, "POST /api/finish_flash", 22) == 0) {
      swd_write_mem32(N32_FLASH_CTRL_ADDR, N32_FLASH_CTRL_LOCK, false);
      swd_reset_target();
      swd_run_core();
      remote_debugger_active = false;
      send_http_text(client_fd, 200, "OK", "text/plain", "FLASH_COMPLETE");

    } else {
      send_http_text(client_fd, 404, "Not Found", "text/plain", "Not Found");
    }

    ::lwip_close(client_fd);
  }
}

// --- High-Speed Binary RPC Server Task (TCP Port 3336 for Python myFlasher.py) ---

inline void rpc_server_task(void *pvParameters) {
  int server_fd = ::lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
  if (server_fd < 0) { vTaskDelete(nullptr); return; }
  int opt = 1;
  ::lwip_setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

  struct sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(RPC_PORT);

  if (::lwip_bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
    ::lwip_close(server_fd);
    vTaskDelete(nullptr);
    return;
  }
  ::lwip_listen(server_fd, 1);

  uint8_t *io_buf = static_cast<uint8_t *>(malloc(4096));

  while (true) {
    struct sockaddr_in client_addr;
    socklen_t addr_len = sizeof(client_addr);
    int client_fd = ::lwip_accept(server_fd, (struct sockaddr *)&client_addr, &addr_len);
    if (client_fd < 0) { vTaskDelay(pdMS_TO_TICKS(50)); continue; }

    int nodelay = 1;
    ::lwip_setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));
    remote_debugger_active = true;

    uint8_t hdr[9];
    while (recv_exact(client_fd, hdr, 9)) {
      uint8_t cmd = hdr[0];
      uint32_t req_addr = 0, req_len = 0;
      memcpy(&req_addr, &hdr[1], 4);
      memcpy(&req_len,  &hdr[5], 4);

      uint8_t resp_hdr[5] = {1, 0, 0, 0, 0};
      bool ok = false;

      switch (cmd) {
        case 0x01: {
          ok = swd_connect_and_init_dap();
          if (ok) {
            resp_hdr[0] = 0;
            uint32_t dlen = 4;
            memcpy(&resp_hdr[1], &dlen, 4);
            send_all(client_fd, resp_hdr, 5);
            send_all(client_fd, &cached_dpidr, 4);
          } else {
            send_all(client_fd, resp_hdr, 5);
          }
          break;
        }
        case 0x02: ok = n32_disarm_and_stretch_watchdog(false); resp_hdr[0] = ok ? 0 : 1; send_all(client_fd, resp_hdr, 5); break;
        case 0x03: ok = swd_run_core();                         resp_hdr[0] = ok ? 0 : 1; send_all(client_fd, resp_hdr, 5); break;
        case 0x04: ok = swd_reset_target();                     resp_hdr[0] = ok ? 0 : 1; send_all(client_fd, resp_hdr, 5); break;
        case 0x05: ok = n32_unlock_flash();                     resp_hdr[0] = ok ? 0 : 1; send_all(client_fd, resp_hdr, 5); break;
        case 0x06: ok = n32_mass_erase_flash();                 resp_hdr[0] = ok ? 0 : 1; send_all(client_fd, resp_hdr, 5); break;
        case 0x10: {
          if (req_len <= 4096 && io_buf != nullptr && swd_read_block(req_addr, io_buf, req_len)) {
            resp_hdr[0] = 0;
            memcpy(&resp_hdr[1], &req_len, 4);
            send_all(client_fd, resp_hdr, 5);
            send_all(client_fd, io_buf, req_len);
          } else {
            send_all(client_fd, resp_hdr, 5);
          }
          break;
        }
        case 0x11: {
          if (req_len <= 4096 && io_buf != nullptr && recv_exact(client_fd, io_buf, req_len)) {
            ok = swd_write_block(req_addr, io_buf, req_len);
            resp_hdr[0] = ok ? 0 : 1;
          }
          send_all(client_fd, resp_hdr, 5);
          break;
        }
        case 0x12: {
          if (req_len <= 4096 && io_buf != nullptr && recv_exact(client_fd, io_buf, req_len)) {
            ok = n32_program_flash_block(req_addr, io_buf, req_len);
            resp_hdr[0] = ok ? 0 : 1;
          }
          send_all(client_fd, resp_hdr, 5);
          break;
        }
        default:
          send_all(client_fd, resp_hdr, 5);
          break;
      }
    }

    ::lwip_close(client_fd);
    remote_debugger_active = false;
  }
}

// --- OpenOCD remote_bitbang TCP Server Task (Port 3335) ---

inline void bitbang_server_task(void *pvParameters) {
  int server_fd = ::lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
  if (server_fd < 0) { vTaskDelete(nullptr); return; }

  int opt = 1;
  ::lwip_setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

  struct sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(BITBANG_PORT);

  if (::lwip_bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
    ::lwip_close(server_fd);
    vTaskDelete(nullptr);
    return;
  }

  ::lwip_listen(server_fd, 1);
  uint8_t rx_buf[512];
  uint8_t tx_buf[512];

  while (true) {
    struct sockaddr_in client_addr;
    socklen_t addr_len = sizeof(client_addr);
    int client_fd = ::lwip_accept(server_fd, (struct sockaddr *)&client_addr, &addr_len);
    if (client_fd < 0) { vTaskDelay(pdMS_TO_TICKS(50)); continue; }

    int nodelay = 1;
    ::lwip_setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));

    remote_debugger_active = true;
    keep_wdt_fed           = false;
    swd_pins_init();

    bool connected = true;
    while (connected) {
      int len = ::lwip_recv(client_fd, rx_buf, sizeof(rx_buf), 0);
      if (len <= 0) break;

      int tx_len = 0;
      for (int i = 0; i < len; i++) {
        char c = (char)rx_buf[i];
        switch (c) {
          case 'O': gpio_set_direction(pin_swdio, GPIO_MODE_OUTPUT); break;
          case 'o':
            gpio_set_direction(pin_swdio, GPIO_MODE_INPUT);
            gpio_set_pull_mode(pin_swdio, GPIO_PULLUP_ONLY);
            break;
          case 'c': tx_buf[tx_len++] = gpio_get_level(pin_swdio) ? '1' : '0'; break;
          case 'd': gpio_set_level(pin_swdio, 0); gpio_set_level(pin_swclk, 0); break;
          case 'e': gpio_set_level(pin_swdio, 1); gpio_set_level(pin_swclk, 0); break;
          case 'f': gpio_set_level(pin_swdio, 0); gpio_set_level(pin_swclk, 1); break;
          case 'g': gpio_set_level(pin_swdio, 1); gpio_set_level(pin_swclk, 1); break;
          case 'r':
          case 's':
          case 't':
          case 'u': {
            if (pin_nrst != GPIO_NUM_NC && (int)pin_nrst >= 0) {
              int srst = (c - 'r') & 1;
              gpio_set_level(pin_nrst, srst ? 0 : 1);
            }
            break;
          }
          case 'Z': vTaskDelay(pdMS_TO_TICKS(1)); break;
          case 'z': esp_rom_delay_us(1); break;
          case 'Q': connected = false; break;
          default: break;
        }
      }
      if (tx_len > 0) ::lwip_send(client_fd, tx_buf, tx_len, 0);
    }

    ::lwip_close(client_fd);
    if (pin_nrst != GPIO_NUM_NC && (int)pin_nrst >= 0) gpio_set_level(pin_nrst, 1);
    remote_debugger_active = false;
  }
}

inline void start_bridge(int swclk_gpio = 6, int swdio_gpio = 7, int nrst_gpio = 4) {
  pin_swclk = static_cast<gpio_num_t>(swclk_gpio);
  pin_swdio = static_cast<gpio_num_t>(swdio_gpio);
  pin_nrst  = (nrst_gpio >= 0) ? static_cast<gpio_num_t>(nrst_gpio) : GPIO_NUM_NC;

  swd_mutex = xSemaphoreCreateRecursiveMutex();
  swd_pins_init();

  xTaskCreate(bitbang_server_task,     "swd_bb",  4096, nullptr, 5, nullptr);
  xTaskCreate(rpc_server_task,         "swd_rpc", 6144, nullptr, 5, nullptr);
  xTaskCreate(web_flasher_server_task, "swd_web", 6144, nullptr, 5, nullptr);
  xTaskCreate(wdt_keepalive_task,      "swd_wdt", 3072, nullptr, 4, nullptr);
}

} // namespace n32_swd