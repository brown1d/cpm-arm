/* SPDX-License-Identifier: GPL-3.0-or-later */
ENTRY(_start)
SECTIONS
{
    . = 0x00400100;
    .image : {
        __image_start = .;
        KEEP(*(.cpm.arm.header))
        *(.text .text.*)
        *(.rodata .rodata.*)
        *(.data .data.*)
        __image_size = ABSOLUTE(. - __image_start);
    }
    .bss (NOLOAD) : {
        __bss_start = .;
        *(.bss .bss.* COMMON)
        __bss_end = .;
    }
    ASSERT(__bss_end <= 0x013fc000, "ARM application overlaps its stack")
}
