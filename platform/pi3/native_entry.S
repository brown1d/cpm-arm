/* SPDX-License-Identifier: GPL-3.0-or-later */
.syntax unified
.arm
.text
.global cpm_enter_arm
.type cpm_enter_arm, %function
cpm_enter_arm:
    mov sp, r2
    adr lr, .Lreturned
    bx r1
.Lreturned:
    mov r0, #0
    mov r1, #0
    bl bdos
    udf #0
.size cpm_enter_arm, . - cpm_enter_arm
