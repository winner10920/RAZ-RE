#pragma once

#include "esphome.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "soc/soc_caps.h"
#include "soc/gpio_struct.h"
#include "hal/gpio_ll.h"
#include "esp_cpu.h"
#include "esp_rom_sys.h"
#if SOC_DEDICATED_GPIO_SUPPORTED
#include "driver/dedic_gpio.h"
#include "hal/dedic_gpio_cpu_ll.h"
#endif
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <cstring>
#include <cstdlib>
#include "n32_sram_loader_bin.h"
#include "raz_studio_html.h"
#include "raz_settings_html.h"
#include "raz_optics_html.h"


#define BITBANG_PORT 3335
#define RPC_PORT     3336
#define WEB_PORT     8080

// Hardware UART used when sharing SWDIO (TX) / SWCLK (RX) for Serial RPC
#define SWD_SHARED_UART_NUM UART_NUM_1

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
//#define CORTEX_M_DHCSR_RUN      0xA05F0001UL
#define CORTEX_M_DHCSR_RUN      0xA05F0000UL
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
#define N32_DBGMCU_ID_ADDR      0x1FFFF508UL

// Legacy 156-Byte SRAM SPI Loader Memory Map (exact known-good layout from pre-v2 bridge)
#define SRAM_LEGACY_CODE_ADDR    0x20000000UL
#define SRAM_LEGACY_MB_ADDR      0x20000400UL
#define SRAM_LEGACY_TX1_ADDR     0x20000428UL
#define SRAM_LEGACY_SCRATCH_ADDR 0x20000440UL
#define SRAM_LEGACY_BUF_ADDR     0x20000800UL // 4096 bytes (0x20000800 - 0x200017FF)
#define SRAM_LEGACY_STACK_TOP    0x20001FFCUL

// Upgraded v2 ("RAZ2") SRAM-Resident SPI Loader Memory Map (fits cleanly inside N32G031 8KB SRAM)
//   0x20000000 - 0x200004FF : Loader code + rodata (<= 1280 B)
//   0x20000500 - 0x200005FF : Mailbox control registers (256 B)
//   0x20000600 - 0x20000DFF : Ping-pong Buffer A (2048 B = 8 x 256 B pages)
//   0x20000E00 - 0x200015FF : Ping-pong Buffer B (2048 B = 8 x 256 B pages)
//   0x20001600 - 0x20001FFF : Loader stack (2560 B, MSP = 0x20002000)
#define SRAM_LOADER_CODE_ADDR    SRAM_LOADER_V2_CODE_ADDR
#define SRAM_LOADER_MB_ADDR      SRAM_LOADER_V2_MB_ADDR
#define SRAM_LOADER_BUFA_ADDR    SRAM_LOADER_V2_BUFA_ADDR
#define SRAM_LOADER_BUFB_ADDR    SRAM_LOADER_V2_BUFB_ADDR
#define SRAM_LOADER_BUF_SIZE     SRAM_LOADER_V2_BUF_SIZE
#define SRAM_LOADER_STACK_TOP    SRAM_LOADER_V2_STACK_TOP

#define SPI_LOADER_CMD_NONE      0UL
#define SPI_LOADER_CMD_INIT      1UL
#define SPI_LOADER_CMD_READ_BUF  2UL
#define SPI_LOADER_CMD_PROG_BUF  3UL
#define SPI_LOADER_CMD_ERASE_4K  4UL
#define SPI_LOADER_CMD_ERASE_64K 5UL
#define SPI_LOADER_CMD_JEDEC     6UL

#define SPI_FLASH_TOTAL_SIZE     0x400000UL
#define SPI_FLASH_BLOCK_64K      0x010000UL
#define SPI_PRESERVED_BLOCK_ADDR 0x3F0000UL // Contains 0x3FE000 (GRAZ TOC) & 0x3FF000 (SET1/SNK1)

#define SPI_BATCH_MAX_BYTES 16384 // 4 x 4KB sectors per HTTP POST (cuts 1024 requests -> 256)



