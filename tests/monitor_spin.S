/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../apps/arm/header.inc"
#ifdef CPM_APP_THUMB
.thumb
#else
.arm
#endif
.global _start
.type _start, %function
#ifdef CPM_APP_THUMB
.thumb_func
#endif
_start:
    ldr r6, [r0, #CPM_ARM_BDOS_OFFSET]
    ldrb r7, [r0, #CPM_ARM_TAIL_OFFSET]
    movs r0, #9
    adr r1, .Lrunning
    blx r6
    ldr r4, =0x12345678
    movs r5, #0
    cmp r7, #0
    beq 1f
    adr r1, .Lrequest
    movs r0, #50
    blx r6
1:
    adds r5, #1
    b 1b
    .balign 4
.Lrequest:
    .hword 0x108
    .word 1, 0
    .balign 4
.Lrunning:
    .ascii "CPU SPIN\r\n$"
.size _start, . - _start
