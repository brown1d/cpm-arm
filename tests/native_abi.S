/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../apps/arm/header.inc"

.global _start
.type _start, %function
_start:
    tst sp, #7
    bne .Lalignment
    push {r4-r6, lr}
    mov r4, r0
    ldr r5, [r0, #CPM_ARM_BDOS_OFFSET]
    adr r1, .Ltail
    add r2, r4, #CPM_ARM_TAIL_OFFSET
    mov r3, #21
.Lcompare:
    ldrb ip, [r1], #1
    ldrb r0, [r2], #1
    cmp ip, r0
    bne .Lfail
    subs r3, r3, #1
    bne .Lcompare

    add r6, r4, #CPM_ARM_FCB1_OFFSET
    ldrb r1, [r6, #1]
    cmp r1, #'P'
    bne .Lfail
    ldrb r1, [r4, #CPM_ARM_FCB2_OFFSET + 1]
    cmp r1, #'S'
    bne .Lfail

    mov r0, #12
    blx r5
    movw r1, #0xff22
    cmp r0, r1
    bne .Lfail

    mov r0, #15
    mov r1, r6
    blx r5
    cmp r0, #3
    bhi .Lfail
    mov r0, #20
    mov r1, r6
    blx r5
    cmp r0, #0
    bne .Lfail
    ldrb r0, [r4, #CPM_ARM_TAIL_OFFSET]
    cmp r0, #'!'
    bne .Lfail
    ldrb r0, [r4, #CPM_ARM_TAIL_OFFSET + 127]
    cmp r0, #'Z'
    bne .Lfail
    mov r0, #16
    mov r1, r6
    blx r5
    cmp r0, #3
    bhi .Lfail
    adr r1, .Lsuccess
    b .Lprint
.Lfail:
    adr r1, .Lfailure
.Lprint:
    mov r0, #9
    blx r5
    pop {r4-r6, pc}
.Lalignment:
    bx lr
.size _start, . - _start

.balign 4
.Ltail: .byte 20
        .ascii "PROBE.DAT SECOND.DAT"
.balign 4
.Lsuccess: .ascii "ABI OK\r\n$"
.balign 4
.Lfailure: .ascii "ABI FAILED\r\n$"