namespace n32_swd {

enum SwdSpeedPreset : uint8_t {
  SWD_SPEED_500K = 0, // Safe default (1 us delay in Legacy, 500 kHz in Dedic GPIO)
  SWD_SPEED_2M   = 1, // Reliable USB-C cable speed (0 us Legacy Fast, 2 MHz Dedic)
  SWD_SPEED_4M   = 2, // High speed (0 us Legacy Fast, 4 MHz Dedic)
  SWD_SPEED_8M   = 3  // Turbo (0 us Legacy Fast, 8 MHz Dedic)
};

// Exact restored 156-Byte ARMv6-M Thumb-1 Legacy SRAM SPI Mode-0 Loader
static const uint16_t SPI_SRAM_LOADER_LEGACY[78] = {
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

static gpio_num_t pin_swclk = GPIO_NUM_6;
static gpio_num_t pin_swdio = GPIO_NUM_7;
static gpio_num_t pin_nrst  = GPIO_NUM_4;

#if SOC_DEDICATED_GPIO_SUPPORTED
static dedic_gpio_bundle_handle_t swd_dedic_bundle = nullptr;
static uint32_t swd_bundle_out_mask = 0;
static uint32_t swd_bundle_in_mask  = 0;
static uint32_t swd_mask_clk        = 0;
static uint32_t swd_mask_dio_out    = 0;
static uint32_t swd_mask_dio_in     = 0;
static bool     swd_dedic_active    = false;
#else
static uint32_t swd_bundle_out_mask = 0;
static uint32_t swd_bundle_in_mask  = 0;
static uint32_t swd_mask_clk        = 0;
static uint32_t swd_mask_dio_out    = 0;
static uint32_t swd_mask_dio_in     = 0;
static bool     swd_dedic_active    = false;
#endif

// Independent runtime backend switches (BOTH default to proven Legacy implementations!)
static volatile bool           swd_use_dedic_gpio      = false; // false = Legacy Bit-Bang (Default), true = Dedic GPIO (Beta)
static volatile bool           spi_use_fast_loader     = false; // false = Legacy 156B (Default), true = Fast Ping-Pong (Beta)
static volatile bool           swd_backend_sync_needed = false;
static volatile bool           spi_loader_sync_needed  = false;

static volatile bool           remote_debugger_active  = false;
static volatile bool           uart_mode_active        = false;
static volatile uint32_t       current_uart_baud       = 115200UL;
static volatile bool           fast_mode               = false; // false = Slow (~500kHz, 1us), true = Fast
static volatile SwdSpeedPreset swd_target_speed        = SWD_SPEED_500K;
static volatile SwdSpeedPreset swd_active_speed        = SWD_SPEED_500K;
static volatile bool           swd_speed_sync_needed   = false;
static volatile bool           keep_wdt_fed            = false;
static uint32_t cached_dpidr = 0;
static uint32_t current_csw  = 0;

static bool     spi_loader_running        = false;
static bool     spi_loader_loaded         = false;
static bool     spi_loader_active_is_fast = false;
static bool     spi_pins_swapped          = false;
static bool     spi_pll_48m               = false;
static bool     spi_hw_spi2               = false;
static uint8_t  spi_clock_mhz             = 0;
static uint32_t cached_jedec_id           = 0;
static uint32_t cached_spi_size           = 4194304UL;
static uint64_t spi_erased_64k_mask       = 0ULL;

// Lightweight SWD Diagnostic Telemetry (reset on each connect/probe)
struct SwdDiagStats {
  uint32_t  dpidr;
  uint32_t  chip_id;
  uint32_t  ack_ok;
  uint32_t  ack_wait;
  uint32_t  ack_fault;
  uint32_t  ack_no_ack_high; // 0b111 (SWDIO floating/pulled HIGH, no target drive)
  uint32_t  ack_no_ack_low;  // 0b000 (SWDIO stuck LOW / contention)
  uint32_t  ack_other;
  uint32_t  parity_err;
  uint8_t   dio_idle_before;
  uint8_t   dio_idle_after;
  uint32_t  swclk_khz;
  bool      connected;
  bool      chip_id_ok;
  esp_err_t last_dedic_err;
  // Dedicated GPIO hardware register snapshot & non-destructive tri-state/loopback check
  uint32_t  clk_out_mask;
  uint32_t  dio_out_mask;
  uint32_t  dio_in_mask;
  uint8_t   clk_oen_sel;
  uint8_t   dio_oen_sel;
  uint16_t  clk_out_sel;
  uint16_t  dio_out_sel;
  bool      loop_checked;
  bool      loop_ok;
  uint8_t   loop_lo;
  uint8_t   loop_hi;
  uint8_t   loop_z0; // Tri-state read after driving LOW
  uint8_t   loop_z1; // Tri-state read after driving HIGH
};

static SwdDiagStats swd_diag = {};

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

inline const char *swd_backend_name(bool use_dedic = swd_use_dedic_gpio) {
  return use_dedic ? "dedic" : "legacy";
}

inline const char *spi_loader_name(bool use_fast = spi_use_fast_loader) {
  return use_fast ? "fast" : "legacy";
}

inline uint32_t swd_active_khz() {
  if (!swd_use_dedic_gpio) {
    return (swd_target_speed == SWD_SPEED_500K) ? 500UL : 1700UL;
  }
  switch ((SwdSpeedPreset)swd_active_speed) {
    case SWD_SPEED_2M: return 2000UL;
    case SWD_SPEED_4M: return 4000UL;
    case SWD_SPEED_8M: return 8000UL;
    default:           return 500UL;
  }
}

inline const char *swd_speed_name(SwdSpeedPreset p = (SwdSpeedPreset)swd_target_speed) {
  switch (p) {
    case SWD_SPEED_2M: return "2 MHz";
    case SWD_SPEED_4M: return "4 MHz";
    case SWD_SPEED_8M: return "8 MHz";
    default:           return "500 kHz";
  }
}

inline SwdSpeedPreset swd_speed_from_name(const std::string &name) {
  if (name == "2 MHz") return SWD_SPEED_2M;
  if (name == "4 MHz") return SWD_SPEED_4M;
  if (name == "8 MHz") return SWD_SPEED_8M;
  return SWD_SPEED_500K;
}

inline void swd_set_speed_preset(SwdSpeedPreset p) {
  if ((uint8_t)p > (uint8_t)SWD_SPEED_8M) p = SWD_SPEED_4M;
  swd_target_speed      = p;
  fast_mode             = (p != SWD_SPEED_500K);
  if (!swd_use_dedic_gpio) {
    swd_active_speed = p;
  }
  swd_speed_sync_needed = true;
}

// --- Low-Level SWD Engine (Legacy Bit-Bang Default + Optional ESP32-C6 Dedicated GPIO) ---

inline void swd_delay_cycles(uint32_t cycles) {
  uint32_t start = esp_cpu_get_cycle_count();
  while ((uint32_t)(esp_cpu_get_cycle_count() - start) < cycles) {}
}

inline void swd_delay() {
  if (!swd_use_dedic_gpio) {
    // Exact legacy timing: 500 kHz = 1 us delay; 2/4/8 MHz = 0 us Legacy Fast (~1.7 MHz)
    if (swd_target_speed == SWD_SPEED_500K) {
      esp_rom_delay_us(1);
    }
    return;
  }
  SwdSpeedPreset spd = (SwdSpeedPreset)swd_active_speed;
  if (spd == SWD_SPEED_8M) return; // Raw Dedicated GPIO CSR speed (~6-8 MHz)
  uint32_t tpu = esp_rom_get_cpu_ticks_per_us(); // 160 on 160 MHz ESP32-C6
  if (spd == SWD_SPEED_4M) {
    uint32_t c = (tpu > 80U) ? ((tpu / 8U) - 8U) : 4U;
    swd_delay_cycles(c);
  } else if (spd == SWD_SPEED_2M) {
    uint32_t c = (tpu > 40U) ? ((tpu / 4U) - 10U) : 8U;
    swd_delay_cycles(c);
  } else {
    // 500 kHz safe half-cycle (~1000 ns)
    uint32_t c = (tpu > 16U) ? (tpu - 12U) : 10U;
    swd_delay_cycles(c);
  }
}

inline void swd_dedic_deinit() {
#if SOC_DEDICATED_GPIO_SUPPORTED
  if (swd_dedic_bundle != nullptr) {
    dedic_gpio_del_bundle(swd_dedic_bundle);
    swd_dedic_bundle = nullptr;
  }
#endif
  swd_bundle_out_mask = 0;
  swd_bundle_in_mask  = 0;
  swd_mask_clk        = 0;
  swd_mask_dio_out    = 0;
  swd_mask_dio_in     = 0;
  swd_dedic_active    = false;
}

inline void swd_dio_output() {
  if (!swd_use_dedic_gpio) {
    gpio_set_direction(pin_swdio, GPIO_MODE_OUTPUT);
    return;
  }
  GPIO.enable_w1ts.val = (1UL << (uint32_t)pin_swdio);
}

inline void swd_dio_input() {
  if (!swd_use_dedic_gpio) {
    gpio_set_direction(pin_swdio, GPIO_MODE_INPUT);
    gpio_set_pull_mode(pin_swdio, GPIO_PULLUP_ONLY);
    return;
  }
  GPIO.enable_w1tc.val = (1UL << (uint32_t)pin_swdio);
}

inline void swd_set_clk_dio(uint32_t clk, uint32_t dio) {
  if (!swd_use_dedic_gpio) {
    gpio_set_level(pin_swdio, dio ? 1 : 0);
    gpio_set_level(pin_swclk, clk ? 1 : 0);
    return;
  }
#if SOC_DEDICATED_GPIO_SUPPORTED
  if (swd_dedic_active) {
    uint32_t val = (clk ? swd_mask_clk : 0U) | (dio ? swd_mask_dio_out : 0U);
    dedic_gpio_cpu_ll_write_mask(swd_mask_clk | swd_mask_dio_out, val);
    return;
  }
#endif
  gpio_ll_set_level(&GPIO, (uint32_t)pin_swdio, dio ? 1U : 0U);
  gpio_ll_set_level(&GPIO, (uint32_t)pin_swclk, clk ? 1U : 0U);
}

inline void swd_set_clk(uint32_t clk) {
  if (!swd_use_dedic_gpio) {
    gpio_set_level(pin_swclk, clk ? 1 : 0);
    return;
  }
#if SOC_DEDICATED_GPIO_SUPPORTED
  if (swd_dedic_active) {
    dedic_gpio_cpu_ll_write_mask(swd_mask_clk, clk ? swd_mask_clk : 0U);
    return;
  }
#endif
  gpio_ll_set_level(&GPIO, (uint32_t)pin_swclk, clk ? 1U : 0U);
}

inline void swd_set_dio(uint32_t dio) {
  if (!swd_use_dedic_gpio) {
    gpio_set_level(pin_swdio, dio ? 1 : 0);
    return;
  }
#if SOC_DEDICATED_GPIO_SUPPORTED
  if (swd_dedic_active) {
    dedic_gpio_cpu_ll_write_mask(swd_mask_dio_out, dio ? swd_mask_dio_out : 0U);
    return;
  }
#endif
  gpio_ll_set_level(&GPIO, (uint32_t)pin_swdio, dio ? 1U : 0U);
}

inline uint8_t swd_dio_read() {
  if (!swd_use_dedic_gpio) {
    return (uint8_t)gpio_get_level(pin_swdio);
  }
#if SOC_DEDICATED_GPIO_SUPPORTED
  if (swd_dedic_active) {
    return (dedic_gpio_cpu_ll_read_in() & swd_mask_dio_in) ? 1U : 0U;
  }
#endif
  return (uint8_t)gpio_ll_get_level(&GPIO, (uint32_t)pin_swdio);
}

// Exact legacy GPIO init (never touches Dedicated GPIO matrix)
inline void swd_pins_init_legacy() {
  gpio_reset_pin(pin_swclk);
  gpio_set_direction(pin_swclk, GPIO_MODE_OUTPUT);
  gpio_set_level(pin_swclk, 0);

  gpio_reset_pin(pin_swdio);
  gpio_set_direction(pin_swdio, GPIO_MODE_OUTPUT);
  gpio_set_level(pin_swdio, 1);

  if (pin_nrst != GPIO_NUM_NC && (int)pin_nrst >= 0) {
    gpio_reset_pin(pin_nrst);
    gpio_set_direction(pin_nrst, GPIO_MODE_OUTPUT);
    gpio_set_level(pin_nrst, 1);
  }
}

inline bool swd_pins_init_dedic(esp_err_t *err_out = nullptr) {
#if SOC_DEDICATED_GPIO_SUPPORTED
  gpio_reset_pin(pin_swclk);
  gpio_set_direction(pin_swclk, GPIO_MODE_OUTPUT);
  gpio_set_level(pin_swclk, 0);

  gpio_reset_pin(pin_swdio);
  gpio_set_direction(pin_swdio, GPIO_MODE_INPUT_OUTPUT);
  gpio_set_pull_mode(pin_swdio, GPIO_PULLUP_ONLY);
  gpio_set_level(pin_swdio, 1);

  if (pin_nrst != GPIO_NUM_NC && (int)pin_nrst >= 0) {
    gpio_reset_pin(pin_nrst);
    gpio_set_direction(pin_nrst, GPIO_MODE_OUTPUT);
    gpio_set_level(pin_nrst, 1);
  }

  int pins[2] = { (int)pin_swclk, (int)pin_swdio };
  dedic_gpio_bundle_config_t cfg = {};
  cfg.gpio_array = pins;
  cfg.array_size = 2;
  cfg.flags.in_en  = 1;
  cfg.flags.out_en = 1;
  esp_err_t err = dedic_gpio_new_bundle(&cfg, &swd_dedic_bundle);
  swd_diag.last_dedic_err = err;
  if (err_out) *err_out = err;
  if (err == ESP_OK && swd_dedic_bundle != nullptr) {
    uint32_t out_off = 0, in_off = 0, out_mask = 0, in_mask = 0;
    dedic_gpio_get_out_offset(swd_dedic_bundle, &out_off);
    dedic_gpio_get_in_offset(swd_dedic_bundle, &in_off);
    dedic_gpio_get_out_mask(swd_dedic_bundle, &out_mask);
    dedic_gpio_get_in_mask(swd_dedic_bundle, &in_mask);
    swd_bundle_out_mask = out_mask;
    swd_bundle_in_mask  = in_mask;
    swd_mask_clk        = (1UL << out_off) & out_mask;
    swd_mask_dio_out    = (1UL << (out_off + 1U)) & out_mask;
    swd_mask_dio_in     = (1UL << (in_off  + 1U)) & in_mask;
    swd_dedic_active    = true;

    // CRITICAL ESP32-C6 FIX:
    // dedic_gpio_new_bundle() calls esp_rom_gpio_connect_out_signal(..., false),
    // which leaves func_out_sel_cfg[pin].oen_sel = 0 (peripheral OEN always enabled,
    // causing GPIO.enable_w1tc / gpio_ll_output_disable() to be IGNORED on SWDIO!).
    // Setting oen_sel = 1 hands output-enable control to GPIO.enable_w1ts / enable_w1tc
    // while preserving out_sel -> Dedicated GPIO CSR channels.
    GPIO.func_out_sel_cfg[(uint32_t)pin_swclk].oen_sel = 1;
    GPIO.func_out_sel_cfg[(uint32_t)pin_swdio].oen_sel = 1;

    // Ensure IO_MUX input buffer + pull-up remain enabled on SWDIO without calling
    // gpio_config()/gpio_set_direction() (which would clobber func_out_sel_cfg.out_sel).
    gpio_ll_input_enable(&GPIO, (uint32_t)pin_swdio);
    gpio_pullup_en(pin_swdio);

    // Explicitly enable output drivers via GPIO.enable_w1ts now that oen_sel == 1
    GPIO.enable_w1ts.val = (1UL << (uint32_t)pin_swclk) | (1UL << (uint32_t)pin_swdio);
    swd_set_clk_dio(0, 1);
    ESP_LOGI("swd",
             "Dedicated GPIO SWD active: out_mask=0x%lX (clk=0x%lX dio=0x%lX) in_mask=0x%lX (dio=0x%lX) "
             "oen_sel(clk=%u,dio=%u) out_sel(clk=%u,dio=%u)",
             (unsigned long)swd_bundle_out_mask, (unsigned long)swd_mask_clk, (unsigned long)swd_mask_dio_out,
             (unsigned long)swd_bundle_in_mask, (unsigned long)swd_mask_dio_in,
             (unsigned)GPIO.func_out_sel_cfg[(uint32_t)pin_swclk].oen_sel,
             (unsigned)GPIO.func_out_sel_cfg[(uint32_t)pin_swdio].oen_sel,
             (unsigned)GPIO.func_out_sel_cfg[(uint32_t)pin_swclk].out_sel,
             (unsigned)GPIO.func_out_sel_cfg[(uint32_t)pin_swdio].out_sel);
    return true;
  }
  ESP_LOGE("swd", "dedic_gpio_new_bundle() failed: %s (0x%x); falling back to Legacy GPIO",
           esp_err_to_name(err), (unsigned)err);
  swd_dedic_deinit();
  swd_use_dedic_gpio = false;
  swd_pins_init_legacy();
  return false;
#else
  if (err_out) *err_out = ESP_ERR_NOT_SUPPORTED;
  swd_diag.last_dedic_err = ESP_ERR_NOT_SUPPORTED;
  swd_use_dedic_gpio = false;
  swd_pins_init_legacy();
  return false;
#endif
}

inline void swd_pins_init() {
  swd_dedic_deinit();
  if (!swd_use_dedic_gpio) {
    // CRITICAL: Never allocate/bind dedic_gpio at boot or in Legacy mode
    swd_pins_init_legacy();
    return;
  }
  swd_pins_init_dedic(nullptr);
}

inline bool swd_set_backend(bool use_dedic, esp_err_t *err_out = nullptr) {
  SwdLock lock;
  if (err_out) *err_out = ESP_OK;
  swd_diag.last_dedic_err = ESP_OK;

  if (!use_dedic) {
    // Dedic GPIO -> Legacy: tear down bundle, reset SWCLK/SWDIO, re-init standard GPIOs
    swd_dedic_deinit();
    swd_use_dedic_gpio = false;
    swd_active_speed   = swd_target_speed;
    if (!uart_mode_active) {
      swd_pins_init_legacy();
    }
    swd_backend_sync_needed = true;
    ESP_LOGI("swd", "SWD backend -> Legacy Bit-Bang GPIO");
    return true;
  }

  // Legacy -> Dedic GPIO
  swd_dedic_deinit();
  swd_use_dedic_gpio = true;
  bool ok = true;
  if (!uart_mode_active) {
    ok = swd_pins_init_dedic(err_out);
  }
  swd_backend_sync_needed = true;
  if (ok) {
    ESP_LOGI("swd", "SWD backend -> Dedicated GPIO (Beta)");
  }
  return ok;
}

inline void spi_set_fast_loader(bool use_fast) {
  SwdLock lock;
  spi_use_fast_loader       = use_fast;
  spi_loader_running        = false;
  spi_loader_loaded         = false;
  spi_loader_active_is_fast = false;
  spi_erased_64k_mask       = 0ULL;
  spi_loader_sync_needed    = true;
  ESP_LOGI("swd", "SPI Flash Loader -> %s (forced reload on next SPI op)",
           use_fast ? "Fast Ping-Pong v2 (Beta)" : "Legacy 156B");
}

// --- Shared-Pin UART Mode (ESP TX=SWDIO -> PA13 RX, ESP RX=SWCLK <- PA14 TX) ---
enum BridgeMode : uint8_t {
  BRIDGE_MODE_SWD         = 0,
  BRIDGE_MODE_UART_2WIRE  = 1,
  BRIDGE_MODE_UART_1W_CC1 = 2, // Shared line on SWDIO_PIN (Vape PA13 / CC1)
  BRIDGE_MODE_UART_1W_CC2 = 3  // Shared line on SWCLK_PIN (Vape PA14 / CC2)
};

static volatile BridgeMode bridge_mode             = BRIDGE_MODE_SWD;
static volatile bool       bridge_mode_sync_needed = false;
static uint32_t            bridge_uart_baud        = 115200;

// Thread-safe FIFO queue for completed ASCII reply lines -> Home Assistant
static constexpr size_t SERIAL_RX_Q_DEPTH = 8;
static constexpr size_t SERIAL_RX_Q_MAX   = 128;
static char             serial_rx_q[SERIAL_RX_Q_DEPTH][SERIAL_RX_Q_MAX];
static volatile uint8_t serial_rx_q_head  = 0;
static volatile uint8_t serial_rx_q_tail  = 0;
static char             serial_rx_accum[SERIAL_RX_Q_MAX];
static size_t           serial_rx_accum_len = 0;
static char             web_rx_q[SERIAL_RX_Q_DEPTH][SERIAL_RX_Q_MAX];
static volatile uint8_t web_rx_q_head = 0;
static volatile uint8_t web_rx_q_tail = 0;

inline bool bridge_pop_web_rx_line(std::string &out) {
  SwdLock lock;
  if (web_rx_q_tail == web_rx_q_head) return false;
  out.assign(web_rx_q[web_rx_q_tail]);
  web_rx_q_tail = (web_rx_q_tail + 1) % SERIAL_RX_Q_DEPTH;
  return true;
}

inline void json_append_escaped(std::string &out, const std::string &s) {
  out.push_back('"');
  for (char c : s) {
    if (c == '"' || c == '\\') out.push_back('\\');
    if ((unsigned char)c >= 0x20) out.push_back(c);
  }
  out.push_back('"');
}


inline const char *bridge_mode_name(BridgeMode m = (BridgeMode)bridge_mode) {
  switch (m) {
    case BRIDGE_MODE_UART_2WIRE:  return "Normal Serial";
    case BRIDGE_MODE_UART_1W_CC1: return "1-Wire Serial (CC1)";
    case BRIDGE_MODE_UART_1W_CC2: return "1-Wire Serial (CC2)";
    default:                      return "SWD";
  }
}

inline BridgeMode bridge_mode_from_name(const std::string &name) {
  if (name == "Normal Serial")       return BRIDGE_MODE_UART_2WIRE;
  if (name == "1-Wire Serial (CC1)") return BRIDGE_MODE_UART_1W_CC1;
  if (name == "1-Wire Serial (CC2)") return BRIDGE_MODE_UART_1W_CC2;
  return BRIDGE_MODE_SWD;
}

inline void bridge_push_rx_line(const char *line) {
  if (!line || line[0] == '\0') return;
  uint8_t next = (serial_rx_q_head + 1) % SERIAL_RX_Q_DEPTH;
  if (next == serial_rx_q_tail) {
    serial_rx_q_tail = (serial_rx_q_tail + 1) % SERIAL_RX_Q_DEPTH; // Drop oldest if full
  }
  strncpy(serial_rx_q[serial_rx_q_head], line, SERIAL_RX_Q_MAX - 1);
  serial_rx_q[serial_rx_q_head][SERIAL_RX_Q_MAX - 1] = '\0';
  serial_rx_q_head = next;
  uint8_t wnext = (web_rx_q_head + 1) % SERIAL_RX_Q_DEPTH;
  if (wnext == web_rx_q_tail) {
    web_rx_q_tail = (web_rx_q_tail + 1) % SERIAL_RX_Q_DEPTH;
  }
  strncpy(web_rx_q[web_rx_q_head], line, SERIAL_RX_Q_MAX - 1);
  web_rx_q[web_rx_q_head][SERIAL_RX_Q_MAX - 1] = '\0';
  web_rx_q_head = wnext;

}

inline bool bridge_pop_rx_line(std::string &out) {
  SwdLock lock;
  if (serial_rx_q_tail == serial_rx_q_head) return false;
  out.assign(serial_rx_q[serial_rx_q_tail]);
  serial_rx_q_tail = (serial_rx_q_tail + 1) % SERIAL_RX_Q_DEPTH;
  return true;
}

inline void bridge_feed_rx_byte(uint8_t b) {
  if (b == 0x00 || b == '\r') return; // Drop turnaround break bytes & CR
  if (b == '\n') {
    if (serial_rx_accum_len > 0) {
      serial_rx_accum[serial_rx_accum_len] = '\0';
      bridge_push_rx_line(serial_rx_accum);
      serial_rx_accum_len = 0;
    }
  } else if (b >= 0x20 && b <= 0x7E) {
    if (serial_rx_accum_len < SERIAL_RX_Q_MAX - 1) {
      serial_rx_accum[serial_rx_accum_len++] = (char)b;
    }
  }
}

inline void bridge_1w_set_tx(gpio_num_t active_pin) {
  gpio_reset_pin(active_pin);
  gpio_set_level(active_pin, 1);
  gpio_set_direction(active_pin, GPIO_MODE_OUTPUT);
  gpio_set_drive_capability(active_pin, GPIO_DRIVE_CAP_0); // ~5mA soft drive (safe during turnaround)
  uart_set_pin(UART_NUM_1, active_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
}

inline void bridge_1w_set_rx(gpio_num_t active_pin) {
  gpio_reset_pin(active_pin);
  gpio_set_direction(active_pin, GPIO_MODE_INPUT);
  gpio_set_pull_mode(active_pin, GPIO_PULLUP_ONLY);
  uart_set_pin(UART_NUM_1, UART_PIN_NO_CHANGE, active_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  uart_flush_input(UART_NUM_1);
}

inline void bridge_set_mode(BridgeMode mode, uint32_t baud = 115200) {
  SwdLock lock;
  if (baud > 0) bridge_uart_baud = baud;

  // Always detach Dedicated GPIO bundle before touching UART/GPIO mux
  swd_dedic_deinit();

  if (uart_is_driver_installed(UART_NUM_1)) {
    uart_driver_delete(UART_NUM_1);
  }
  serial_rx_accum_len = 0;

  if (mode == BRIDGE_MODE_SWD) {
    swd_pins_init();
    bridge_mode      = BRIDGE_MODE_SWD;
    uart_mode_active = false;
    ESP_LOGI("swd", "Bridge mode -> SWD (Dedicated GPIO=%d)", (int)swd_dedic_active);
    return;
  }

  uart_config_t ucfg = {};
  ucfg.baud_rate  = (int)bridge_uart_baud;
  ucfg.data_bits  = UART_DATA_8_BITS;
  ucfg.parity     = UART_PARITY_DISABLE;
  ucfg.stop_bits  = UART_STOP_BITS_1;
  ucfg.flow_ctrl  = UART_HW_FLOWCTRL_DISABLE;
  ucfg.source_clk = UART_SCLK_DEFAULT; // Required on ESP32-C6 (ESP-IDF 5.x)

  uart_driver_install(UART_NUM_1, 512, 0, 0, nullptr, 0);
  uart_param_config(UART_NUM_1, &ucfg);

  if (mode == BRIDGE_MODE_UART_2WIRE) {
    gpio_reset_pin((gpio_num_t)pin_swdio);
    gpio_reset_pin((gpio_num_t)pin_swclk);
    // ESP TX -> SWDIO_PIN (Vape PA13 RX), ESP RX <- SWCLK_PIN (Vape PA14 TX)
    uart_set_pin(UART_NUM_1, (gpio_num_t)pin_swdio, (gpio_num_t)pin_swclk,
                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    uart_flush_input(UART_NUM_1);
  } else {
    gpio_num_t active_pin   = (mode == BRIDGE_MODE_UART_1W_CC1) ? (gpio_num_t)pin_swdio : (gpio_num_t)pin_swclk;
    gpio_num_t inactive_pin = (mode == BRIDGE_MODE_UART_1W_CC1) ? (gpio_num_t)pin_swclk : (gpio_num_t)pin_swdio;

    // Leave unused CC wire Hi-Z so vape's 5.1k pulldown holds it LOW (enables PA13^PA14 auto-detect)
    gpio_reset_pin(inactive_pin);
    gpio_set_direction(inactive_pin, GPIO_MODE_INPUT);
    gpio_set_pull_mode(inactive_pin, GPIO_FLOATING);

    // Idle active CC wire HIGH via UART TX
    bridge_1w_set_tx(active_pin);
  }

  bridge_mode      = mode;
  uart_mode_active = true;
  ESP_LOGI("swd", "Bridge mode -> %s (%lu baud)", bridge_mode_name(mode), (unsigned long)bridge_uart_baud);
}
inline bool swd_connect_and_init_dap();

// Float both CC lines for 900ms so vape's 5.1k pulldowns trigger 600ms 1-wire exit -> AF0 SWD
inline bool bridge_force_swd_release() {
  {
    SwdLock lock;
    swd_dedic_deinit();
    if (uart_is_driver_installed(UART_NUM_1)) {
      uart_driver_delete(UART_NUM_1);
    }
    gpio_reset_pin(pin_swdio);
    gpio_reset_pin(pin_swclk);
    gpio_set_direction(pin_swdio, GPIO_MODE_INPUT);
    gpio_set_direction(pin_swclk, GPIO_MODE_INPUT);
    gpio_set_pull_mode(pin_swdio, GPIO_FLOATING);
    gpio_set_pull_mode(pin_swclk, GPIO_FLOATING);
  }
  vTaskDelay(pdMS_TO_TICKS(900));
  bridge_set_mode(BRIDGE_MODE_SWD);
  bridge_mode_sync_needed = true;
  vTaskDelay(pdMS_TO_TICKS(30));
  return swd_connect_and_init_dap();
}


inline bool uart_enter_mode(uint32_t baud = 115200) {
  if (bridge_mode == BRIDGE_MODE_SWD) {
    bridge_set_mode(BRIDGE_MODE_UART_2WIRE, baud);
    bridge_mode_sync_needed = true;
  } else if (baud > 0 && bridge_uart_baud != baud) {
    bridge_set_mode((BridgeMode)bridge_mode, baud);
  }
  return uart_mode_active;
}


// Keep existing call sites (like swd_connect_and_init_dap) backwards-compatible
inline void uart_exit_to_swd() {
  if (bridge_mode != BRIDGE_MODE_SWD) {
    bridge_set_mode(BRIDGE_MODE_SWD);
    bridge_mode_sync_needed = true;
  }
}

// Drain background RX bytes in 2-wire mode (called periodically from ESPHome interval)
inline void bridge_poll_serial_rx() {
  if (bridge_mode != BRIDGE_MODE_UART_2WIRE) return;
  SwdLock lock;
  if (bridge_mode != BRIDGE_MODE_UART_2WIRE || !uart_is_driver_installed(UART_NUM_1)) return;

  uint8_t buf[64];
  int n = uart_read_bytes(UART_NUM_1, buf, sizeof(buf), 0);
  for (int i = 0; i < n; i++) {
    bridge_feed_rx_byte(buf[i]);
  }
}

// Works in Normal Serial, 1-Wire CC1, and 1-Wire CC2
inline bool bridge_send_serial(const std::string &msg, uint32_t rx_wait_ms = 180) {
  SwdLock lock;
  if (bridge_mode == BRIDGE_MODE_SWD || !uart_is_driver_installed(UART_NUM_1)) {
    ESP_LOGW("swd", "send_serial ignored: Bridge Mode is SWD");
    return false;
  }

  std::string payload = msg;
  if (payload.empty() || payload.back() != '\n') {
    payload.push_back('\n');
  }

  if (bridge_mode == BRIDGE_MODE_UART_2WIRE) {
    uart_write_bytes(UART_NUM_1, payload.data(), payload.size());
    uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(100));
    return true;
  }

  // 1-Wire Half-Duplex: TX -> wait shift-out -> flip to RX -> capture reply -> restore TX idle HIGH
  gpio_num_t active_pin = (bridge_mode == BRIDGE_MODE_UART_1W_CC1)
                              ? (gpio_num_t)pin_swdio
                              : (gpio_num_t)pin_swclk;

  uart_write_bytes(UART_NUM_1, payload.data(), payload.size());
  uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(100));

  bridge_1w_set_rx(active_pin);
  serial_rx_accum_len = 0;

  uint32_t elapsed  = 0;
  uint32_t idle_ms  = 0;
  bool     got_data = false;
  uint8_t  buf[64];

  while (elapsed < rx_wait_ms) {
    int n = uart_read_bytes(UART_NUM_1, buf, sizeof(buf), pdMS_TO_TICKS(5));
    elapsed += 5;
    if (n > 0) {
      for (int i = 0; i < n; i++) {
        if (buf[i] >= 0x20 && buf[i] <= 0x7E) got_data = true;
        bridge_feed_rx_byte(buf[i]);
      }
      idle_ms = 0;
    } else if (got_data) {
      idle_ms += 5;
      if (idle_ms >= 25) break; // Reply finished
    }
  }

  if (serial_rx_accum_len > 0) {
    serial_rx_accum[serial_rx_accum_len] = '\0';
    bridge_push_rx_line(serial_rx_accum);
    serial_rx_accum_len = 0;
  }

  // Restore idle HIGH so vape stays locked in 1-wire mode (doesn't trip 600ms unplug timeout)
  bridge_1w_set_tx(active_pin);
  return true;
}



inline size_t uart_read_available(char *out_buf, size_t max_len, uint32_t wait_ms = 20) {
  SwdLock lock;
  if (!uart_mode_active || out_buf == nullptr || max_len < 2) {
    if (out_buf && max_len > 0) out_buf[0] = '\0';
    return 0;
  }

  size_t total = 0;
  uint32_t elapsed = 0;
  while (total < max_len - 1) {
    int n = uart_read_bytes(SWD_SHARED_UART_NUM,
                            reinterpret_cast<uint8_t *>(out_buf + total),
                            max_len - 1 - total,
                            pdMS_TO_TICKS(10));
    if (n > 0) {
      total += (size_t)n;
      // If we got a complete line and no more bytes follow immediately, return promptly
      if (out_buf[total - 1] == '\n') {
        int more = uart_read_bytes(SWD_SHARED_UART_NUM,
                                   reinterpret_cast<uint8_t *>(out_buf + total),
                                   max_len - 1 - total,
                                   pdMS_TO_TICKS(15));
        if (more > 0) total += (size_t)more;
        break;
      }
    }
    elapsed += 10;
    if (elapsed >= wait_ms) break;
  }
  out_buf[total] = '\0';
  return total;
}

inline bool uart_send_command(const char *msg, size_t len, uint32_t baud, bool append_nl,
                              char *rx_out, size_t rx_max, uint32_t rx_wait_ms = 180) {
  SwdLock lock;
  if (!uart_enter_mode(baud)) return false;

  // Drain any stale RX noise before transmitting
  uart_flush_input(SWD_SHARED_UART_NUM);

  if (len > 0 && msg != nullptr) {
    uart_write_bytes(SWD_SHARED_UART_NUM, msg, len);
  }
  if (append_nl && (len == 0 || msg[len - 1] != '\n')) {
    const char nl = '\n';
    uart_write_bytes(SWD_SHARED_UART_NUM, &nl, 1);
  }
  uart_wait_tx_done(SWD_SHARED_UART_NUM, pdMS_TO_TICKS(150));

  if (rx_out != nullptr && rx_max > 1) {
    uart_read_available(rx_out, rx_max, rx_wait_ms);
  }
  return true;
}

inline void swd_write_bit(uint8_t bit) {
  swd_set_clk_dio(0, bit & 1U);
  swd_delay();
  swd_set_clk(1);
  swd_delay();
}

inline uint8_t swd_read_bit() {
  swd_set_clk(0);
  swd_delay();
  uint8_t bit = swd_dio_read();
  swd_set_clk(1);
  swd_delay();
  return bit;
}

inline void swd_clock_cycles(int count) {
  for (int i = 0; i < count; i++) {
    swd_set_clk(0);
    swd_delay();
    swd_set_clk(1);
    swd_delay();
  }
}

inline void swd_line_reset() {
  swd_dio_output();
  swd_set_dio(1);
  swd_clock_cycles(56);

  uint16_t seq = 0xE79E;
  for (int i = 0; i < 16; i++) {
    swd_write_bit((seq >> i) & 1U);
  }

  swd_set_dio(1);
  swd_clock_cycles(56);
  swd_set_dio(0);
  swd_clock_cycles(8);
  current_csw = 0;
}

// Non-recursive DP->ABORT sticky error clear (prevents STICKYERR from poisoning the bus)
inline void swd_clear_sticky_errors() {
  uint32_t abort_val = 0x0000001EUL;
  swd_dio_output();
  for (int i = 0; i < 8; i++) {
    swd_write_bit((SWD_DP_ABORT_W >> i) & 1U);
  }
  swd_dio_input();
  swd_clock_cycles(1);

  uint8_t ack = swd_read_bit() | (swd_read_bit() << 1) | (swd_read_bit() << 2);
  swd_clock_cycles(1);
  swd_dio_output();

  if (ack == 0x01) {
    uint8_t parity = 0;
    for (int i = 0; i < 32; i++) {
      uint8_t b = (abort_val >> i) & 1U;
      swd_write_bit(b);
      parity ^= b;
    }
    swd_write_bit(parity);
  }
  swd_set_dio(0);
  swd_clock_cycles(8);
}

inline uint8_t swd_transfer(uint8_t req_byte, uint32_t *data) {
  bool is_read = (req_byte >> 2) & 1U;

  for (int retries = 0; retries < 16; retries++) {
    swd_dio_output();

    for (int i = 0; i < 8; i++) {
      swd_write_bit((req_byte >> i) & 1U);
    }

    swd_dio_input();
    swd_clock_cycles(1);

    uint8_t ack = 0;
    ack |= (swd_read_bit() << 0);
    ack |= (swd_read_bit() << 1);
    ack |= (swd_read_bit() << 2);

    if (ack == 0x01) {
      swd_diag.ack_ok++;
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
        swd_dio_output();
        swd_set_dio(0);
        swd_clock_cycles(4);
        swd_set_dio(1);

        if (parity != rx_parity) {
          swd_diag.parity_err++;
          return 0xFF;
        }
        if (data) *data = val;
        return ack;
      } else {
        swd_clock_cycles(1);
        swd_dio_output();

        uint32_t val = data ? *data : 0;
        uint8_t parity = 0;
        for (int i = 0; i < 32; i++) {
          uint8_t b = (val >> i) & 1U;
          swd_write_bit(b);
          parity ^= b;
        }
        swd_write_bit(parity);
        swd_set_dio(0);
        swd_clock_cycles(4);
        swd_set_dio(1);
        return ack;
      }
    }

    if (ack == 0x02)      swd_diag.ack_wait++;
    else if (ack == 0x04) swd_diag.ack_fault++;
    else if (ack == 0x07) swd_diag.ack_no_ack_high++;
    else if (ack == 0x00) swd_diag.ack_no_ack_low++;
    else                  swd_diag.ack_other++;

    swd_clock_cycles(1);
    swd_dio_output();
    swd_set_dio(0);
    swd_clock_cycles(8);
    swd_set_dio(1);

    if (ack == 0x02) { // WAIT: progressive backoff while target HCLK completes transfer
      esp_rom_delay_us((!swd_use_dedic_gpio) ? 25 : ((retries < 4) ? 10 : 30));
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

// Safely step SWCLK from 500 kHz up to user-selected target speed with verification (Dedic GPIO mode)
inline void swd_try_stepup_speed() {
  if (!swd_use_dedic_gpio) {
    swd_active_speed = swd_target_speed;
    return;
  }
  SwdSpeedPreset target = (SwdSpeedPreset)swd_target_speed;
  if (target == SWD_SPEED_500K) {
    swd_active_speed = SWD_SPEED_500K;
    return;
  }
  swd_active_speed = target;
  uint32_t stat = 0;
  if (swd_transfer(SWD_DP_CTRL_STAT_R, &stat) != 0x01 || (stat & 0x000000A0UL) != 0UL) {
    // Signal integrity or target-clock mismatch: fall back cleanly to 500 kHz
    ESP_LOGW("swd", "SWD stepup to %s failed (stat=0x%08lX); falling back to 500 kHz",
             swd_speed_name(target), (unsigned long)stat);
    swd_active_speed = SWD_SPEED_500K;
    swd_clear_sticky_errors();
    current_csw = 0;
  }
}

inline void swd_diag_reset() {
  esp_err_t saved_err = swd_diag.last_dedic_err;
  memset(&swd_diag, 0, sizeof(swd_diag));
  swd_diag.last_dedic_err = saved_err;
}

inline uint8_t swd_sample_idle_dio() {
  swd_dio_input();
  esp_rom_delay_us(2);
  uint8_t lvl = swd_dio_read();
  swd_dio_output();
  return lvl;
}

inline bool swd_connect_and_init_dap() {
  SwdLock lock;
  if (uart_mode_active) {
    uart_exit_to_swd();
  }

  swd_diag_reset();
  swd_diag.dio_idle_before = swd_sample_idle_dio();

  // In Dedic GPIO mode, connect at safe 500 kHz first; in Legacy mode, use target timing directly
  swd_active_speed = swd_use_dedic_gpio ? SWD_SPEED_500K : (SwdSpeedPreset)swd_target_speed;

  uint32_t dpidr = 0;
  swd_line_reset();
  if (swd_transfer(SWD_DP_IDCODE_R, &dpidr) != 0x01) {
    // First SWCLK burst may have just woken target from STOP via EXTI14
    vTaskDelay(pdMS_TO_TICKS(25));
    swd_line_reset();
    if (swd_transfer(SWD_DP_IDCODE_R, &dpidr) != 0x01) {
      vTaskDelay(pdMS_TO_TICKS(25));
      swd_line_reset();
      if (swd_transfer(SWD_DP_IDCODE_R, &dpidr) != 0x01) {
        cached_dpidr = 0;
        swd_diag.dpidr          = 0;
        swd_diag.connected      = false;
        swd_diag.swclk_khz      = swd_active_khz();
        swd_diag.dio_idle_after = swd_sample_idle_dio();
        return false;
      }
    }
  }
  cached_dpidr   = dpidr;
  swd_diag.dpidr = dpidr;

  uint32_t abort_val = 0x0000001EUL;
  swd_transfer(SWD_DP_ABORT_W, &abort_val);

  uint32_t select_val = 0x00000000UL;
  swd_transfer(SWD_DP_SELECT_W, &select_val);

  uint32_t ctrl_val = 0x50000000UL;
  if (swd_transfer(SWD_DP_CTRL_STAT_W, &ctrl_val) != 0x01) {
    swd_diag.connected      = false;
    swd_diag.swclk_khz      = swd_active_khz();
    swd_diag.dio_idle_after = swd_sample_idle_dio();
    return false;
  }

  // Wait briefly for CDBGPWRUPACK & CSYSPWRUPACK
  for (int i = 0; i < 20; i++) {
    uint32_t stat = 0;
    if (swd_transfer(SWD_DP_CTRL_STAT_R, &stat) == 0x01 && (stat & 0xA0000000UL) == 0xA0000000UL) {
      break;
    }
    esp_rom_delay_us(100);
  }

  bool ok = swd_set_csw(CSW_SIZE_32BIT);
  if (ok && swd_use_dedic_gpio) {
    swd_try_stepup_speed();
  }
  swd_diag.connected      = ok;
  swd_diag.swclk_khz      = swd_active_khz();
  swd_diag.dio_idle_after = swd_sample_idle_dio();
  return ok;
}

inline bool swd_read_mem32(uint32_t address, uint32_t *out_val, bool reinit);

inline void swd_fill_hw_diag(SwdDiagStats &st) {
  st.clk_out_mask = swd_mask_clk;
  st.dio_out_mask = swd_mask_dio_out;
  st.dio_in_mask  = swd_mask_dio_in;
  st.clk_oen_sel  = (uint8_t)GPIO.func_out_sel_cfg[(uint32_t)pin_swclk].oen_sel;
  st.dio_oen_sel  = (uint8_t)GPIO.func_out_sel_cfg[(uint32_t)pin_swdio].oen_sel;
  st.clk_out_sel  = (uint16_t)GPIO.func_out_sel_cfg[(uint32_t)pin_swclk].out_sel;
  st.dio_out_sel  = (uint16_t)GPIO.func_out_sel_cfg[(uint32_t)pin_swdio].out_sel;
}

// Non-destructive SWDIO drive + tri-state sanity check (keeps SWCLK=0 so target SWD stays untouched).
// Verifies: drive 0 reads 0, drive 1 reads 1, and tri-stating after 0 vs after 1 yields the SAME
// passive wire state (z0 == z1), immediately catching a broken oen_sel == 0 stuck-driving bug!
inline void swd_run_dedic_loopback_check(SwdDiagStats &st) {
  st.loop_checked = true;
  swd_set_clk(0);

  // 1. Drive LOW -> read back 0, then tri-state -> read z0
  swd_dio_output();
  swd_set_dio(0);
  esp_rom_delay_us(2);
  st.loop_lo = swd_dio_read();
  swd_dio_input();
  esp_rom_delay_us(5);
  st.loop_z0 = swd_dio_read();

  // 2. Drive HIGH -> read back 1, then tri-state -> read z1
  swd_dio_output();
  swd_set_dio(1);
  esp_rom_delay_us(2);
  st.loop_hi = swd_dio_read();
  swd_dio_input();
  esp_rom_delay_us(5);
  st.loop_z1 = swd_dio_read();

  // Restore idle SWDIO output HIGH
  swd_dio_output();
  swd_set_dio(1);

  st.loop_ok = (st.loop_lo == 0U) && (st.loop_hi == 1U) && (st.loop_z0 == st.loop_z1);
}

// Non-destructive DAP connect + DPIDR + N32G031 DBGMCU_ID (0x1FFFF508) diagnostic probe
inline SwdDiagStats swd_run_probe() {
  SwdLock lock;
  bool run_loop = (swd_use_dedic_gpio && !uart_mode_active);
  SwdDiagStats loop_tmp = {};
  if (run_loop) {
    swd_run_dedic_loopback_check(loop_tmp);
  }

  bool ok = swd_connect_and_init_dap();
  uint32_t chip_id = 0;
  bool cid_ok = false;
  if (ok) {
    cid_ok = swd_read_mem32(N32_DBGMCU_ID_ADDR, &chip_id, false);
  }
  swd_diag.connected      = ok;
  swd_diag.chip_id        = cid_ok ? chip_id : 0UL;
  swd_diag.chip_id_ok     = cid_ok;
  swd_diag.swclk_khz      = swd_active_khz();
  swd_diag.dio_idle_after = swd_sample_idle_dio();
  swd_fill_hw_diag(swd_diag);
  if (run_loop) {
    swd_diag.loop_checked = true;
    swd_diag.loop_ok      = loop_tmp.loop_ok;
    swd_diag.loop_lo      = loop_tmp.loop_lo;
    swd_diag.loop_hi      = loop_tmp.loop_hi;
    swd_diag.loop_z0      = loop_tmp.loop_z0;
    swd_diag.loop_z1      = loop_tmp.loop_z1;
  }

  if (ok) {
    ESP_LOGI("swd",
             "PROBE OK [%s/%s %lukHz] DPIDR=0x%08lX CHIP_ID=0x%08lX(%s) ACK(ok=%lu wait=%lu flt=%lu hi=%lu lo=%lu par=%lu) DIO(%u->%u) "
             "HW(out=0x%lX/0x%lX in=0x%lX oen=%u/%u sel=%u/%u) LOOP=%s(lo=%u,hi=%u,z=%u/%u)",
             swd_backend_name(), spi_loader_name(), (unsigned long)swd_diag.swclk_khz,
             (unsigned long)swd_diag.dpidr, (unsigned long)swd_diag.chip_id, cid_ok ? "OK" : "ERR",
             (unsigned long)swd_diag.ack_ok, (unsigned long)swd_diag.ack_wait,
             (unsigned long)swd_diag.ack_fault, (unsigned long)swd_diag.ack_no_ack_high,
             (unsigned long)swd_diag.ack_no_ack_low, (unsigned long)swd_diag.parity_err,
             (unsigned)swd_diag.dio_idle_before, (unsigned)swd_diag.dio_idle_after,
             (unsigned long)swd_diag.clk_out_mask, (unsigned long)swd_diag.dio_out_mask,
             (unsigned long)swd_diag.dio_in_mask,
             (unsigned)swd_diag.clk_oen_sel, (unsigned)swd_diag.dio_oen_sel,
             (unsigned)swd_diag.clk_out_sel, (unsigned)swd_diag.dio_out_sel,
             swd_diag.loop_checked ? (swd_diag.loop_ok ? "OK" : "FAIL") : "SKIP",
             (unsigned)swd_diag.loop_lo, (unsigned)swd_diag.loop_hi,
             (unsigned)swd_diag.loop_z0, (unsigned)swd_diag.loop_z1);
  } else {
    ESP_LOGW("swd",
             "PROBE FAIL [%s/%s %lukHz] DPIDR=0x%08lX ACK(ok=%lu wait=%lu flt=%lu hi=%lu lo=%lu oth=%lu par=%lu) DIO(%u->%u) "
             "HW(out=0x%lX/0x%lX in=0x%lX oen=%u/%u sel=%u/%u) LOOP=%s(lo=%u,hi=%u,z=%u/%u)",
             swd_backend_name(), spi_loader_name(), (unsigned long)swd_diag.swclk_khz,
             (unsigned long)swd_diag.dpidr,
             (unsigned long)swd_diag.ack_ok, (unsigned long)swd_diag.ack_wait,
             (unsigned long)swd_diag.ack_fault, (unsigned long)swd_diag.ack_no_ack_high,
             (unsigned long)swd_diag.ack_no_ack_low, (unsigned long)swd_diag.ack_other,
             (unsigned long)swd_diag.parity_err,
             (unsigned)swd_diag.dio_idle_before, (unsigned)swd_diag.dio_idle_after,
             (unsigned long)swd_diag.clk_out_mask, (unsigned long)swd_diag.dio_out_mask,
             (unsigned long)swd_diag.dio_in_mask,
             (unsigned)swd_diag.clk_oen_sel, (unsigned)swd_diag.dio_oen_sel,
             (unsigned)swd_diag.clk_out_sel, (unsigned)swd_diag.dio_out_sel,
             swd_diag.loop_checked ? (swd_diag.loop_ok ? "OK" : "FAIL") : "SKIP",
             (unsigned)swd_diag.loop_lo, (unsigned)swd_diag.loop_hi,
             (unsigned)swd_diag.loop_z0, (unsigned)swd_diag.loop_z1);
  }
  return swd_diag;
}

// One-click recovery: switch to UART -> flush line -> send !SWD -> switch back to SWD -> verify DPIDR
inline bool uart_recover_to_swd(uint32_t baud, char *reply_buf, size_t reply_max) {
  SwdLock lock;
  if (reply_buf && reply_max > 0) reply_buf[0] = '\0';

  if (uart_enter_mode(baud)) {
    // Flush any partial line noise sitting in the N32G031 RX line buffer
    const char flush_nl = '\n';
    uart_write_bytes(SWD_SHARED_UART_NUM, &flush_nl, 1);
    uart_wait_tx_done(SWD_SHARED_UART_NUM, pdMS_TO_TICKS(50));
    vTaskDelay(pdMS_TO_TICKS(35));
    uart_flush_input(SWD_SHARED_UART_NUM);

    // Send !SWD RPC command to release PA13/PA14 back to AF0 SWD
    const char *cmd = "!SWD\n";
    uart_write_bytes(SWD_SHARED_UART_NUM, cmd, 5);
    uart_wait_tx_done(SWD_SHARED_UART_NUM, pdMS_TO_TICKS(100));

    if (reply_buf && reply_max > 1) {
      uart_read_available(reply_buf, reply_max, 220);
    } else {
      vTaskDelay(pdMS_TO_TICKS(50));
    }

    uart_exit_to_swd();
    vTaskDelay(pdMS_TO_TICKS(25));
  }

  // Attempt SWD DAP connect (retry once to let PA13/PA14 AF0 settle)
  if (swd_connect_and_init_dap()) return true;
  vTaskDelay(pdMS_TO_TICKS(30));
  return swd_connect_and_init_dap();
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
      if (offset < len) taskYIELD();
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
      if (offset < len) taskYIELD();
    }
  }

  while (offset < len) {
    if (!swd_write_mem8(addr + offset, buf[offset], false)) return false;
    offset++;
  }
  return true;
}
static uint32_t cached_rtc_mb_addr = 0;

inline bool bridge_sync_rtc(uint8_t yr, uint8_t mo, uint8_t day,
                            uint8_t hr, uint8_t mn, uint8_t sc, uint8_t wd,
                            const char **via_out = nullptr) {
  if (bridge_mode != BRIDGE_MODE_SWD) {
    char cmd[64];
    snprintf(cmd, sizeof(cmd), "!TIME %u %u %u %u %u %u %u",
             yr, mo, day, hr, mn, sc, wd);
    if (via_out) *via_out = "Serial";
    return bridge_send_serial(std::string(cmd), 200);
  }

  SwdLock lock;
  if (!swd_connect_and_init_dap()) return false;

  // Verify cached mailbox address or scan first 6 KB of SRAM for "RTCSYNC!"
  bool found = false;
  if (cached_rtc_mb_addr >= 0x20000000UL && cached_rtc_mb_addr <= 0x20001FF0UL) {
    uint32_t m0 = 0, m1 = 0;
    if (swd_read_mem32(cached_rtc_mb_addr, &m0, false) &&
        swd_read_mem32(cached_rtc_mb_addr + 4, &m1, false) &&
        m0 == 0x53435452UL && m1 == 0x21434E59UL) {
      found = true;
    }
  }

  if (!found) {
    uint8_t buf[512];
    for (uint32_t base = 0x20000000UL; base < 0x20001800UL && !found; base += sizeof(buf)) {
      if (!swd_read_block(base, buf, sizeof(buf), false)) break;
      for (size_t off = 0; off + 16 <= sizeof(buf); off += 4) {
        uint32_t m0, m1;
        memcpy(&m0, &buf[off], 4);
        memcpy(&m1, &buf[off + 4], 4);
        if (m0 == 0x53435452UL && m1 == 0x21434E59UL) {
          cached_rtc_mb_addr = base + (uint32_t)off;
          found = true;
          break;
        }
      }
    }
  }

  if (!found) return false;
  uint8_t payload[8] = { yr, mo, day, hr, mn, sc, wd, 1U };
  if (via_out) *via_out = "SWD";
  return swd_write_block(cached_rtc_mb_addr + 8, payload, sizeof(payload), false);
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
  if (uart_mode_active) {
    uart_exit_to_swd();
  }
  spi_loader_running        = false;
  spi_loader_loaded         = false;
  spi_loader_active_is_fast = false;
  keep_wdt_fed              = false;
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

  swd_write_mem32(N32_IWDG_KEY_ADDR, 0x0000AAAAUL, false);

  swd_write_mem32(N32_IWDG_KEY_ADDR, 0x00005555UL, false);
  for (int i = 0; i < 40; i++) {
    uint32_t sts = 0;
    if (swd_read_mem32(N32_IWDG_STS_ADDR, &sts, false) && (sts & 0x01) == 0) break;
    esp_rom_delay_us(200);
  }
  swd_write_mem32(N32_IWDG_PREDIV_ADDR, 0x00000006UL, false);

  swd_write_mem32(N32_IWDG_KEY_ADDR, 0x00005555UL, false);
  for (int i = 0; i < 40; i++) {
    uint32_t sts = 0;
    if (swd_read_mem32(N32_IWDG_STS_ADDR, &sts, false) && (sts & 0x02) == 0) break;
    esp_rom_delay_us(200);
  }
  swd_write_mem32(N32_IWDG_RELV_ADDR, 0x00000FFFUL, false);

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
    if (keep_wdt_fed && !remote_debugger_active && !uart_mode_active) {
      SwdLock lock;
      if (swd_connect_and_init_dap()) {
        swd_write_mem32(N32_IWDG_KEY_ADDR, 0x0000AAAAUL, false);
      }
    }
  }
}

// --- Legacy 156-Byte SRAM SPI Mode-0 Loader (Exact Restored Known-Good Default) ---

inline bool spi_legacy_config_gpio_pins(bool swap_miso_mosi) {
  SwdLock lock;
  uint32_t apb2 = 0;
  if (!swd_read_mem32(N32_RCC_APB2PCLKEN_ADDR, &apb2, false)) return false;
  if (!swd_write_mem32(N32_RCC_APB2PCLKEN_ADDR, apb2 | 0x0000000CUL, false)) return false;

  uint32_t pb_mode = 0, pb_otype = 0;
  if (!swd_read_mem32(N32_GPIOB_BASE + N32_GPIO_PMODE_OFF,  &pb_mode,  false)) return false;
  if (!swd_read_mem32(N32_GPIOB_BASE + N32_GPIO_POTYPE_OFF, &pb_otype, false)) return false;
  pb_mode  = (pb_mode  & ~0x00000300UL) | 0x00000100UL;
  pb_otype = (pb_otype & ~0x00000010UL);
  if (!swd_write_mem32(N32_GPIOB_BASE + N32_GPIO_PMODE_OFF,  pb_mode,  false)) return false;
  if (!swd_write_mem32(N32_GPIOB_BASE + N32_GPIO_POTYPE_OFF, pb_otype, false)) return false;
  if (!swd_write_mem32(N32_GPIOB_BASE + N32_GPIO_PBC_OFF,    (1UL << 4), false)) return false;

  uint32_t pa_mode = 0, pa_otype = 0, pa_pupd = 0;
  if (!swd_read_mem32(N32_GPIOA_BASE + N32_GPIO_PMODE_OFF,  &pa_mode,  false)) return false;
  if (!swd_read_mem32(N32_GPIOA_BASE + N32_GPIO_POTYPE_OFF, &pa_otype, false)) return false;
  if (!swd_read_mem32(N32_GPIOA_BASE + N32_GPIO_PUPD_OFF,   &pa_pupd,  false)) return false;

  pa_mode &= ~0x03FF0000UL;
  pa_pupd &= ~0x00F00000UL;
  if (!swap_miso_mosi) {
    pa_mode |= 0x01450000UL;
    pa_pupd |= 0x00100000UL;
    pa_otype &= ~0x00001B00UL;
  } else {
    pa_mode |= 0x01150000UL;
    pa_pupd |= 0x00400000UL;
    pa_otype &= ~0x00001700UL;
  }

  if (!swd_write_mem32(N32_GPIOA_BASE + N32_GPIO_PMODE_OFF,  pa_mode,  false)) return false;
  if (!swd_write_mem32(N32_GPIOA_BASE + N32_GPIO_POTYPE_OFF, pa_otype, false)) return false;
  if (!swd_write_mem32(N32_GPIOA_BASE + N32_GPIO_PUPD_OFF,   pa_pupd,  false)) return false;

  uint32_t mosi_bit = swap_miso_mosi ? (1UL << 10) : (1UL << 11);
  if (!swd_write_mem32(N32_GPIOA_BASE + N32_GPIO_PBSC_OFF, (1UL << 8) | (1UL << 12), false)) return false;
  if (!swd_write_mem32(N32_GPIOA_BASE + N32_GPIO_PBC_OFF,  (1UL << 9) | mosi_bit,    false)) return false;

  uint32_t miso_bit = swap_miso_mosi ? (1UL << 11) : (1UL << 10);
  uint32_t pin_cfg[5] = { (1UL << 8), (1UL << 9), mosi_bit, miso_bit, N32_GPIOA_BASE };
  return swd_write_block(SRAM_LEGACY_MB_ADDR + 0x14, reinterpret_cast<const uint8_t *>(pin_cfg), sizeof(pin_cfg), false);
}

inline bool spi_legacy_loader_xfer(const uint8_t *tx1, uint32_t tx1_len,
                                   uint32_t tx2_len, uint32_t rx_len,
                                   uint32_t data_ptr = SRAM_LEGACY_BUF_ADDR,
                                   uint32_t timeout_ms = 2000) {
  SwdLock lock;
  if (!spi_loader_running || tx1_len > 16) return false;

  if (tx1_len > 0 && tx1 != nullptr) {
    if (!swd_write_block(SRAM_LEGACY_TX1_ADDR, tx1, tx1_len, false)) return false;
  }

  uint32_t mb_params[4] = { tx1_len, tx2_len, rx_len, data_ptr };
  if (!swd_write_block(SRAM_LEGACY_MB_ADDR + 0x04, reinterpret_cast<const uint8_t *>(mb_params), sizeof(mb_params), false)) {
    return false;
  }

  if (!swd_write_mem32(SRAM_LEGACY_MB_ADDR, 1UL, false)) return false;

  uint32_t loops = timeout_ms * 5;
  for (uint32_t i = 0; i < loops; i++) {
    uint32_t cmd = 1;
    if (!swd_read_mem32(SRAM_LEGACY_MB_ADDR, &cmd, false)) return false;
    if (cmd == 0) return true;
    esp_rom_delay_us(200);
  }
  return false;
}

inline bool spi_legacy_read_jedec(uint32_t *out_id) {
  uint8_t wake_cmd = 0xAB;
  if (!spi_legacy_loader_xfer(&wake_cmd, 1, 0, 0)) return false;
  vTaskDelay(pdMS_TO_TICKS(2));

  uint8_t id_cmd = 0x9F;
  if (!spi_legacy_loader_xfer(&id_cmd, 1, 0, 3, SRAM_LEGACY_SCRATCH_ADDR)) return false;

  uint8_t id_bytes[4] = {0};
  if (!swd_read_block(SRAM_LEGACY_SCRATCH_ADDR, id_bytes, 4, false)) return false;
  *out_id = ((uint32_t)id_bytes[0] << 16) | ((uint32_t)id_bytes[1] << 8) | id_bytes[2];
  return true;
}

inline bool spi_legacy_loader_boot(uint32_t *out_jedec = nullptr, uint32_t *out_size = nullptr) {
  SwdLock lock;
  keep_wdt_fed        = false;
  spi_erased_64k_mask = 0ULL;
  if (!n32_disarm_and_stretch_watchdog(false)) return false;

  uint32_t zero_mb[5] = { 0, 0, 0, 0, SRAM_LEGACY_BUF_ADDR };
  if (!swd_write_block(SRAM_LEGACY_MB_ADDR, reinterpret_cast<const uint8_t *>(zero_mb), sizeof(zero_mb), false)) return false;
  if (!swd_write_block(SRAM_LEGACY_CODE_ADDR, reinterpret_cast<const uint8_t *>(SPI_SRAM_LOADER_LEGACY), sizeof(SPI_SRAM_LOADER_LEGACY), false)) return false;

  if (!spi_legacy_config_gpio_pins(false)) return false;
  vTaskDelay(pdMS_TO_TICKS(15));

  if (!swd_write_core_reg(20, 0x00000001UL)) return false;
  if (!swd_write_core_reg(13, SRAM_LEGACY_STACK_TOP)) return false;
  if (!swd_write_core_reg(17, SRAM_LEGACY_STACK_TOP)) return false;
  if (!swd_write_core_reg(15, SRAM_LEGACY_CODE_ADDR)) return false;
  if (!swd_write_core_reg(16, 0x01000000UL)) return false;

  if (!swd_write_mem32(CORTEX_M_DHCSR_ADDR, CORTEX_M_DHCSR_RUN, false)) return false;
  spi_loader_running        = true;
  spi_loader_loaded         = true;
  spi_loader_active_is_fast = false;
  spi_pins_swapped          = false;
  spi_pll_48m               = false;
  spi_hw_spi2               = false;
  spi_clock_mhz             = 0;

  uint32_t jedec = 0;
  if (!spi_legacy_read_jedec(&jedec)) {
    spi_loader_running = false;
    spi_loader_loaded  = false;
    return false;
  }

  if (jedec == 0x000000UL || jedec == 0xFFFFFFUL) {
    ESP_LOGW("swd", "Legacy 156B JEDEC=0x%06lX on PA10=MISO/PA11=MOSI; retrying swapped...", (unsigned long)jedec);
    if (spi_legacy_config_gpio_pins(true)) {
      spi_pins_swapped = true;
      spi_legacy_read_jedec(&jedec);
    }
  }

  cached_jedec_id = jedec;
  uint8_t cap_code = jedec & 0xFF;
  if (cap_code >= 0x11 && cap_code <= 0x19) {
    cached_spi_size = (1UL << cap_code);
  } else {
    cached_spi_size = 4194304UL;
  }

  if (out_jedec) *out_jedec = cached_jedec_id;
  if (out_size)  *out_size  = cached_spi_size;
  ESP_LOGI("swd", "Legacy 156B SRAM SPI Loader Active! JEDEC=0x%06lX, Size=%lu B, Swapped=%d",
           (unsigned long)cached_jedec_id, (unsigned long)cached_spi_size, (int)spi_pins_swapped);
  if (jedec == 0x000000UL || jedec == 0xFFFFFFUL) {
    spi_loader_running = false;
    spi_loader_loaded  = false;
    return false;
  }
  return true;
}

inline bool spi_legacy_wait_wip(uint32_t timeout_ms = 2000) {
  uint8_t rdsr_cmd = 0x05;
  for (uint32_t i = 0; i < timeout_ms; i++) {
    if (!spi_legacy_loader_xfer(&rdsr_cmd, 1, 0, 1, SRAM_LEGACY_SCRATCH_ADDR)) return false;
    uint8_t sr = 0xFF;
    if (!swd_read_mem8(SRAM_LEGACY_SCRATCH_ADDR, &sr, false)) return false;
    if ((sr & 0x01) == 0) return true;
    vTaskDelay(pdMS_TO_TICKS(1));
  }
  return false;
}

inline bool spi_legacy_write_enable() {
  uint8_t wren_cmd = 0x06;
  return spi_legacy_loader_xfer(&wren_cmd, 1, 0, 0);
}

inline bool spi_legacy_read_sector(uint32_t spi_addr, uint8_t *out_buf, uint32_t len) {
  SwdLock lock;
  if (!spi_loader_running || len > 4096) return false;
  uint8_t cmd[4] = {
    0x03,
    (uint8_t)((spi_addr >> 16) & 0xFF),
    (uint8_t)((spi_addr >>  8) & 0xFF),
    (uint8_t)( spi_addr        & 0xFF)
  };
  if (!spi_legacy_loader_xfer(cmd, 4, 0, len, SRAM_LEGACY_BUF_ADDR)) return false;
  return swd_read_block(SRAM_LEGACY_BUF_ADDR, out_buf, len, false);
}

inline bool spi_legacy_write_sector_robust(uint32_t spi_addr, const uint8_t *data, uint32_t len, const char **err_out = nullptr) {
  for (int attempt = 0; attempt < 3; attempt++) {
    if (attempt > 0) {
      ESP_LOGW("swd", "Legacy 156B retrying SPI sector 0x%06lX (attempt %d/3)...", (unsigned long)spi_addr, attempt + 1);
      swd_connect_and_init_dap();
      vTaskDelay(pdMS_TO_TICKS(15));
      uint32_t mb_cmd = 1;
      if (!spi_loader_running || !swd_read_mem32(SRAM_LEGACY_MB_ADDR, &mb_cmd, false) || mb_cmd != 0) {
        ESP_LOGW("swd", "Re-booting Legacy 156B SRAM SPI loader after SWD glitch...");
        if (!spi_legacy_loader_boot()) {
          if (err_out) *err_out = "ERR_LOADER_REBOOT";
          continue;
        }
      }
    }

    SwdLock lock;
    if (!spi_loader_running || len == 0 || len > 4096) {
      if (err_out) *err_out = "ERR_LOADER_INACTIVE";
      continue;
    }

    // 1. Upload 4KB sector into target SRAM
    if (!swd_write_block(SRAM_LEGACY_BUF_ADDR, data, len, false)) {
      if (!swd_write_block(SRAM_LEGACY_BUF_ADDR, data, len, true)) {
        if (err_out) *err_out = "ERR_SWD_SRAM_WR";
        continue;
      }
    }

    // 2. Erase 4KB sector (0x20)
    uint8_t erase_cmd[4] = {
      0x20,
      (uint8_t)((spi_addr >> 16) & 0xFF),
      (uint8_t)((spi_addr >>  8) & 0xFF),
      (uint8_t)( spi_addr        & 0xFF)
    };
    if (!spi_legacy_write_enable() || !spi_legacy_loader_xfer(erase_cmd, 4, 0, 0) || !spi_legacy_wait_wip(1500)) {
      if (err_out) *err_out = "ERR_SPI_ERASE";
      continue;
    }

    // 3. Program non-0xFF 256B pages (0x02)
    bool prog_ok = true;
    for (uint32_t off = 0; off < len; off += 256) {
      uint32_t plen = (len - off >= 256) ? 256 : (len - off);
      bool all_ff = true;
      for (uint32_t j = 0; j < plen; j++) {
        if (data[off + j] != 0xFF) { all_ff = false; break; }
      }
      if (all_ff) continue;

      uint32_t p_addr = spi_addr + off;
      uint8_t prog_cmd[4] = {
        0x02,
        (uint8_t)((p_addr >> 16) & 0xFF),
        (uint8_t)((p_addr >>  8) & 0xFF),
        (uint8_t)( p_addr        & 0xFF)
      };
      if (!spi_legacy_write_enable() ||
          !spi_legacy_loader_xfer(prog_cmd, 4, plen, 0, SRAM_LEGACY_BUF_ADDR + off) ||
          !spi_legacy_wait_wip(300)) {
        prog_ok = false;
        break;
      }
    }

    if (!prog_ok) {
      if (err_out) *err_out = "ERR_SPI_PROG";
      continue;
    }

    return true;
  }
  return false;
}

// --- Upgraded N32G031 SRAM-Resident External 4MB SPI Flash Driver (v2 / "RAZ2" Fast Ping-Pong) ---
// Uses 48 MHz on-chip PLL + 12 MHz hardware SPI2 (with swapped-pin fallback),
// on-chip multi-page programming + WIP polling, 64 KB Block Erase (0xD8), and
// ping-pong double buffering across Buffer A (0x20000600) & Buffer B (0x20000E00).

inline bool spi_can_use_64k_erase(uint32_t block_addr, uint32_t region_end, bool preserve_settings) {
  if ((block_addr & (SPI_FLASH_BLOCK_64K - 1UL)) != 0UL) return false;
  if (block_addr >= SPI_FLASH_TOTAL_SIZE) return false;
  if (block_addr + SPI_FLASH_BLOCK_64K > region_end) return false;
  // Strictly never issue 0xD8 over 0x3F0000..0x3FFFFF when preserving 0x3FF000 (SET1/SNK1)
  if (preserve_settings && block_addr == SPI_PRESERVED_BLOCK_ADDR) return false;
  return true;
}

inline bool spi_loader_wait_done(uint32_t timeout_ms = 3000, uint32_t *status_out = nullptr) {
  SwdLock lock;
  if (!spi_loader_running) return false;

  // Fast tight polling for short SPI2 read/program ops (< 2 ms), then yield-friendly polling
  for (uint32_t i = 0; i < 40; i++) {
    uint32_t cmd = 1;
    if (!swd_read_mem32(SRAM_LOADER_MB_ADDR, &cmd, false)) return false;
    if (cmd == SPI_LOADER_CMD_NONE) {
      uint32_t st = 0;
      if (!swd_read_mem32(SRAM_LOADER_MB_ADDR + 0x04UL, &st, false)) return false;
      if (status_out) *status_out = st;
      return (st == 0UL);
    }
    esp_rom_delay_us(50);
  }

  uint32_t loops = timeout_ms * 2;
  for (uint32_t i = 0; i < loops; i++) {
    uint32_t cmd = 1;
    if (!swd_read_mem32(SRAM_LOADER_MB_ADDR, &cmd, false)) return false;
    if (cmd == SPI_LOADER_CMD_NONE) {
      uint32_t st = 0;
      if (!swd_read_mem32(SRAM_LOADER_MB_ADDR + 0x04UL, &st, false)) return false;
      if (status_out) *status_out = st;
      return (st == 0UL);
    }
    if ((i & 3U) == 0U) vTaskDelay(pdMS_TO_TICKS(1));
    else esp_rom_delay_us(250);
  }
  return false;
}

inline bool spi_loader_start_cmd(uint32_t cmd, uint32_t spi_addr = 0,
                                 uint32_t buf_addr = SRAM_LOADER_BUFA_ADDR, uint32_t len = 0) {
  SwdLock lock;
  if (!spi_loader_running) return false;
  uint32_t params[3] = { spi_addr, buf_addr, len };
  if (!swd_write_block(SRAM_LOADER_MB_ADDR + 0x08UL,
                       reinterpret_cast<const uint8_t *>(params), sizeof(params), false)) {
    return false;
  }
  return swd_write_mem32(SRAM_LOADER_MB_ADDR, cmd, false);
}

inline bool spi_loader_exec_cmd(uint32_t cmd, uint32_t spi_addr = 0,
                                uint32_t buf_addr = SRAM_LOADER_BUFA_ADDR, uint32_t len = 0,
                                uint32_t timeout_ms = 3000, uint32_t *status_out = nullptr) {
  if (!spi_loader_start_cmd(cmd, spi_addr, buf_addr, len)) return false;
  return spi_loader_wait_done(timeout_ms, status_out);
}

inline bool spi_v2_loader_boot(uint32_t *out_jedec = nullptr, uint32_t *out_size = nullptr) {
  SwdLock lock;
  keep_wdt_fed        = false;
  spi_erased_64k_mask = 0ULL;
  if (!n32_disarm_and_stretch_watchdog(false)) return false;

  // Clear mailbox (including magic) and upload v2 SRAM loader code to 0x20000000
  uint32_t zero_mb[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
  if (!swd_write_block(SRAM_LOADER_MB_ADDR, reinterpret_cast<const uint8_t *>(zero_mb), sizeof(zero_mb), false)) return false;
  if (!swd_write_block(SRAM_LOADER_CODE_ADDR, SRAM_LOADER_CODE, sizeof(SRAM_LOADER_CODE), false)) return false;

  // Point Cortex-M0 PC=0x20000000, SP=0x20002000, PRIMASK=1, xPSR=Thumb
  if (!swd_write_core_reg(20, 0x00000001UL)) return false;
  if (!swd_write_core_reg(13, SRAM_LOADER_STACK_TOP)) return false;
  if (!swd_write_core_reg(17, SRAM_LOADER_STACK_TOP)) return false;
  if (!swd_write_core_reg(15, SRAM_LOADER_CODE_ADDR)) return false;
  if (!swd_write_core_reg(16, 0x01000000UL)) return false;

  if (!swd_write_mem32(CORTEX_M_DHCSR_ADDR, CORTEX_M_DHCSR_RUN, false)) return false;
  spi_loader_running        = true;
  spi_loader_loaded         = true;
  spi_loader_active_is_fast = true;

  // Wait for loader live handshake ("RAZ2")
  bool alive = false;
  for (int i = 0; i < 100; i++) {
    uint32_t magic = 0;
    if (swd_read_mem32(SRAM_LOADER_MB_ADDR + 0x1CUL, &magic, false) && magic == SRAM_LOADER_V2_MAGIC) {
      alive = true;
      break;
    }
    vTaskDelay(pdMS_TO_TICKS(1));
  }
  if (!alive) {
    ESP_LOGE("swd", "SRAM SPI Loader v2 failed live handshake");
    spi_loader_running = false;
    spi_loader_loaded  = false;
    return false;
  }

  // Run on-chip CMD_INIT: 48 MHz PLL + 12 MHz hardware SPI2 (auto swapped fallback) + JEDEC probe
  uint32_t status = 0;
  if (!spi_loader_exec_cmd(SPI_LOADER_CMD_INIT, 0, SRAM_LOADER_BUFA_ADDR, 0, 2000, &status)) {
    ESP_LOGW("swd", "SRAM SPI Loader CMD_INIT returned status=%lu", (unsigned long)status);
  }

  uint32_t results[2] = { 0, 0 };
  if (!swd_read_block(SRAM_LOADER_MB_ADDR + 0x14UL, reinterpret_cast<uint8_t *>(results), sizeof(results), false)) {
    spi_loader_running = false;
    spi_loader_loaded  = false;
    return false;
  }

  uint32_t jedec = results[0];
  uint32_t flags = results[1];
  spi_pll_48m      = (flags & 0x01UL) != 0UL;
  spi_hw_spi2      = (flags & 0x02UL) != 0UL;
  spi_pins_swapped = (flags & 0x04UL) != 0UL;
  spi_clock_mhz    = (uint8_t)((flags >> 8) & 0xFFUL);

  // Target is now running at 48 MHz PLL: re-attempt target SWD clock speed stepup (Dedic GPIO mode)
  if (spi_pll_48m && swd_use_dedic_gpio) {
    swd_try_stepup_speed();
  }

  cached_jedec_id = jedec;
  uint8_t cap_code = jedec & 0xFF;
  if (cap_code >= 0x11 && cap_code <= 0x19) {
    cached_spi_size = (1UL << cap_code);
  } else {
    cached_spi_size = 4194304UL;
  }

  if (out_jedec) *out_jedec = cached_jedec_id;
  if (out_size)  *out_size  = cached_spi_size;
  ESP_LOGI("swd", "SRAM SPI Loader v2 Active! JEDEC=0x%06lX, Size=%lu B, PLL48=%d, HW_SPI2=%d (%u MHz), Swapped=%d, SWD=%s",
           (unsigned long)cached_jedec_id, (unsigned long)cached_spi_size,
           (int)spi_pll_48m, (int)spi_hw_spi2, (unsigned)spi_clock_mhz,
           (int)spi_pins_swapped, swd_speed_name((SwdSpeedPreset)swd_active_speed));
  if (jedec == 0x000000UL || jedec == 0xFFFFFFUL) {
    spi_loader_running = false;
    spi_loader_loaded  = false;
    return false;
  }
  return true;
}

// Ping-pong double-buffered SPI read (v2 loader)
inline bool spi_v2_read_sector(uint32_t spi_addr, uint8_t *out_buf, uint32_t len) {
  SwdLock lock;
  if (!spi_loader_running || len == 0 || out_buf == nullptr) return false;

  uint32_t off = 0;
  uint32_t cur_buf = SRAM_LOADER_BUFA_ADDR;
  uint32_t nxt_buf = SRAM_LOADER_BUFB_ADDR;

  uint32_t first_len = (len > SRAM_LOADER_BUF_SIZE) ? SRAM_LOADER_BUF_SIZE : len;
  if (!spi_loader_start_cmd(SPI_LOADER_CMD_READ_BUF, spi_addr, cur_buf, first_len)) return false;

  while (off < len) {
    uint32_t cur_len = ((len - off) > SRAM_LOADER_BUF_SIZE) ? SRAM_LOADER_BUF_SIZE : (len - off);
    if (!spi_loader_wait_done(1500)) return false;

    uint32_t next_off = off + cur_len;
    bool has_next = (next_off < len);
    if (has_next) {
      uint32_t next_len = ((len - next_off) > SRAM_LOADER_BUF_SIZE) ? SRAM_LOADER_BUF_SIZE : (len - next_off);
      // Kick off SPI2 read into alternate buffer before draining current buffer over SWD
      if (!spi_loader_start_cmd(SPI_LOADER_CMD_READ_BUF, spi_addr + next_off, nxt_buf, next_len)) return false;
    }

    if (!swd_read_block(cur_buf, out_buf + off, cur_len, false)) return false;

    off = next_off;
    uint32_t tmp = cur_buf;
    cur_buf = nxt_buf;
    nxt_buf = tmp;
  }
  return true;
}

inline bool spi_flash_erase_64k(uint32_t block_addr, bool preserve_settings = true) {
  SwdLock lock;
  if (!spi_loader_running || !spi_use_fast_loader || !spi_loader_active_is_fast) return false;
  if (!spi_can_use_64k_erase(block_addr, SPI_FLASH_TOTAL_SIZE, preserve_settings)) return false;
  uint32_t st = 0;
  if (!spi_loader_exec_cmd(SPI_LOADER_CMD_ERASE_64K, block_addr, SRAM_LOADER_BUFA_ADDR, 0, 5000, &st)) {
    return false;
  }
  spi_erased_64k_mask |= (1ULL << (block_addr >> 16));
  return true;
}

// Ping-pong double-buffered SPI programming over an already-erased range (overlaps SWD upload + on-chip multi-page prog)
inline bool spi_flash_program_pingpong(uint32_t spi_addr, const uint8_t *data, uint32_t len) {
  SwdLock lock;
  if (!spi_loader_running || len == 0) return false;

  uint32_t off = 0;
  uint32_t cur_buf = SRAM_LOADER_BUFA_ADDR;
  uint32_t nxt_buf = SRAM_LOADER_BUFB_ADDR;
  bool inflight = false;

  while (off < len) {
    uint32_t chunk = ((len - off) > SRAM_LOADER_BUF_SIZE) ? SRAM_LOADER_BUF_SIZE : (len - off);

    // Check if entire 2 KB chunk is 0xFF (skip SWD upload + SPI program completely)
    bool all_ff = true;
    for (uint32_t i = 0; i < chunk; i++) {
      if (data[off + i] != 0xFF) { all_ff = false; break; }
    }
    if (all_ff) {
      off += chunk;
      continue;
    }

    // Upload current chunk into free buffer WHILE previous buffer may still be programming on N32G031
    if (!swd_write_block(cur_buf, data + off, chunk, false)) {
      if (inflight) spi_loader_wait_done(1500);
      return false;
    }

    // Wait for previous buffer's on-chip multi-page program to finish before starting this one
    if (inflight) {
      if (!spi_loader_wait_done(1500)) return false;
      inflight = false;
    }

    if (!spi_loader_start_cmd(SPI_LOADER_CMD_PROG_BUF, spi_addr + off, cur_buf, chunk)) return false;
    inflight = true;

    off += chunk;
    uint32_t tmp = cur_buf;
    cur_buf = nxt_buf;
    nxt_buf = tmp;
  }

  if (inflight) {
    if (!spi_loader_wait_done(1500)) return false;
  }
  return true;
}

// Robust 4 KB sector or multi-sector batch write (v2 Fast Ping-Pong loader)
inline bool spi_v2_write_batch_robust(uint32_t spi_addr, const uint8_t *data, uint32_t len,
                                      bool pre_erased = false, const char **err_out = nullptr) {
  for (int attempt = 0; attempt < 3; attempt++) {
    if (attempt > 0) {
      ESP_LOGW("swd", "Retrying SPI write @ 0x%06lX (len=%lu, attempt %d/3)...",
               (unsigned long)spi_addr, (unsigned long)len, attempt + 1);
      if (swd_use_dedic_gpio) swd_active_speed = SWD_SPEED_500K;
      swd_connect_and_init_dap();
      vTaskDelay(pdMS_TO_TICKS(15));
      uint32_t mb_cmd = 1, mb_magic = 0;
      if (!spi_loader_running || !spi_loader_active_is_fast ||
          !swd_read_mem32(SRAM_LOADER_MB_ADDR + 0x1CUL, &mb_magic, false) || mb_magic != SRAM_LOADER_V2_MAGIC ||
          !swd_read_mem32(SRAM_LOADER_MB_ADDR, &mb_cmd, false) || mb_cmd != 0) {
        ESP_LOGW("swd", "Re-booting SRAM SPI loader v2 after SWD glitch...");
        if (!spi_v2_loader_boot()) {
          if (err_out) *err_out = "ERR_LOADER_REBOOT";
          continue;
        }
      }
      pre_erased = false; // Force safe 4 KB erase on retry if anything was interrupted
    }

    SwdLock lock;
    if (!spi_loader_running || !spi_loader_active_is_fast || len == 0 || len > SPI_BATCH_MAX_BYTES) {
      if (err_out) *err_out = "ERR_LOADER_INACTIVE";
      continue;
    }

    // 1. Erase any 4 KB sectors in this batch that were not already erased via 64 KB block erase
    bool erase_ok = true;
    for (uint32_t off = 0; off < len; off += 4096) {
      uint32_t s_addr = spi_addr + off;
      uint32_t blk_idx = s_addr >> 16;
      bool blk_already_erased = pre_erased || ((blk_idx < 64U) && ((spi_erased_64k_mask & (1ULL << blk_idx)) != 0ULL));
      if (!blk_already_erased) {
        uint32_t st = 0;
        if (!spi_loader_exec_cmd(SPI_LOADER_CMD_ERASE_4K, s_addr, SRAM_LOADER_BUFA_ADDR, 0, 1500, &st)) {
          erase_ok = false;
          break;
        }
      }
    }
    if (!erase_ok) {
      if (err_out) *err_out = "ERR_SPI_ERASE";
      continue;
    }

    // 2. Ping-pong program entire batch (2 KB alternating buffers, on-chip 256 B page loops + WIP poll)
    if (!spi_flash_program_pingpong(spi_addr, data, len)) {
      if (err_out) *err_out = "ERR_SPI_PROG";
      continue;
    }

    return true;
  }
  return false;
}

// --- Top-Level SPI Flash Dispatchers (Route to Legacy 156B Default vs Fast Ping-Pong v2) ---

inline bool spi_loader_boot(uint32_t *out_jedec = nullptr, uint32_t *out_size = nullptr) {
  if (spi_use_fast_loader) {
    return spi_v2_loader_boot(out_jedec, out_size);
  }
  return spi_legacy_loader_boot(out_jedec, out_size);
}

inline bool spi_flash_read_sector(uint32_t spi_addr, uint8_t *out_buf, uint32_t len) {
  if (!spi_loader_running || !spi_loader_loaded || (spi_loader_active_is_fast != spi_use_fast_loader)) {
    if (!spi_loader_boot()) return false;
  }
  if (spi_use_fast_loader) {
    return spi_v2_read_sector(spi_addr, out_buf, len);
  }
  return spi_legacy_read_sector(spi_addr, out_buf, len);
}

inline bool spi_flash_write_batch_robust(uint32_t spi_addr, const uint8_t *data, uint32_t len,
                                         bool pre_erased = false, const char **err_out = nullptr) {
  if (!spi_loader_running || !spi_loader_loaded || (spi_loader_active_is_fast != spi_use_fast_loader)) {
    if (!spi_loader_boot()) {
      if (err_out) *err_out = "ERR_LOADER_BOOT";
      return false;
    }
  }
  if (spi_use_fast_loader) {
    return spi_v2_write_batch_robust(spi_addr, data, len, pre_erased, err_out);
  }
  for (uint32_t off = 0; off < len; off += 4096) {
    uint32_t slen = (len - off >= 4096) ? 4096 : (len - off);
    if (!spi_legacy_write_sector_robust(spi_addr + off, data + off, slen, err_out)) {
      return false;
    }
    if (off + 4096 < len) vTaskDelay(pdMS_TO_TICKS(1));
  }
  return true;
}

inline bool spi_flash_write_sector_robust(uint32_t spi_addr, const uint8_t *data, uint32_t len, const char **err_out = nullptr) {
  return spi_flash_write_batch_robust(spi_addr, data, len, false, err_out);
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
    size_t chunk = (len > 4096) ? 4096 : len;
    int s = ::lwip_send(fd, p, chunk, 0);
    if (s <= 0) return false;
    p += s;
    len -= s;
  }
  return true;
}


// --- Port 8080 Standalone Mobile Web Flasher, Dumper & Serial RPC UI ---

static const char WEB_FLASHER_HTML[] = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>N32G031 SWD + UART + SPI Flasher</title>
<style>
  :root { --bg:#0f172a; --card:#1e293b; --accent:#38bdf8; --ok:#22c55e; --warn:#f59e0b; --purp:#a78bfa; --teal:#2dd4bf; --txt:#f1f5f9; }
  body { font-family:system-ui,-apple-system,sans-serif; background:var(--bg); color:var(--txt); margin:0; padding:14px; }
  .wrap { max-width:540px; margin:0 auto; }
  h1 { font-size:1.2rem; margin:0 0 10px; display:flex; align-items:center; justify-content:space-between; }
  .badge { font-size:0.78rem; padding:4px 10px; border-radius:99px; background:#334155; }
  .nav { display:flex; gap:6px; flex-wrap:wrap; margin-bottom:12px; }
  .nav a { flex:1 1 110px; text-align:center; text-decoration:none; padding:7px 6px; border-radius:7px; background:#1e293b; border:1px solid #334155; color:#94a3b8; font-size:0.77rem; font-weight:700; }
  .nav a:hover { border-color:var(--accent); color:var(--txt); }
  .nav a.active { background:var(--accent); color:#0f172a; border-color:var(--accent); pointer-events:none; cursor:default; }
  .card { background:var(--card); border-radius:10px; padding:14px; margin-bottom:14px; border:1px solid #334155; }
  .card h2 { font-size:0.98rem; margin:0 0 10px; color:var(--accent); }
  .card.spi h2 { color:var(--purp); }
  .card.uart h2 { color:var(--teal); }
  .btn-row { display:flex; gap:8px; flex-wrap:wrap; margin-top:8px; }
  button, .btn { flex:1; min-width:110px; padding:10px 10px; border:none; border-radius:7px; font-weight:600; font-size:0.86rem;
                 cursor:pointer; text-align:center; text-decoration:none; color:#0f172a; background:var(--accent); }
  button.warn { background:var(--warn); }
  button.ok { background:var(--ok); }
  button.teal { background:var(--teal); }
  button.purp, .btn.purp { background:var(--purp); }
  button.sec, .btn.sec { background:#475569; color:var(--txt); }
  button:disabled { opacity:0.5; cursor:not-allowed; }
  input[type="file"], input[type="text"], select { width:100%; box-sizing:border-box; padding:8px; border-radius:6px;
                 border:1px solid #475569; background:#0f172a; color:var(--txt); margin-bottom:8px; font-family:monospace; }
  .row2 { display:grid; grid-template-columns:1fr 1fr; gap:8px; }
  .row-send { display:grid; grid-template-columns:1fr auto; gap:8px; align-items:stretch; }
  .row-send input { margin-bottom:0; }
  .row-send button { min-width:86px; }
  .bar-bg { width:100%; height:13px; background:#0f172a; border-radius:7px; overflow:hidden; margin:8px 0; border:1px solid #334155; }
  .bar-fill { height:100%; width:0%; background:var(--ok); transition:width 0.15s; }
  .bar-fill.purp { background:var(--purp); }
  .hint { font-size:0.78rem; color:#94a3b8; margin-bottom:8px; }
  pre { background:#020617; padding:10px; border-radius:6px; font-size:0.78rem; overflow-x:auto; max-height:220px; margin:0; color:#94a3b8; white-space:pre-wrap; word-break:break-word; }
</style>
</head>
<body>
<div class="wrap">
  <h1>N32G031 SWD Flasher <span id="stBadge" class="badge">Checking...</span></h1>

  <div class="nav">
    <a href="/" class="active" aria-current="page">Main Flasher</a>
    <a href="/studio">Image Studio</a>
    <a href="/optics">Optics Lab</a>
    <a href="/settings">Settings &amp; Serial</a>
  </div>

  <div class="card uart">
    <h2>Serial / UART RPC (Shared SWD Lines)</h2>
    <div class="hint">TX=SWDIO(PA13), RX=SWCLK(PA14). Any SWD button below automatically switches back to SWD.</div>
    <div class="row-send">
      <input type="text" id="uartMsg" placeholder="Plain text or !STAT, !PWM 1 20000 50, !SWD" onkeydown="if(event.key==='Enter')sendUart()">
      <button class="teal" onclick="sendUart()">Send</button>
    </div>
    <div class="btn-row">
      <button class="warn" onclick="recoverSwd()">!SWD &rarr; Recover SWD</button>
      <button class="sec" id="btnUartMode" onclick="toggleUartMode()">Enter UART Mode</button>
      <select id="uartBaud" style="flex:0 0 108px;margin:0;">
        <option value="115200" selected>115200</option>
        <option value="57600">57600</option>
        <option value="19200">19200</option>
        <option value="9600">9600</option>
      </select>
    </div>
    <div class="btn-row">
      <button class="sec" onclick="sendQuick('!PING')">!PING</button>
      <button class="sec" onclick="sendQuick('!STAT')">!STAT</button>
      <button class="sec" onclick="sendQuick('!CLR')">!CLR</button>
      <button class="sec" onclick="sendQuick('!PWM 0 0 0')">!PWM OFF</button>
    </div>
  </div>

  <div class="card spi">
    <h2>External 4MB SPI Flash (Zero-Mod SRAM Loader)</h2>
    <div class="hint" id="spiInfo">Runs a 156B loader in SRAM without altering stock MCU firmware.</div>
    <div class="btn-row">
      <a class="btn ok" href="/studio">Open Image &amp; Anim Studio</a>
      <a class="btn purp" href="/optics">Open SLM Optics &amp; Hologram Lab</a>
      <a class="btn purp" href="/settings">Open RAZ Settings &amp; Serial</a>
      <button class="sec" onclick="probeSpi()">Probe JEDEC ID</button>
      <select id="swdSpeed" onchange="setSwdSpeed(this.value)" style="flex:1;min-width:130px;margin:0;">
        <option value="0" selected>SWD: 500 kHz</option>
        <option value="1">SWD: 2 MHz</option>
        <option value="2">SWD: 4 MHz</option>
        <option value="3">SWD: 8 MHz</option>
      </select>
      <a class="btn purp" id="btnDumpSpi" href="/dump_spiflash.bin">Download 4MB SPI</a>
    </div>
    <div class="btn-row">
      <select id="swdBackend" onchange="setSwdBackend(this.value)" style="flex:1;min-width:140px;margin:0;">
        <option value="legacy" selected>SWD: Legacy GPIO</option>
        <option value="dedic">SWD: Dedic GPIO (Beta)</option>
      </select>
      <select id="spiLoader" onchange="setSpiLoader(this.value)" style="flex:1;min-width:155px;margin:0;">
        <option value="legacy" selected>Loader: Legacy 156B</option>
        <option value="fast">Loader: Fast Ping-Pong (Beta)</option>
      </select>
      <button class="teal" onclick="probeSwd()">Probe SWD</button>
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
let isUartMode = false;
let isFlashing = false;
function log(msg) {
  const b = document.getElementById('logBox');
  const t = new Date().toLocaleTimeString();
  b.textContent = `[${t}] ${msg}\n` + b.textContent;
}
function getBaud() {
  return document.getElementById('uartBaud').value || '115200';
}
async function checkStatus() {
  if (isFlashing) return;
  try {
    const r = await fetch('/api/status');
    const j = await r.json();
    isUartMode = !!j.uart_mode;
    const b = document.getElementById('stBadge');
    const ub = document.getElementById('btnUartMode');
    if (isUartMode) {
      b.textContent = 'UART (' + j.uart_baud + ')';
      b.style.background = '#0f766e';
      ub.textContent = 'Switch Back to SWD';
      ub.className = 'teal';
      pollUartRx();
    } else if (j.connected) {
      b.textContent = 'DPIDR: ' + j.dpidr;
      b.style.background = '#166534';
      ub.textContent = 'Enter UART Mode';
      ub.className = 'sec';
    } else {
      b.textContent = 'Target Offline';
      b.style.background = '#991b1b';
      ub.textContent = 'Enter UART Mode';
      ub.className = 'sec';
    }
    const ss = document.getElementById('swdSpeed');
    if (ss && typeof j.swd_speed === 'number') {
      ss.value = String(j.swd_speed);
    }
    const sb = document.getElementById('swdBackend');
    if (sb && j.swd_backend) {
      sb.value = j.swd_backend;
    }
    const sl = document.getElementById('spiLoader');
    if (sl && j.spi_loader) {
      sl.value = j.spi_loader;
    }
    if (j.swd_active_label && !isUartMode && j.connected) {
      b.textContent = 'DPIDR: ' + j.dpidr + ' (' + j.swd_active_label + ')';
    }
  } catch(e) {}
}
async function pollUartRx() {
  try {
    const r = await fetch('/api/uart_rx');
    const txt = (await r.text()).trim();
    if (txt.length > 0) log('RX << ' + txt);
  } catch(e) {}
}
async function sendQuick(text) {
  try {
    log('TX >> ' + text);
    const r = await fetch('/api/uart_send?baud=' + getBaud(), {
      method: 'POST',
      headers: {'Content-Type': 'text/plain'},
      body: text
    });
    const rep = (await r.text()).trim();
    if (rep) log('RX << ' + rep);
    checkStatus();
  } catch(e) { log('UART Send Error: ' + e); }
}
async function sendUart() {
  const el = document.getElementById('uartMsg');
  const txt = el.value;
  if (!txt) return;
  el.value = '';
  await sendQuick(txt);
}
async function recoverSwd() {
  log('Sending !SWD over UART (' + getBaud() + ') and switching back to SWD...');
  try {
    const r = await fetch('/api/uart_recover?baud=' + getBaud(), {method:'POST'});
    log('Recover: ' + (await r.text()).trim());
    checkStatus();
  } catch(e) { log('Recover Error: ' + e); }
}
async function toggleUartMode() {
  const target = isUartMode ? 'swd' : 'uart';
  try {
    const r = await fetch(`/api/uart_mode?mode=${target}&baud=${getBaud()}`, {method:'POST'});
    log('Mode: ' + (await r.text()).trim());
    checkStatus();
  } catch(e) { log('Mode Error: ' + e); }
}
async function apiAct(url, label) {
  try {
    const r = await fetch(url, {method:'POST'});
    log(`${label}: ${await r.text()}`);
    checkStatus();
  } catch(e) { log(`Error: ${e}`); }
}
async function setSwdSpeed(preset) {
  try {
    const r = await fetch('/api/swd_speed?preset=' + encodeURIComponent(preset), {method:'POST'});
    const j = await r.json();
    log(`SWD Speed: ${j.label} (Active: ${j.active}, Backend: ${j.swd_backend || (j.dedic_gpio ? 'dedic' : 'legacy')})`);
    checkStatus();
  } catch(e) { log(`Speed Error: ${e}`); }
}
async function setSwdBackend(mode) {
  try {
    const r = await fetch('/api/swd_backend?mode=' + encodeURIComponent(mode), {method:'POST'});
    const j = await r.json();
    log(`SWD Backend: ${j.swd_backend} (${j.ok ? 'OK' : 'FAILED err=' + (j.err || 'ERR')}, dedic_active=${!!j.dedic_gpio})`);
    checkStatus();
  } catch(e) { log(`Backend Error: ${e}`); }
}
async function setSpiLoader(mode) {
  try {
    const r = await fetch('/api/spi_loader?mode=' + encodeURIComponent(mode), {method:'POST'});
    const j = await r.json();
    log(`SPI Loader: ${j.spi_loader} (forced fresh upload on next SPI op)`);
    checkStatus();
  } catch(e) { log(`Loader Error: ${e}`); }
}
async function probeSwd() {
  log('Running non-destructive SWD probe...');
  try {
    const r = await fetch('/api/swd_probe', {method:'POST'});
    const j = await r.json();
    let extra = '';
    if (j.swd_backend === 'dedic') {
      const lp = j.loop_checked
        ? (j.loop_ok ? `LOOP=OK(lo=${j.loop_lo},hi=${j.loop_hi},z=${j.loop_z0})`
                     : `LOOP=FAIL(lo=${j.loop_lo},hi=${j.loop_hi},z=${j.loop_z0}/${j.loop_z1})`)
        : 'LOOP=SKIP';
      extra = ` | DEDIC(out=${j.out_mask},in=${j.in_mask},oen=${j.oen_sel},sel=${j.clk_out_sel}/${j.dio_out_sel}) ${lp}`;
    }
    log(`SWD PROBE ${j.connected ? 'OK' : 'FAIL'} [backend=${j.swd_backend}, loader=${j.spi_loader}, ${j.swclk_khz}kHz] ` +
        `DPIDR=${j.dpidr} CHIP_ID=${j.chip_id}(${j.chip_id_ok ? 'OK' : 'ERR'}) ` +
        `ACK(ok=${j.ack_ok} wait=${j.ack_wait} flt=${j.ack_fault} hi=${j.ack_no_ack_high} lo=${j.ack_no_ack_low} oth=${j.ack_other}) ` +
        `PAR=${j.parity_err} DIO(${j.dio_idle_before}->${j.dio_idle_after})${extra}`);
    checkStatus();
  } catch(e) { log(`Probe SWD Error: ${e}`); }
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
  const loaderSel = document.getElementById('spiLoader');
  const isFast = loaderSel && loaderSel.value === 'fast';
  log(`Booting ${isFast ? 'Fast Ping-Pong v2 (48MHz PLL + SPI2)' : 'Legacy 156B'} SRAM SPI loader & reading JEDEC ID...`);
  try {
    const r = await fetch('/api/spi_init', {method:'POST'});
    const j = await r.json();
    if (j.ok) {
      const mb = (j.size_bytes / 1048576).toFixed(1);
      const modeDesc = j.loader_v2
        ? `${j.pll_48m ? '48MHz PLL' : '8MHz HSI'}, ${j.hw_spi2 ? 'SPI2 ' + (j.spi_mhz || 12) + 'MHz' : 'Swapped BB'}`
        : `Legacy 156B, ${j.swapped ? 'PA10=MOSI/PA11=MISO' : 'PA10=MISO/PA11=MOSI'}`;
      document.getElementById('spiInfo').textContent = `JEDEC ${j.jedec} (${mb} MB, ${modeDesc})`;
      document.getElementById('btnDumpSpi').textContent = `Download ${mb}MB SPI`;
      log(`SPI Probe OK: JEDEC=${j.jedec}, Size=${j.size_bytes} B, ${modeDesc}`);
    } else {
      log(`SPI Probe Failed: JEDEC=${j.jedec || 'NONE'}`);
    }
    checkStatus();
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
  isFlashing = true;
  let wakeLock = null;
  try {
    if ('wakeLock' in navigator) {
      wakeLock = await navigator.wakeLock.request('screen');
      log('Screen Wake Lock active.');
    }
  } catch (e) {}

  let lastOkOffset = 0;
  try {
    const buf = new Uint8Array(await file.arrayBuffer());
    log(`SPI Upload: ${file.name} (${buf.length} B) @ 0x${baseAddr.toString(16)}`);
    let r = await fetch('/api/spi_init', {method:'POST'});
    let j = await r.json();
    if (!j.ok) throw new Error('SRAM SPI loader failed to detect flash JEDEC ID');
    log(`SRAM Loader active (JEDEC=${j.jedec}). Streaming 16KB batches...`);

    const batchSize = 16384; // 4 sectors per POST (256 requests for 4MB)
    const t0 = Date.now();
    for (let off = 0; off < buf.length; off += batchSize) {
      const slice = buf.subarray(off, Math.min(off + batchSize, buf.length));
      const targetAddr = baseAddr + off;

      let ok = false, lastErr = '';
      for (let attempt = 1; attempt <= 5; attempt++) {
        try {
          r = await fetch(`/api/spi_write_sector?addr=${targetAddr}`, {
            method: 'POST',
            headers: {'Content-Type': 'application/octet-stream'},
            body: slice
          });
          if (r.ok) { ok = true; break; }
          lastErr = `HTTP ${r.status}: ${await r.text()}`;
        } catch (netErr) {
          lastErr = netErr.message || String(netErr);
        }
        log(`Retry ${attempt}/5 @ 0x${targetAddr.toString(16)} (${lastErr})`);
        await new Promise(res => setTimeout(res, 350 * attempt));
      }
      if (!ok) throw new Error(`Failed @ 0x${targetAddr.toString(16)} after 5 retries: ${lastErr}`);

      lastOkOffset = off + slice.length;
      const pct = Math.round((lastOkOffset / buf.length) * 100);
      document.getElementById('spiBar').style.width = pct + '%';
      if (((off / batchSize) & 7) === 0 || lastOkOffset >= buf.length) {
        const bps = lastOkOffset / Math.max(0.1, (Date.now() - t0) / 1000);
        log(`SPI Wrote ${(lastOkOffset/1024).toFixed(0)}/${(buf.length/1024).toFixed(0)} KB (${pct}%, ${(bps/1024).toFixed(1)} KB/s)`);
      }
    }
    await fetch('/api/spi_finish', {method:'POST'});
    log(`SPI UPLOAD DONE in ${((Date.now()-t0)/1000).toFixed(1)}s! MCU rebooted.`);
  } catch (e) {
    log(`SPI UPLOAD ERROR: ${e.message || e}`);
    if (lastOkOffset > 0) {
      log(`Tip: Upload succeeded up to 0x${(baseAddr + lastOkOffset).toString(16)} (${(lastOkOffset/1024).toFixed(0)} KB).`);
    }
  } finally {
    if (wakeLock) { try { await wakeLock.release(); } catch (e) {} }
    isFlashing = false;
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
setInterval(checkStatus, 3000);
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
                      "Access-Control-Allow-Private-Network: true\r\n"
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

inline void stream_spiflash_range(int fd, uint32_t start_addr, uint32_t req_len, bool as_attachment) {
  uint8_t *sector_buf = static_cast<uint8_t *>(malloc(4096));
  if (!sector_buf) {
    send_http_text(fd, 500, "Internal Error", "text/plain", "Out of memory");
    return;
  }

  bool was_running = spi_loader_running;
  remote_debugger_active = true;
  uint32_t jedec = cached_jedec_id;
  uint32_t detected_size = (cached_spi_size > 0) ? cached_spi_size : SPI_FLASH_TOTAL_SIZE;

  if (!was_running) {
    if (!spi_loader_boot(&jedec, &detected_size)) {
      swd_reset_target();
      swd_run_core();
      remote_debugger_active = false;
      free(sector_buf);
      send_http_text(fd, 503, "Service Unavailable", "text/plain",
                     "Failed to boot SRAM SPI loader or detect JEDEC ID");
      return;
    }
  }

  if (detected_size == 0) detected_size = SPI_FLASH_TOTAL_SIZE;
  if (start_addr >= detected_size || (req_len > 0 && req_len > (detected_size - start_addr))) {
    if (!was_running) {
      swd_reset_target();
      swd_run_core();
      remote_debugger_active = false;
    }
    free(sector_buf);
    send_http_text(fd, 400, "Bad Request", "text/plain", "SPI dump addr/len out of range");
    return;
  }

  uint32_t total_len = (req_len > 0) ? req_len : (detected_size - start_addr);
  char hdr[480];
  int hlen = 0;
  if (as_attachment) {
    char fname[64];
    snprintf(fname, sizeof(fname), "raz_spiflash_%06lX_%luKB.bin",
             (unsigned long)jedec, (unsigned long)((total_len + 1023UL) / 1024UL));
    hlen = snprintf(hdr, sizeof(hdr),
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Type: application/octet-stream\r\n"
                    "Content-Disposition: attachment; filename=\"%s\"\r\n"
                    "Content-Length: %lu\r\n"
                    "Access-Control-Allow-Origin: *\r\n"
                    "Access-Control-Allow-Private-Network: true\r\n"
                    "Access-Control-Expose-Headers: X-SPI-JEDEC, X-SPI-Size, X-SPI-Loader\r\n"
                    "X-SPI-JEDEC: 0x%06lX\r\n"
                    "X-SPI-Size: %lu\r\n"
                    "X-SPI-Loader: %s\r\n"
                    "Connection: close\r\n\r\n",
                    fname, (unsigned long)total_len,
                    (unsigned long)jedec, (unsigned long)detected_size, spi_loader_name());
  } else {
    hlen = snprintf(hdr, sizeof(hdr),
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Type: application/octet-stream\r\n"
                    "Content-Length: %lu\r\n"
                    "Access-Control-Allow-Origin: *\r\n"
                    "Access-Control-Allow-Private-Network: true\r\n"
                    "Access-Control-Expose-Headers: X-SPI-JEDEC, X-SPI-Size, X-SPI-Loader\r\n"
                    "X-SPI-JEDEC: 0x%06lX\r\n"
                    "X-SPI-Size: %lu\r\n"
                    "X-SPI-Loader: %s\r\n"
                    "Connection: close\r\n\r\n",
                    (unsigned long)total_len,
                    (unsigned long)jedec, (unsigned long)detected_size, spi_loader_name());
  }
  send_all(fd, hdr, hlen);

  if (spi_use_fast_loader && spi_loader_active_is_fast) {
    // Continuous ping-pong streaming across the entire range: overlaps N32G031 SPI2
    // read into alternate SRAM buffer with SWD drain + Wi-Fi TCP send of current chunk.
    uint32_t offset = 0;
    uint32_t cur_buf = SRAM_LOADER_BUFA_ADDR;
    uint32_t nxt_buf = SRAM_LOADER_BUFB_ADDR;
    uint32_t first_len = (total_len > SRAM_LOADER_BUF_SIZE) ? SRAM_LOADER_BUF_SIZE : total_len;
    bool stream_ok = spi_loader_start_cmd(SPI_LOADER_CMD_READ_BUF, start_addr, cur_buf, first_len);
    uint32_t chunks_sent = 0;

    while (stream_ok && offset < total_len) {
      uint32_t cur_len = ((total_len - offset) > SRAM_LOADER_BUF_SIZE) ? SRAM_LOADER_BUF_SIZE : (total_len - offset);
      if (!spi_loader_wait_done(1500)) {
        stream_ok = false;
        break;
      }

      uint32_t next_off = offset + cur_len;
      bool has_next = (next_off < total_len);
      if (has_next) {
        uint32_t next_len = ((total_len - next_off) > SRAM_LOADER_BUF_SIZE) ? SRAM_LOADER_BUF_SIZE : (total_len - next_off);
        if (!spi_loader_start_cmd(SPI_LOADER_CMD_READ_BUF, start_addr + next_off, nxt_buf, next_len)) {
          stream_ok = false;
          break;
        }
      }

      {
        SwdLock lock;
        if (!swd_read_block(cur_buf, sector_buf, cur_len, false)) {
          stream_ok = false;
        }
      }
      if (!stream_ok) {
        if (has_next) spi_loader_wait_done(1500);
        break;
      }
      if (!send_all(fd, sector_buf, cur_len)) {
        if (has_next) spi_loader_wait_done(1500);
        break;
      }

      offset = next_off;
      uint32_t tmp = cur_buf;
      cur_buf = nxt_buf;
      nxt_buf = tmp;
      chunks_sent++;
      if ((chunks_sent & 7U) == 0U) vTaskDelay(pdMS_TO_TICKS(1));
      else taskYIELD();
    }
  } else {
    uint32_t offset = 0;
    uint32_t sectors_sent = 0;
    while (offset < total_len) {
      uint32_t clen = (total_len - offset > 4096) ? 4096 : (total_len - offset);
      if (!spi_flash_read_sector(start_addr + offset, sector_buf, clen)) {
        break;
      }
      if (!send_all(fd, sector_buf, clen)) break;
      offset += clen;
      sectors_sent++;
      if ((sectors_sent & 3U) == 0U) vTaskDelay(pdMS_TO_TICKS(1));
      else taskYIELD();
    }
  }

  if (!was_running) {
    swd_reset_target();
    swd_run_core();
    remote_debugger_active = false;
  }
  free(sector_buf);
}

inline void stream_spiflash_download(int fd, uint32_t override_size = 0) {
  stream_spiflash_range(fd, 0UL, override_size, true);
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
  ::lwip_listen(server_fd, 6);
  ESP_LOGI("swd", "Web Flasher + UART RPC UI listening on http://0.0.0.0:%d/", WEB_PORT);

  char    *req_buf    = static_cast<char *>(malloc(2048));
  uint8_t *sector_buf = static_cast<uint8_t *>(malloc(SPI_BATCH_MAX_BYTES));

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
    int nodelay = 1;
    ::lwip_setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));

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

    // Parse optional baud= query param for UART routes
    uint32_t req_baud = current_uart_baud;
    char *pb = strstr(req_buf, "baud=");
    if (pb && pb < req_buf + header_end) {
      uint32_t parsed = strtoul(pb + 5, nullptr, 10);
      if (parsed >= 1200UL && parsed <= 2000000UL) req_baud = parsed;
    }
    if (strncmp(req_buf, "OPTIONS ", 8) == 0) {
      const char *pf =
          "HTTP/1.1 204 No Content\r\n"
          "Access-Control-Allow-Origin: *\r\n"
          "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
          "Access-Control-Allow-Headers: Content-Type\r\n"
          "Access-Control-Max-Age: 86400\r\n"
          "Access-Control-Allow-Private-Network: true\r\n"
          "Connection: close\r\n\r\n";
      send_all(client_fd, pf, strlen(pf));
      ::lwip_close(client_fd);
      continue;
     }

    if (strncmp(req_buf, "GET / ", 6) == 0 || strncmp(req_buf, "GET /index.html", 15) == 0) {
      send_http_text(client_fd, 200, "OK", "text/html; charset=utf-8", WEB_FLASHER_HTML);
    } else if (strncmp(req_buf, "GET /studio", 11) == 0) {
      send_http_text(client_fd, 200, "OK", "text/html; charset=utf-8", RAZ_STUDIO_HTML);
} else if (strncmp(req_buf, "GET /optics", 11) == 0) {
  send_http_text(client_fd, 200, "OK", "text/html; charset=utf-8", RAZ_OPTICS_HTML);

} else if (strncmp(req_buf, "GET /settings", 13) == 0) {
  send_http_text(client_fd, 200, "OK", "text/html; charset=utf-8", RAZ_SETTINGS_HTML);

} else if (strncmp(req_buf, "GET /api/bridge_mode", 20) == 0) {
  char jbuf[128];
  snprintf(jbuf, sizeof(jbuf), "{\"mode\":\"%s\",\"baud\":%lu,\"code\":%u}",
           bridge_mode_name(), (unsigned long)bridge_uart_baud, (unsigned)bridge_mode);
  send_http_text(client_fd, 200, "OK", "application/json", jbuf);

} else if (strncmp(req_buf, "POST /api/bridge_mode", 21) == 0) {
  BridgeMode target = (BridgeMode)bridge_mode;
  uint32_t req_baud = bridge_uart_baud;
  char *pm = strstr(req_buf, "mode=");
  if (pm && pm < req_buf + header_end) {
    if (strncmp(pm + 5, "normal", 6) == 0)      target = BRIDGE_MODE_UART_2WIRE;
    else if (strncmp(pm + 5, "cc1", 3) == 0)    target = BRIDGE_MODE_UART_1W_CC1;
    else if (strncmp(pm + 5, "cc2", 3) == 0)    target = BRIDGE_MODE_UART_1W_CC2;
    else                                        target = BRIDGE_MODE_SWD;
  }
  char *pb = strstr(req_buf, "baud=");
  if (pb && pb < req_buf + header_end) {
    uint32_t b = strtoul(pb + 5, nullptr, 10);
    if (b >= 9600 && b <= 921600) req_baud = b;
  }
if (target == BRIDGE_MODE_SWD && bridge_mode != BRIDGE_MODE_SWD) {
  bridge_send_serial("\n!SWD", 40);
  vTaskDelay(pdMS_TO_TICKS(20));
  bridge_force_swd_release();
} else if (pm && strncmp(pm + 5, "swd_force", 9) == 0) {
  bridge_force_swd_release();
} else {
  bridge_set_mode(target, req_baud);
  bridge_mode_sync_needed = true;
}

  char jbuf[128];
  snprintf(jbuf, sizeof(jbuf), "{\"ok\":true,\"mode\":\"%s\",\"baud\":%lu,\"code\":%u}",
           bridge_mode_name(), (unsigned long)bridge_uart_baud, (unsigned)bridge_mode);
  send_http_text(client_fd, 200, "OK", "application/json", jbuf);

} else if (strncmp(req_buf, "POST /api/serial_send", 21) == 0) {
  if (bridge_mode == BRIDGE_MODE_SWD) {
    send_http_text(client_fd, 409, "Conflict", "application/json",
                   "{\"ok\":false,\"error\":\"Bridge is in SWD mode\"}");
  } else {
    char cmd_buf[192] = {0};
    uint32_t rlen = (content_len < sizeof(cmd_buf) - 1) ? content_len : (sizeof(cmd_buf) - 1);
    int already = total_read - header_end;
    if (already > (int)rlen) already = (int)rlen;
    if (already > 0) memcpy(cmd_buf, req_buf + header_end, already);
    if ((uint32_t)already < rlen) {
      recv_exact(client_fd, reinterpret_cast<uint8_t *>(cmd_buf + already), rlen - already);
    }
    cmd_buf[rlen] = '\0';

    // Clear stale web RX lines before transmitting
    std::string tmp;
    while (bridge_pop_web_rx_line(tmp)) {}

    bool ok = bridge_send_serial(std::string(cmd_buf), 200);

    // In 2-wire mode, wait briefly for the vape's reply so we return it in the same response
    if (ok && bridge_mode == BRIDGE_MODE_UART_2WIRE) {
      uint32_t waited = 0, idle = 0;
      bool saw_any = false;
      while (waited < 160) {
        vTaskDelay(pdMS_TO_TICKS(10));
        waited += 10;
        bridge_poll_serial_rx();
        if (web_rx_q_tail != web_rx_q_head) {
          saw_any = true;
          idle = 0;
        } else if (saw_any) {
          idle += 10;
          if (idle >= 30) break;
        }
      }
    }

    std::string resp = "{\"ok\":";
    resp += ok ? "true" : "false";
    resp += ",\"mode\":";
    json_append_escaped(resp, bridge_mode_name());
    resp += ",\"replies\":[";
    bool first = true;
    while (bridge_pop_web_rx_line(tmp)) {
      if (!first) resp.push_back(',');
      json_append_escaped(resp, tmp);
      first = false;
    }
    resp += "]}";
    send_http_text(client_fd, 200, "OK", "application/json", resp.c_str());
  }

} else if (strncmp(req_buf, "GET /api/serial_rx", 18) == 0) {
  bridge_poll_serial_rx();
  std::string resp = "{\"mode\":";
  json_append_escaped(resp, bridge_mode_name());
  resp += ",\"lines\":[";
  std::string tmp;
  bool first = true;
  while (bridge_pop_web_rx_line(tmp)) {
    if (!first) resp.push_back(',');
    json_append_escaped(resp, tmp);
    first = false;
  }
  resp += "]}";
  send_http_text(client_fd, 200, "OK", "application/json", resp.c_str());

} else if (strncmp(req_buf, "POST /api/rtc_sync", 18) == 0) {
  auto get_q = [&](const char *key, uint32_t def_val) -> uint32_t {
    char *p = strstr(req_buf, key);
    return (p && p < req_buf + header_end) ? strtoul(p + strlen(key), nullptr, 10) : def_val;
  };
  uint8_t yr  = (uint8_t)(get_q("y=",  26) % 100);
  uint8_t mo  = (uint8_t)get_q("mo=", 1);
  uint8_t day = (uint8_t)get_q("d=",  1);
  uint8_t hr  = (uint8_t)get_q("h=",  0);
  uint8_t mn  = (uint8_t)get_q("mi=", 0);
  uint8_t sc  = (uint8_t)get_q("s=",  0);
  uint8_t wd  = (uint8_t)get_q("wd=", 1);

  const char *via = "ERR";
  bool ok = bridge_sync_rtc(yr, mo, day, hr, mn, sc, wd, &via);
  char jbuf[160];
  snprintf(jbuf, sizeof(jbuf),
           "{\"ok\":%s,\"via\":\"%s\",\"addr\":\"0x%08lX\",\"time\":\"20%02u-%02u-%02u %02u:%02u:%02u\"}",
           ok ? "true" : "false", via, (unsigned long)cached_rtc_mb_addr,
           yr, mo, day, hr, mn, sc);
  send_http_text(client_fd, ok ? 200 : 503, ok ? "OK" : "ERR", "application/json", jbuf);


    } else if (strncmp(req_buf, "GET /api/status", 15) == 0) {
      // Never probe SWD while UART mode is active (prevents clock noise on PA13/PA14)
      bool ok = false;
      if (!uart_mode_active) {
        ok = remote_debugger_active ? (cached_dpidr != 0) : swd_connect_and_init_dap();
      }
      char json[416];
      snprintf(json, sizeof(json),
               "{\"connected\":%s,\"dpidr\":\"0x%08lX\",\"fast_mode\":%s,\"uart_mode\":%s,\"uart_baud\":%lu,"
               "\"swd_speed\":%u,\"swd_speed_label\":\"%s\",\"swd_active_label\":\"%s\",\"swclk_khz\":%lu,"
               "\"dedic_gpio\":%s,\"swd_use_dedic_gpio\":%s,\"swd_backend\":\"%s\","
               "\"spi_use_fast_loader\":%s,\"spi_loader\":\"%s\"}",
               ok ? "true" : "false",
               (unsigned long)cached_dpidr,
               fast_mode ? "true" : "false",
               uart_mode_active ? "true" : "false",
               (unsigned long)current_uart_baud,
               (unsigned)swd_target_speed,
               swd_speed_name((SwdSpeedPreset)swd_target_speed),
               swd_speed_name((SwdSpeedPreset)swd_active_speed),
               (unsigned long)swd_active_khz(),
               swd_dedic_active ? "true" : "false",
               swd_use_dedic_gpio ? "true" : "false",
               swd_backend_name(),
               spi_use_fast_loader ? "true" : "false",
               spi_loader_name());
      send_http_text(client_fd, 200, "OK", "application/json", json);

    } else if (strncmp(req_buf, "POST /api/uart_send", 19) == 0) {
      if (content_len > 512 || sector_buf == nullptr) {
        send_http_text(client_fd, 400, "Bad Request", "text/plain", "Message too long (max 512B)");
      } else {
        int already_in_buf = total_read - header_end;
        if (already_in_buf > (int)content_len) already_in_buf = content_len;
        if (already_in_buf > 0) memcpy(sector_buf, req_buf + header_end, already_in_buf);

        bool rx_ok = true;
        if ((uint32_t)already_in_buf < content_len) {
          rx_ok = recv_exact(client_fd, sector_buf + already_in_buf, content_len - already_in_buf);
        }
        if (!rx_ok) {
          send_http_text(client_fd, 400, "Bad Request", "text/plain", "Body read failed");
        } else {
          char rx_reply[256] = {0};
          bool ok = uart_send_command(reinterpret_cast<const char *>(sector_buf),
                                      content_len, req_baud, true,
                                      rx_reply, sizeof(rx_reply), 180);
          if (!ok) {
            send_http_text(client_fd, 500, "ERR", "text/plain", "UART init/send failed");
          } else {
            send_http_text(client_fd, 200, "OK", "text/plain",
                           rx_reply[0] ? rx_reply : "(sent; no reply)");
          }
        }
      }

    } else if (strncmp(req_buf, "GET /api/uart_rx", 16) == 0) {
      char rx_reply[256] = {0};
      if (uart_mode_active) {
        uart_read_available(rx_reply, sizeof(rx_reply), 20);
      }
      send_http_text(client_fd, 200, "OK", "text/plain", rx_reply);

    } else if (strncmp(req_buf, "POST /api/uart_recover", 22) == 0) {
      char rx_reply[128] = {0};
      bool swd_ok = uart_recover_to_swd(req_baud, rx_reply, sizeof(rx_reply));
      // Trim trailing CR/LF from UART reply for neat logging
      size_t rlen = strlen(rx_reply);
      while (rlen > 0 && (rx_reply[rlen - 1] == '\r' || rx_reply[rlen - 1] == '\n')) {
        rx_reply[--rlen] = '\0';
      }
      char msg[256];
      snprintf(msg, sizeof(msg), "SWD %s (DPIDR=0x%08lX) | UART: %s",
               swd_ok ? "ONLINE" : "OFFLINE",
               (unsigned long)cached_dpidr,
               rlen > 0 ? rx_reply : "(no reply)");
      send_http_text(client_fd, swd_ok ? 200 : 503, swd_ok ? "OK" : "Offline", "text/plain", msg);

    } else if (strncmp(req_buf, "POST /api/uart_mode", 19) == 0) {
      char *pm = strstr(req_buf, "mode=");
      bool want_uart = (pm && pm < req_buf + header_end && strncmp(pm + 5, "uart", 4) == 0);
      if (want_uart) {
        bool ok = uart_enter_mode(req_baud);
        char msg[64];
        snprintf(msg, sizeof(msg), ok ? "UART1 ACTIVE (%lu 8N1)" : "UART1 INIT FAILED",
                 (unsigned long)current_uart_baud);
        send_http_text(client_fd, ok ? 200 : 500, ok ? "OK" : "ERR", "text/plain", msg);
      } else {
        uart_exit_to_swd();
        bool swd_ok = swd_connect_and_init_dap();
        char msg[64];
        snprintf(msg, sizeof(msg), "SWD ACTIVE (%s, DPIDR=0x%08lX)",
                 swd_ok ? "ONLINE" : "Offline", (unsigned long)cached_dpidr);
        send_http_text(client_fd, 200, "OK", "text/plain", msg);
      }

    } else if (strncmp(req_buf, "POST /api/swd_speed", 19) == 0) {
      uint32_t preset = (uint32_t)swd_target_speed;
      char *pp = strstr(req_buf, "preset=");
      if (pp && pp < req_buf + header_end) {
        preset = strtoul(pp + 7, nullptr, 10);
      }
      if (preset > (uint32_t)SWD_SPEED_8M) preset = (uint32_t)SWD_SPEED_4M;
      swd_set_speed_preset(static_cast<SwdSpeedPreset>(preset));
      if (!uart_mode_active && !remote_debugger_active) {
        swd_connect_and_init_dap();
      }
      char jbuf[240];
      snprintf(jbuf, sizeof(jbuf),
               "{\"ok\":true,\"preset\":%u,\"label\":\"%s\",\"active\":\"%s\",\"swclk_khz\":%lu,"
               "\"dedic_gpio\":%s,\"swd_backend\":\"%s\"}",
               (unsigned)swd_target_speed,
               swd_speed_name((SwdSpeedPreset)swd_target_speed),
               swd_speed_name((SwdSpeedPreset)swd_active_speed),
               (unsigned long)swd_active_khz(),
               swd_dedic_active ? "true" : "false",
               swd_backend_name());
      send_http_text(client_fd, 200, "OK", "application/json", jbuf);

    } else if (strncmp(req_buf, "POST /api/swd_backend", 21) == 0) {
      bool want_dedic = false;
      char *pm = strstr(req_buf, "mode=");
      if (pm && pm < req_buf + header_end) {
        want_dedic = (strncmp(pm + 5, "dedic", 5) == 0 || pm[5] == '1');
      }
      esp_err_t err = ESP_OK;
      bool ok = swd_set_backend(want_dedic, &err);
      char jbuf[224];
      snprintf(jbuf, sizeof(jbuf),
               "{\"ok\":%s,\"swd_backend\":\"%s\",\"swd_use_dedic_gpio\":%s,\"dedic_gpio\":%s,\"err\":\"%s\"}",
               ok ? "true" : "false",
               swd_backend_name(),
               swd_use_dedic_gpio ? "true" : "false",
               swd_dedic_active ? "true" : "false",
               esp_err_to_name(err));
      send_http_text(client_fd, ok ? 200 : 500, ok ? "OK" : "ERR", "application/json", jbuf);

    } else if (strncmp(req_buf, "POST /api/spi_loader", 20) == 0) {
      bool want_fast = false;
      char *pm = strstr(req_buf, "mode=");
      if (pm && pm < req_buf + header_end) {
        want_fast = (strncmp(pm + 5, "fast", 4) == 0 || pm[5] == '1');
      }
      spi_set_fast_loader(want_fast);
      char jbuf[160];
      snprintf(jbuf, sizeof(jbuf),
               "{\"ok\":true,\"spi_loader\":\"%s\",\"spi_use_fast_loader\":%s}",
               spi_loader_name(), spi_use_fast_loader ? "true" : "false");
      send_http_text(client_fd, 200, "OK", "application/json", jbuf);

    } else if (strncmp(req_buf, "POST /api/swd_config", 20) == 0) {
      bool ok = true;
      esp_err_t err = ESP_OK;
      char *pb = strstr(req_buf, "backend=");
      if (pb && pb < req_buf + header_end) {
        bool want_dedic = (strncmp(pb + 8, "dedic", 5) == 0 || pb[8] == '1');
        ok = swd_set_backend(want_dedic, &err);
      }
      char *pl = strstr(req_buf, "loader=");
      if (pl && pl < req_buf + header_end) {
        bool want_fast = (strncmp(pl + 7, "fast", 4) == 0 || pl[7] == '1');
        spi_set_fast_loader(want_fast);
      }
      char jbuf[256];
      snprintf(jbuf, sizeof(jbuf),
               "{\"ok\":%s,\"swd_backend\":\"%s\",\"spi_loader\":\"%s\",\"dedic_gpio\":%s,\"err\":\"%s\"}",
               ok ? "true" : "false", swd_backend_name(), spi_loader_name(),
               swd_dedic_active ? "true" : "false", esp_err_to_name(err));
      send_http_text(client_fd, ok ? 200 : 500, ok ? "OK" : "ERR", "application/json", jbuf);

    } else if (strncmp(req_buf, "POST /api/swd_probe", 19) == 0 || strncmp(req_buf, "GET /api/swd_diag", 17) == 0) {
      SwdDiagStats st = swd_run_probe();
      char jbuf[680];
      snprintf(jbuf, sizeof(jbuf),
               "{\"connected\":%s,\"swd_backend\":\"%s\",\"spi_loader\":\"%s\",\"dedic_gpio\":%s,"
               "\"swclk_khz\":%lu,\"dpidr\":\"0x%08lX\",\"chip_id\":\"0x%08lX\",\"chip_id_ok\":%s,"
               "\"ack_ok\":%lu,\"ack_wait\":%lu,\"ack_fault\":%lu,\"ack_no_ack_high\":%lu,"
               "\"ack_no_ack_low\":%lu,\"ack_other\":%lu,\"parity_err\":%lu,"
               "\"dio_idle_before\":%u,\"dio_idle_after\":%u,\"dedic_err\":\"%s\","
               "\"out_mask\":\"0x%lX/0x%lX\",\"in_mask\":\"0x%lX\","
               "\"oen_sel\":\"%u/%u\",\"clk_out_sel\":%u,\"dio_out_sel\":%u,"
               "\"loop_checked\":%s,\"loop_ok\":%s,\"loop_lo\":%u,\"loop_hi\":%u,\"loop_z0\":%u,\"loop_z1\":%u}",
               st.connected ? "true" : "false",
               swd_backend_name(), spi_loader_name(),
               swd_dedic_active ? "true" : "false",
               (unsigned long)st.swclk_khz,
               (unsigned long)st.dpidr,
               (unsigned long)st.chip_id,
               st.chip_id_ok ? "true" : "false",
               (unsigned long)st.ack_ok,
               (unsigned long)st.ack_wait,
               (unsigned long)st.ack_fault,
               (unsigned long)st.ack_no_ack_high,
               (unsigned long)st.ack_no_ack_low,
               (unsigned long)st.ack_other,
               (unsigned long)st.parity_err,
               (unsigned)st.dio_idle_before,
               (unsigned)st.dio_idle_after,
               esp_err_to_name(st.last_dedic_err),
               (unsigned long)st.clk_out_mask,
               (unsigned long)st.dio_out_mask,
               (unsigned long)st.dio_in_mask,
               (unsigned)st.clk_oen_sel,
               (unsigned)st.dio_oen_sel,
               (unsigned)st.clk_out_sel,
               (unsigned)st.dio_out_sel,
               st.loop_checked ? "true" : "false",
               st.loop_ok ? "true" : "false",
               (unsigned)st.loop_lo,
               (unsigned)st.loop_hi,
               (unsigned)st.loop_z0,
               (unsigned)st.loop_z1);
      send_http_text(client_fd, 200, "OK", "application/json", jbuf);

    } else if (strncmp(req_buf, "POST /api/fast_mode", 19) == 0) {
      SwdSpeedPreset next = (swd_target_speed == SWD_SPEED_500K) ? SWD_SPEED_4M : SWD_SPEED_500K;
      swd_set_speed_preset(next);
      send_http_text(client_fd, 200, "OK", "text/plain",
                     (next == SWD_SPEED_4M)
                         ? (swd_use_dedic_gpio ? "FAST (4 MHz Dedicated GPIO)" : "FAST (~1.7MHz, 0us Legacy)")
                         : "SLOW (~500kHz, 1us Safe)");

    } else if (strncmp(req_buf, "GET /api/diag", 13) == 0) {
      SwdLock lock;
      bool conn = swd_connect_and_init_dap();
      uint32_t dp_stat = 0, dhcsr = 0, sp = 0, rv = 0, sram0 = 0, optr = 0, iwdg_sts = 0;
      swd_transfer(SWD_DP_CTRL_STAT_R, &dp_stat);
      bool ok_dh  = swd_read_mem32(CORTEX_M_DHCSR_ADDR, &dhcsr, false);
      bool ok_sp  = swd_read_mem32(0x08000000UL, &sp, false);
      bool ok_rv  = swd_read_mem32(0x08000004UL, &rv, false);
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
               ok_dh ? "OK" : "ERR", (unsigned long)dhcsr,
               ok_opt ? "OK" : "ERR", (unsigned long)optr,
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
      char json[260];
      snprintf(json, sizeof(json),
               "{\"ok\":%s,\"jedec\":\"0x%06lX\",\"size_bytes\":%lu,\"swapped\":%s,"
               "\"pll_48m\":%s,\"hw_spi2\":%s,\"spi_mhz\":%u,\"loader_v2\":%s,\"spi_loader\":\"%s\"}",
               ok ? "true" : "false", (unsigned long)jedec,
               (unsigned long)sz, spi_pins_swapped ? "true" : "false",
               spi_pll_48m ? "true" : "false", spi_hw_spi2 ? "true" : "false",
               (unsigned)spi_clock_mhz,
               spi_loader_active_is_fast ? "true" : "false",
               spi_loader_name());
      send_http_text(client_fd, 200, "OK", "application/json", json);

    } else if (strncmp(req_buf, "POST /api/spi_erase_64k", 23) == 0) {
      uint32_t blk_addr = 0;
      bool preserve = true;
      char *pa = strstr(req_buf, "addr=");
      if (pa && pa < req_buf + header_end) blk_addr = strtoul(pa + 5, nullptr, 10);
      char *pp = strstr(req_buf, "preserve_settings=");
      if (pp && pp < req_buf + header_end) preserve = (strtoul(pp + 18, nullptr, 10) != 0);

      if (!spi_use_fast_loader) {
        send_http_text(client_fd, 409, "Conflict", "text/plain", "ERR_LEGACY_LOADER_NO_64K");
      } else if ((blk_addr & 0xFFFFUL) != 0UL || blk_addr >= SPI_FLASH_TOTAL_SIZE) {
        send_http_text(client_fd, 400, "Bad Request", "text/plain", "ERR_BAD_64K_ADDR");
      } else if (preserve && blk_addr == SPI_PRESERVED_BLOCK_ADDR) {
        send_http_text(client_fd, 403, "Forbidden", "text/plain", "ERR_PRESERVED_BLOCK");
      } else {
        remote_debugger_active = true;
        if ((!spi_loader_running || !spi_loader_active_is_fast) && !spi_loader_boot()) {
          send_http_text(client_fd, 503, "Unavailable", "text/plain", "ERR_LOADER_BOOT");
        } else if (!spi_flash_erase_64k(blk_addr, preserve)) {
          send_http_text(client_fd, 500, "ERR", "text/plain", "ERR_SPI_ERASE_64K");
        } else {
          send_http_text(client_fd, 200, "OK", "text/plain", "BLOCK64K_OK");
        }
      }

    } else if (strncmp(req_buf, "GET /api/spi_dump", 17) == 0) {
      uint32_t d_addr = 0, d_len = 0;
      char *pa = strstr(req_buf, "addr=");
      char *pl = strstr(req_buf, "len=");
      if (pa && pa < req_buf + header_end) d_addr = strtoul(pa + 5, nullptr, 0);
      if (pl && pl < req_buf + header_end) d_len  = strtoul(pl + 4, nullptr, 0);
      stream_spiflash_range(client_fd, d_addr, d_len, false);

    } else if (strncmp(req_buf, "GET /dump_spiflash.bin", 22) == 0) {
      uint32_t d_addr = 0, d_len = 0;
      char *pa = strstr(req_buf, "addr=");
      char *pl = strstr(req_buf, "len=");
      char *ps = strstr(req_buf, "size=");
      if (pa && pa < req_buf + header_end) d_addr = strtoul(pa + 5, nullptr, 0);
      if (pl && pl < req_buf + header_end) d_len  = strtoul(pl + 4, nullptr, 0);
      else if (ps && ps < req_buf + header_end) d_len = strtoul(ps + 5, nullptr, 0);
      stream_spiflash_range(client_fd, d_addr, d_len, true);

     } else if (strncmp(req_buf, "POST /api/spi_write_sector", 26) == 0) {

  uint32_t spi_addr = 0;
  bool pre_erased = false;
  char *pa = strstr(req_buf, "addr=");
  if (pa && pa < req_buf + header_end) spi_addr = strtoul(pa + 5, nullptr, 10);
  char *pe = strstr(req_buf, "pre_erased=");
  if (pe && pe < req_buf + header_end) pre_erased = (strtoul(pe + 11, nullptr, 10) != 0);

  if (content_len == 0 || content_len > SPI_BATCH_MAX_BYTES || (spi_addr & 0xFFF) != 0 || sector_buf == nullptr) {
    send_http_text(client_fd, 400, "Bad Request", "text/plain", "ERR_BAD_ARGS");
  } else {
    remote_debugger_active = true;
    int already_in_buf = total_read - header_end;
    if (already_in_buf > (int)content_len) already_in_buf = content_len;
    if (already_in_buf > 0) memcpy(sector_buf, req_buf + header_end, already_in_buf);

    bool rx_ok = true;
    if ((uint32_t)already_in_buf < content_len) {
      rx_ok = recv_exact(client_fd, sector_buf + already_in_buf, content_len - already_in_buf);
    }

    if (!rx_ok) {
      ESP_LOGE("swd", "HTTP RX failed @ 0x%06lX (len=%lu)", (unsigned long)spi_addr, (unsigned long)content_len);
      send_http_text(client_fd, 408, "Timeout", "text/plain", "ERR_HTTP_RX");
    } else {
      if (!spi_loader_running && !spi_loader_boot()) {
        send_http_text(client_fd, 503, "Unavailable", "text/plain", "ERR_LOADER_BOOT");
      } else {
        const char *err_stage = "ERR_UNKNOWN";
        bool all_ok = spi_flash_write_batch_robust(spi_addr, sector_buf, content_len, pre_erased, &err_stage);
        vTaskDelay(pdMS_TO_TICKS(1));

        if (all_ok) {
          send_http_text(client_fd, 200, "OK", "text/plain", "SECTOR_OK");
        } else {
          char emsg[64];
          snprintf(emsg, sizeof(emsg), "%s@0x%06lX", err_stage, (unsigned long)spi_addr);
          ESP_LOGE("swd", "SPI write failed: %s", emsg);
          send_http_text(client_fd, 500, "ERR", "text/plain", emsg);
        }
      }
    }
  }

    } else if (strncmp(req_buf, "POST /api/spi_finish", 20) == 0) {
      spi_erased_64k_mask = 0ULL;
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
      remote_debugger_active = false;
    } else if (strncmp(req_buf, "POST /api/unlock", 16) == 0) {
      uint32_t ctrl = 0;
      bool ok = n32_unlock_flash(&ctrl);
      char msg[64];
      snprintf(msg, sizeof(msg), "%s (FLASH_CTRL=0x%08lX)", ok ? "UNLOCKED" : "FAIL", (unsigned long)ctrl);
      send_http_text(client_fd, ok ? 200 : 500, ok ? "OK" : "ERR", "text/plain", msg);

    } else if (strncmp(req_buf, "POST /api/reset", 15) == 0) {
      bool ok = swd_reset_target();
      send_http_text(client_fd, ok ? 200 : 500, ok ? "OK" : "ERR", "text/plain", ok ? "RESET_OK" : "FAIL");
      remote_debugger_active = false;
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

    // Add inside web_flasher_server_task() in n32_swd_bridge.h:
    } else if (strncmp(req_buf, "GET /api/spi_read_sector", 24) == 0) {
      uint32_t spi_addr = 0;
      char *pa = strstr(req_buf, "addr=");
      if (pa && pa < req_buf + header_end) spi_addr = strtoul(pa + 5, nullptr, 10);
    
      if (!spi_loader_running || (spi_addr & 0xFFF) != 0 || sector_buf == nullptr) {
        send_http_text(client_fd, 400, "Bad Request", "text/plain", "Loader not active or unaligned addr");
      } else if (!spi_flash_read_sector(spi_addr, sector_buf, 4096)) {
      send_http_text(client_fd, 500, "ERR", "text/plain", "SPI Sector Read Failed");
      } else {
          char hdr[192];
          int hlen = snprintf(hdr, sizeof(hdr),
                        "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n"
                        "Content-Length: 4096\r\nAccess-Control-Allow-Origin: *\r\n"
                        "Access-Control-Allow-Private-Network: true\r\n"
                        "Connection: close\r\n\r\n");
          send_all(client_fd, hdr, hlen);
          send_all(client_fd, sector_buf, 4096);
           }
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
    uart_exit_to_swd();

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
    uart_exit_to_swd();
    swd_pins_init();

    bool connected = true;
    while (connected) {
      int len = ::lwip_recv(client_fd, rx_buf, sizeof(rx_buf), 0);
      if (len <= 0) break;

      int tx_len = 0;
      for (int i = 0; i < len; i++) {
        char c = (char)rx_buf[i];
        switch (c) {
          case 'O': swd_dio_output(); break;
          case 'o': swd_dio_input();  break;
          case 'c': tx_buf[tx_len++] = swd_dio_read() ? '1' : '0'; break;
          case 'd': swd_set_clk_dio(0, 0); break;
          case 'e': swd_set_clk_dio(0, 1); break;
          case 'f': swd_set_clk_dio(1, 0); break;
          case 'g': swd_set_clk_dio(1, 1); break;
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
