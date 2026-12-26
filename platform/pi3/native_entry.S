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
    bl m3_warm_start
    udf #0
.size cpm_enter_arm, . - cpm_enter_arm
