/* SPDX-License-Identifier: Apache-2.0 */
/* STM32F407VG: 1 MiB flash, 128 KiB SRAM (CCM RAM unused). */
ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 1024K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 128K
}

_stack_size = 4K;
_sram = ORIGIN(RAM);
_estack = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS
{
    .isr_vector : {
        KEEP(*(.isr_vector))
    } > FLASH

    .text : {
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    .ARM.exidx : {
        *(.ARM.exidx*)
    } > FLASH

    _sidata = LOADADDR(.data);

    .data : {
        . = ALIGN(4);
        _sdata = .;
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH

    /* Not cleared at reset: the HardFault record. Kept below .bss, so a stack
     * overflow runs through .bss before it reaches the record. Placed after
     * .data so it shares that segment and no loader writes RAM here. */
    .noinit (NOLOAD) : {
        . = ALIGN(4);
        *(.noinit*)
        . = ALIGN(4);
    } > RAM

    .bss (NOLOAD) : {
        . = ALIGN(4);
        _sbss = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM

    /* Fail the link if the stack would not fit above .bss. */
    ASSERT(_ebss + _stack_size <= _estack, "RAM overflow: no room for the stack")
}
