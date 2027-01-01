/*
 * N32G031K8 High-Speed SRAM-Resident SPI NOR Flash Loader (v2 / "RAZ2")
 *
 * Runs entirely from 0x20000000..0x200004FF inside N32G031K8's 8 KB SRAM with
 * zero modifications to internal 64 KB MCU Flash.
 *
 * Features:
 *   - Safely configures 48 MHz HSI PLL (FLASH latency=2 + prefetch)
 *   - Drives PB4 LOW (switched Flash rail) and initializes hardware SPI2 at
 *     12 MHz (PCLK2 / 4, strictly within N32G031's 18 MHz datasheet SPI max)
 *   - Automatic fallback to 48 MHz GPIO bit-bang if PA10/PA11 are swapped
 *   - On-chip multi-page programming (up to 2048 B / 8 pages per command)
 *     with automatic all-0xFF page skipping and local WIP polling
 *   - On-chip 4 KB Sector Erase (0x20) and 64 KB Block Erase (0xD8)
 *   - Ping-pong Buffer A (0x20000600, 2 KB) and Buffer B (0x20000E00, 2 KB)
 *   - Continuous IWDG reload (0xAAAA) in every polling/wait loop
 */

#include <stdint.h>

typedef struct {
    volatile uint32_t CTRL;       /* +0x00 */
    volatile uint32_t CFG;        /* +0x04 */
    volatile uint32_t CLKINT;     /* +0x08 */
    volatile uint32_t APB2PRST;   /* +0x0C */
    volatile uint32_t APB1PRST;   /* +0x10 */
    volatile uint32_t AHBPCLKEN;  /* +0x14 */
    volatile uint32_t APB2PCLKEN; /* +0x18 */
} n32_rcc_t;

typedef struct {
    volatile uint32_t PMODE;  /* +0x00 */
    volatile uint32_t POTYPE; /* +0x04 */
    volatile uint32_t SR;     /* +0x08 */
    volatile uint32_t PUPD;   /* +0x0C */
    volatile uint32_t PID;    /* +0x10 */
    volatile uint32_t POD;    /* +0x14 */
    volatile uint32_t PBSC;   /* +0x18 */
    volatile uint32_t PLOCK;  /* +0x1C */
    volatile uint32_t AFL;    /* +0x20 */
    volatile uint32_t AFH;    /* +0x24 */
    volatile uint32_t PBC;    /* +0x28 */
} n32_gpio_t;

typedef struct {
    volatile uint16_t CTRL1;  /* +0x00 */
    uint16_t _r0;
    volatile uint16_t CTRL2;  /* +0x04 */
    uint16_t _r1;
    volatile uint16_t STS;    /* +0x08 */
    uint16_t _r2;
    volatile uint16_t DAT;    /* +0x0C */
} n32_spi_t;

#define RCC_REGS    ((n32_rcc_t *)0x40021000UL)
#define FLASH_AC    (*(volatile uint32_t *)0x40022000UL)
#define GPIOA_REGS  ((n32_gpio_t *)0x40010800UL)
#define GPIOB_REGS  ((n32_gpio_t *)0x40010C00UL)
#define SPI2_REGS   ((n32_spi_t *)0x40014400UL)
#define IWDG_KEY    (*(volatile uint32_t *)0x40003000UL)

/* Fixed SRAM Memory Map */
#define LOADER_MB_ADDR      0x20000500UL
#define LOADER_BUFA_ADDR    0x20000600UL
#define LOADER_BUFB_ADDR    0x20000E00UL
#define LOADER_BUF_END      0x20001600UL
#define LOADER_BUF_SIZE     2048UL
#define LOADER_MAGIC        0x52415A32UL /* "RAZ2" */

/* Mailbox Commands */
#define CMD_NONE            0UL
#define CMD_INIT            1UL
#define CMD_READ_BUF        2UL
#define CMD_PROG_BUF        3UL
#define CMD_ERASE_4K        4UL
#define CMD_ERASE_64K       5UL
#define CMD_JEDEC           6UL

