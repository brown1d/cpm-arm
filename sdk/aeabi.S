/* SPDX-License-Identifier: GPL-3.0-or-later */
.syntax unified
.arm
.macro function name
    .section .text.\name,"ax",%progbits
    .global \name
    .type \name, %function
\name:
.endm
function __aeabi_uidiv
    udiv r0, r0, r1
    bx lr
function __aeabi_idiv
    sdiv r0, r0, r1
    bx lr
function __aeabi_uidivmod
    udiv r2, r0, r1
    mls r1, r2, r1, r0
    mov r0, r2
    bx lr
function __aeabi_idivmod
    sdiv r2, r0, r1
    mls r1, r2, r1, r0
    mov r0, r2
    bx lr
.macro longdiv name, target
    function \name
    push {r4, lr}
    sub sp, sp, #16
    add r4, sp, #8
    str r4, [sp]
    bl \target
    ldr r2, [sp, #8]
    ldr r3, [sp, #12]
    add sp, sp, #16
    pop {r4, pc}
.endm
longdiv __aeabi_uldivmod, cpm_udivmod
longdiv __aeabi_ldivmod, cpm_sdivmod
.macro alias name, target
    function \name
    b \target
.endm
alias __aeabi_memcpy, memcpy
alias __aeabi_memcpy4, memcpy
alias __aeabi_memcpy8, memcpy
alias __aeabi_memmove, memmove
alias __aeabi_memmove4, memmove
alias __aeabi_memmove8, memmove
.macro set name, clear
    function \name
.if \clear
    mov r2, #0
.endif
    mov r3, r1
    mov r1, r2
    mov r2, r3
    b memset
.endm
set __aeabi_memset, 0
set __aeabi_memset4, 0
set __aeabi_memset8, 0
set __aeabi_memclr, 1
set __aeabi_memclr4, 1
set __aeabi_memclr8, 1

function __aeabi_llsr
    cmp r2, #32
    bhs 1f
    rsb r3, r2, #32
    lsr r0, r0, r2
    orr r0, r0, r1, lsl r3
    lsr r1, r1, r2
    bx lr
1:
    sub r2, r2, #32
    lsr r0, r1, r2
    mov r1, #0
    bx lr

function __aeabi_lasr
    cmp r2, #32
    bhs 1f
    rsb r3, r2, #32
    lsr r0, r0, r2
    orr r0, r0, r1, lsl r3
    asr r1, r1, r2
    bx lr
1:
    sub r2, r2, #32
    asr r0, r1, r2
    asr r1, r1, #31
    bx lr

function __aeabi_llsl
    cmp r2, #32
    bhs 1f
    rsb r3, r2, #32
    lsl r1, r1, r2
    orr r1, r1, r0, lsr r3
    lsl r0, r0, r2
    bx lr
1:
    sub r2, r2, #32
    lsl r1, r0, r2
    mov r0, #0
    bx lr

function __aeabi_lmul
    push {r4, lr}
    umull r4, lr, r0, r2
    mla lr, r0, r3, lr
    mla r1, r1, r2, lr
    mov r0, r4
    pop {r4, pc}
