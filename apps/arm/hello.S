/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "header.inc"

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
    push {r4-r6, lr}
    ldr r4, [r0, #CPM_ARM_BDOS_OFFSET]
    add r5, r0, #CPM_ARM_TAIL_OFFSET
    ldrb r6, [r5], #1

    mov r0, #9
    adr r1, .Lhello
    blx r4
.Lnext:
    cmp r6, #0
    beq .Ldone
    mov r0, #2
    ldrb r1, [r5], #1
    blx r4
    subs r6, r6, #1
    b .Lnext
.Ldone:
    mov r0, #9
    adr r1, .Lnewline
    blx r4
#ifdef CPM_APP_THUMB
    movs r0, #0
    movs r1, #0
    blx r4
#endif
    pop {r4-r6, pc}
.size _start, . - _start

.align 2
.Lhello: .ascii "Hello, $"
.Lnewline: .ascii "\r\n$"