/* Mailbox Status Codes */
#define ERR_OK              0UL
#define ERR_BAD_CMD         1UL
#define ERR_BAD_ARGS        2UL
#define ERR_WIP_TIMEOUT     3UL
#define ERR_NO_FLASH        4UL

/* Result1 Flags */
#define FLAG_PLL_48M        (1UL << 0)
#define FLAG_HW_SPI2        (1UL << 1)
#define FLAG_SWAPPED        (1UL << 2)

typedef struct {
    volatile uint32_t cmd;      /* +0x00: Host writes cmd != 0; MCU clears to 0 when done */
    volatile uint32_t status;   /* +0x04: 0=OK, else ERR_* */
    volatile uint32_t spi_addr; /* +0x08: 24-bit SPI NOR address */
    volatile uint32_t buf_addr; /* +0x0C: SRAM buffer address (Buf A or Buf B) */
    volatile uint32_t length;   /* +0x10: Transfer length (<= 2048) */
    volatile uint32_t result0;  /* +0x14: JEDEC ID / status */
    volatile uint32_t result1;  /* +0x18: Flags (PLL/SPI2/Swapped/MHz) */
    volatile uint32_t magic;    /* +0x1C: LOADER_MAGIC ("RAZ2") once live */
} loader_mailbox_t;

static __attribute__((noinline)) void feed_wdt(void) {
    IWDG_KEY = 0x0000AAAAUL;
}

static __attribute__((noinline)) uint32_t wait_reg_eq(volatile uint32_t *reg, uint32_t mask, uint32_t expect) {
    for (uint32_t t = 0; t < 150000UL; t++) {
        if ((*reg & mask) == expect) return 1U;
        if ((t & 0x3FFU) == 0U) feed_wdt();
    }
    return 0U;
}

static __attribute__((noinline)) uint8_t spi_byte(uint8_t tx) {
    n32_spi_t *spi2 = SPI2_REGS;
    if (spi2->CTRL1 & 0x40U) {
        while ((spi2->STS & 0x02U) == 0U) {}
        spi2->DAT = tx;
        while ((spi2->STS & 0x01U) == 0U) {}
        return (uint8_t)spi2->DAT;
    }

    /* Fast 48 MHz Mode-0 bit-bang fallback for swapped PA10=MOSI / PA11=MISO */
    n32_gpio_t *gpioa = GPIOA_REGS;
    uint32_t rx = 0U;
    for (uint32_t i = 0; i < 8U; i++) {
        if (tx & 0x80U) gpioa->PBSC = (1UL << 10);
        else            gpioa->PBC  = (1UL << 10);
        tx <<= 1U;
        gpioa->PBSC = (1UL << 9);
        rx = (rx << 1U) | ((gpioa->PID >> 11) & 1U);
        gpioa->PBC  = (1UL << 9);
    }
    return (uint8_t)rx;
}

static __attribute__((noinline)) void spi_cs_low(void) {
    GPIOA_REGS->PBC = (1UL << 8);
}

static __attribute__((noinline)) void spi_cs_end(void) {
    n32_spi_t *spi2 = SPI2_REGS;
    if (spi2->CTRL1 & 0x40U) {
        while (spi2->STS & 0x80U) {}
    }
    GPIOA_REGS->PBSC = (1UL << 8);
}

static __attribute__((noinline)) void spi_cmd1(uint8_t cmd) {
    spi_cs_low();
    spi_byte(cmd);
    spi_cs_end();
}

static __attribute__((noinline)) void spi_cmd_addr(uint8_t cmd, uint32_t addr) {
    spi_cs_low();
    spi_byte(cmd);
    spi_byte((uint8_t)(addr >> 16));
    spi_byte((uint8_t)(addr >> 8));
    spi_byte((uint8_t)(addr));
}

static __attribute__((noinline)) uint32_t spi_wait_wip(uint32_t max_polls) {
    while (max_polls--) {
        if ((max_polls & 0xFFU) == 0U) feed_wdt();
        spi_cs_low();
        spi_byte(0x05U);
        uint8_t sr = spi_byte(0xFFU);
        spi_cs_end();
        if ((sr & 0x01U) == 0U) return ERR_OK;
    }
    return ERR_WIP_TIMEOUT;
}

