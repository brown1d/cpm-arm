/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "header.inc"

.global _start
.type _start, %function
_start:
    ldr r1, =__bss_start
    ldr r2, =__bss_end
    mov r3, #0
1:
    cmp r1, r2
    strblo r3, [r1], #1
    blo 1b
    b app_main
.size _start, . - _start
