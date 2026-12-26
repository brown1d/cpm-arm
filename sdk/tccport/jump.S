/* SPDX-License-Identifier: GPL-3.0-or-later */
.syntax unified
.arm
.text
.global setjmp, longjmp
.type setjmp, %function
setjmp:
    stmia r0!, {r4-r11, sp, lr}
    mov r0, #0
    bx lr
.type longjmp, %function
longjmp:
    ldmia r0!, {r4-r11, sp, lr}
    cmp r1, #0
    moveq r0, #1
    movne r0, r1
    bx lr