static __attribute__((noinline)) uint32_t spi_read_jedec(void) {
    spi_cmd1(0xABU);
    for (uint32_t d = 0; d < 1200UL; d++) __asm volatile ("nop");
    spi_cs_low();
    spi_byte(0x9FU);
    uint32_t id = 0U;
    for (uint32_t i = 0; i < 3U; i++) id = (id << 8) | spi_byte(0xFFU);
    spi_cs_end();
    return id;
}

static void setup_spi_hw(uint32_t swapped) {
    n32_rcc_t  *rcc   = RCC_REGS;
    n32_gpio_t *gpioa = GPIOA_REGS;
    n32_gpio_t *gpiob = GPIOB_REGS;
    n32_spi_t  *spi2  = SPI2_REGS;

    rcc->APB2PCLKEN |= 0x0000040DUL; /* AFIO | GPIOA | GPIOB | SPI2 */

    /* PB4 push-pull LOW powers external SPI Flash rail */
    gpiob->PMODE  = (gpiob->PMODE & ~(3UL << 8)) | (1UL << 8);
    gpiob->POTYPE &= ~(1UL << 4);
    gpiob->PBC    = (1UL << 4);

    gpioa->POTYPE &= ~(0x0FUL << 8);
    gpioa->SR     &= ~(0x0FUL << 8);
    gpioa->PBSC   = (1UL << 8);

    if (!swapped) {
        /* PA8=Out(CS), PA9/10/11=AF0(SPI2), PU on PA10(MISO) */
        gpioa->PMODE = (gpioa->PMODE & ~(0xFFUL << 16)) | (0xA9UL << 16);
        gpioa->PUPD  = (gpioa->PUPD  & ~(0xFFUL << 16)) | (0x10UL << 16);
        gpioa->AFH  &= ~(0x0FFFUL << 4);
        rcc->APB2PRST |=  (1UL << 10);
        rcc->APB2PRST &= ~(1UL << 10);
        /* Master | SW NSS | SSEL | BR=PCLK2/4 (12 MHz @ 48 MHz) | SPIEN */
        spi2->CTRL1 = 0x034CU;
    } else {
        spi2->CTRL1  = 0U;
        gpioa->PMODE = (gpioa->PMODE & ~(0xFFUL << 16)) | (0x15UL << 16);
        gpioa->PUPD  = (gpioa->PUPD  & ~(0xFFUL << 16)) | (0x40UL << 16);
        gpioa->PBC   = (1UL << 9) | (1UL << 10);
    }
}

static uint32_t setup_pll_48mhz(void) {
    n32_rcc_t *rcc = RCC_REGS;

    rcc->CTRL |= 1UL;
    if (!wait_reg_eq(&rcc->CTRL, 2UL, 2UL)) return 0U;

    if ((rcc->CFG & 0x0000C008UL) != 0UL) {
        rcc->CFG &= ~7UL;
        wait_reg_eq(&rcc->CFG, 0x0000C008UL, 0UL);
    }

    rcc->CTRL &= ~(1UL << 24);
    wait_reg_eq(&rcc->CTRL, (1UL << 25), 0UL);

    /* Flash latency = 2 wait states (required for 48 MHz) + prefetch */
    FLASH_AC = (FLASH_AC & ~3UL) | 0x12UL;

    /* HCLK=PCLK1=PCLK2=SYSCLK, PLLSRC=HSI, PLLMUL=6 -> 48 MHz */
    rcc->CFG = (rcc->CFG & ~0x01FF3FF0UL) | 0x00030000UL;

    rcc->CTRL |= (1UL << 24);
    if (!wait_reg_eq(&rcc->CTRL, (1UL << 25), (1UL << 25))) return 0U;

    rcc->CFG = (rcc->CFG & ~7UL) | 2UL;
    return wait_reg_eq(&rcc->CFG, 0x0000C008UL, 0x00004000UL);
}

