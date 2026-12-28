@ SPDX-License-Identifier: GPL-3.0-or-later
.syntax unified
.arm
.text
.global _start, __bss_start, __bss_end, cpm_start, preinit_check
_start:
    push {r4, lr}
    mov r4, r0
    ldr r1, =__bss_start
    ldr r2, =__bss_end
    mov r3, #0
clear:
    cmp r1, r2
    strblo r3, [r1], #1
    blo clear
    bl preinit_check
    mov r0, r4
    bl cpm_start
    pop {r4, pc}
.ltorg
