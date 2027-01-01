/* N32G031K8 8 KB SRAM SPI Flash Loader Linker Script
 *
 * 8 KB SRAM layout (0x20000000 .. 0x20001FFF):
 *   0x20000000 - 0x200004FF : Loader code + rodata (1280 B max)
 *   0x20000500 - 0x200005FF : Mailbox control block (256 B)
 *   0x20000600 - 0x20000DFF : Ping-pong Buffer A (2048 B = 8 x 256 B pages)
 *   0x20000E00 - 0x200015FF : Ping-pong Buffer B (2048 B = 8 x 256 B pages)
 *   0x20001600 - 0x20001FFF : Loader stack (2560 B, MSP starts at 0x20002000)
 */

ENTRY(_start)

MEMORY
{
  CODE_RAM (rx) : ORIGIN = 0x20000000, LENGTH = 1280
}

SECTIONS
{
  .text 0x20000000 :
  {
    KEEP(*(.text.entry))
    *(.text .text.*)
    *(.rodata .rodata.*)
    . = ALIGN(4);
  } > CODE_RAM

  /* Loader must have zero .data/.bss (all state lives in mailbox/stack/regs) */
  .data : { *(.data .data.*) } > CODE_RAM
  .bss  : { *(.bss .bss.* COMMON) } > CODE_RAM

  ASSERT(SIZEOF(.data) == 0, "SRAM loader must not use initialized .data")
  ASSERT(SIZEOF(.bss)  == 0, "SRAM loader must not use .bss")
  ASSERT(SIZEOF(.text) <= 1280, "SRAM loader code exceeds 1280 B budget (0x20000500 mailbox)")

  /DISCARD/ :
  {
    *(.ARM.exidx* .ARM.extab* .comment .note*)
  }
}