__attribute__((section(".text.entry"), noreturn))
void _start(void) {
    loader_mailbox_t *mb = (loader_mailbox_t *)LOADER_MB_ADDR;

    mb->status  = ERR_OK;
    mb->result0 = 0UL;
    mb->result1 = 0UL;
    mb->cmd     = CMD_NONE;
    __asm volatile ("dsb" ::: "memory");
    mb->magic   = LOADER_MAGIC;

    while (1) {
        feed_wdt();
        uint32_t cmd = mb->cmd;
        if (cmd == CMD_NONE) continue;

        uint32_t rc = ERR_OK;
        uint32_t sa = mb->spi_addr;
        uint32_t ba = mb->buf_addr;
        uint32_t ln = mb->length;

        if (cmd == CMD_INIT) {
            uint32_t pll_ok = setup_pll_48mhz();
            setup_spi_hw(0U);
            uint32_t loops = pll_ok ? 100000UL : 18000UL;
            while (loops--) {
                if ((loops & 0x3FFFU) == 0U) feed_wdt();
                __asm volatile ("nop");
            }

            uint32_t hw_spi = 1U;
            uint32_t swapped = 0U;
            uint32_t jedec = spi_read_jedec();
            if (jedec == 0x000000UL || jedec == 0xFFFFFFUL) {
                setup_spi_hw(1U);
                hw_spi = 0U;
                swapped = 1U;
                jedec = spi_read_jedec();
            }
            uint32_t mhz = hw_spi ? (pll_ok ? 12UL : 2UL) : (pll_ok ? 4UL : 1UL);
            mb->result0 = jedec;
            mb->result1 = (pll_ok ? FLAG_PLL_48M : 0UL) |
                          (hw_spi ? FLAG_HW_SPI2 : 0UL) |
                          (swapped ? FLAG_SWAPPED : 0UL) |
                          (mhz << 8);
            rc = (jedec != 0x000000UL && jedec != 0xFFFFFFUL) ? ERR_OK : ERR_NO_FLASH;
        } else if (cmd == CMD_READ_BUF || cmd == CMD_PROG_BUF) {
            if (ln == 0U || ln > LOADER_BUF_SIZE || ba < LOADER_BUFA_ADDR || (ba + ln) > LOADER_BUF_END) {
                rc = ERR_BAD_ARGS;
            } else if (cmd == CMD_READ_BUF) {
                uint8_t *dst = (uint8_t *)ba;
                spi_cmd_addr(0x03U, sa);
                for (uint32_t i = 0; i < ln; i++) dst[i] = spi_byte(0xFFU);
                spi_cs_end();
            } else {
                const uint8_t *src = (const uint8_t *)ba;
                while (ln > 0U) {
                    uint32_t chunk = 256UL - (sa & 0xFFUL);
                    if (chunk > ln) chunk = ln;
                    uint32_t all_ff = 1U;
                    for (uint32_t i = 0; i < chunk; i++) {
                        if (src[i] != 0xFFU) { all_ff = 0U; break; }
                    }
                    if (!all_ff) {
                        spi_cmd1(0x06U);
                        spi_cmd_addr(0x02U, sa);
                        for (uint32_t i = 0; i < chunk; i++) spi_byte(src[i]);
                        spi_cs_end();
                        rc = spi_wait_wip(200000UL);
                        if (rc != ERR_OK) break;
                    }
                    sa  += chunk;
                    src += chunk;
                    ln  -= chunk;
                    feed_wdt();
                }
            }
        } else if (cmd == CMD_ERASE_4K || cmd == CMD_ERASE_64K) {
            spi_cmd1(0x06U);
            spi_cmd_addr((cmd == CMD_ERASE_64K) ? 0xD8U : 0x20U, sa);
            spi_cs_end();
            rc = spi_wait_wip((cmd == CMD_ERASE_64K) ? 2000000UL : 500000UL);
        } else if (cmd == CMD_JEDEC) {
            mb->result0 = spi_read_jedec();
        } else {
            rc = ERR_BAD_CMD;
        }

        mb->status = rc;
        __asm volatile ("dsb" ::: "memory");
        mb->cmd = CMD_NONE;
    }
}
