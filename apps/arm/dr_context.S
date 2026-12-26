/* SPDX-License-Identifier: GPL-3.0-or-later */
.syntax unified
.arm
.text

.global dr_setjmp
.type dr_setjmp, %function
dr_setjmp:
    mov r1, sp
    stmia r0, {r1, r4-r11, lr}
    mov r0, #0
    bx lr
.size dr_setjmp, . - dr_setjmp

.global dr_longjmp
.type dr_longjmp, %function
dr_longjmp:
    ldmia r0, {r2, r4-r11, lr}
    mov sp, r2
    @ ED's private context API deliberately uses zero for RESTART.
    mov r0, r1
    bx lr
.size dr_longjmp, . - dr_longjmp
