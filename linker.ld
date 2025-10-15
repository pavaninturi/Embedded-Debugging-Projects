/*
 * Simplified Linker Script for ESP32 Bare-Metal
 */
MEMORY
{
  dram0_0_seg (RW) : org = 0x3FFB0000, len = 0x30000  /* Data RAM */
  iram0_2_seg (RX) : org = 0x400D0000, len = 0x20000  /* Instruction RAM */
}

ENTRY(_start) /* The entry point is our _start label in startup.S */

SECTIONS
{
  .text :
  {
    *(.text .text.*) /* All code sections go here */
  } > iram0_2_seg

  .rodata :
  {
    *(.rodata .rodata.*) /* All read-only data */
  } > dram0_0_seg

  .data :
  {
    *(.data .data.*) /* Initialized global/static variables */
  } > dram0_0_seg

  /* BSS section for uninitialized variables */
  .bss :
  {
    _bss_start = .; /* Define a symbol for the start of .bss */
    *(.bss .bss.*)
    *(COMMON)
    _bss_end = .;   /* Define a symbol for the end of .bss */
  } > dram0_0_seg
}