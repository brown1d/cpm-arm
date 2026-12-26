/* SPDX-License-Identifier: GPL-3.0-or-later */
.syntax unified
.arm
.text
.global cpm_debug_enter, cpm_debug_undefined, cpm_debug_return, cpm_debug_vector
.type cpm_debug_enter, %function
cpm_debug_enter:
    push {r4-r12, lr}
    ldr r1, =monitor_sp
    str sp, [r1]
    cpsid i, #0x1b
    ldr lr, [r0, #60]
    ldr r1, [r0, #64]
    msr spsr_cxsf, r1
    ldmia r0, {r0-r14}^
    nop
    movs pc, lr

.type cpm_debug_undefined, %function
cpm_debug_undefined:
    push {r0-r3}
    mrs r2, spsr
    tst r2, #0x20
    subne r1, lr, #2
    subeq r1, lr, #4
    ldr r3, =debug_bottom
    ldr r3, [r3]
    cmp r1, r3
    blo .Lchain
    ldr r3, =debug_top
    ldr r3, [r3]
    cmp r1, r3
    bhs .Lchain
    ldr r0, =debug_frame
    str r1, [r0, #60]
    str r2, [r0, #64]
    pop {r0-r3}
    push {r0}
    ldr r0, =debug_frame+4
    stmia r0, {r1-r14}^
    nop
    pop {r1}
    str r1, [r0, #-4]
    cps #0x1f
    cpsie i
    mov r0, #1
    b .Lmonitor
.Lchain:
    pop {r0-r3}
    b UndefinedInstructionStub

.type cpm_debug_return, %function
cpm_debug_return:
    mov r0, #2
.Lmonitor:
    ldr r1, =monitor_sp
    ldr sp, [r1]
    pop {r4-r12, pc}

.type cpm_debug_vector, %function
cpm_debug_vector:
    mov r1, #4
    ldr r2, [r1]
    str r0, [r1]
    mov r0, r2
    bx lr

.bss
.align 2
monitor_sp:
    .space 4

.text
.global cpm_debug_monitor
.type cpm_debug_monitor, %function
cpm_debug_monitor:
    mov sp, r1
    blx r0
    b cpm_debug_close
