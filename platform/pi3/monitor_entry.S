/* SPDX-License-Identifier: GPL-3.0-or-later */
.syntax unified
.arm
.fpu neon-vfpv4
.text
.global cpm_monitor_irq_gate
.type cpm_monitor_irq_gate, %function
cpm_monitor_irq_gate:
    ldr r0, =cpm_monitor_pending
    ldr r0, [r0]
    ldr r1, =cpm_monitor_tick
    ldr r1, [r1]
    orrs r0, r0, r1
    beq .Lreturn_irq
    ldr r0, [sp, #20]           /* Circle adjusted IRQ return address */
    mrs r1, spsr
    bl cpm_monitor_can_pause
    cmp r0, #0
    beq .Lreturn_irq

    ldr r0, =cpm_monitor_frame
    add r1, r0, #16
    stmia r1, {r4-r11}
    add r1, r0, #52
    stmia r1, {sp, lr}^        /* Interrupted System-mode bank */
    nop
    mrs r1, spsr
    str r1, [r0, #64]
    ldmia sp!, {r1-r6}         /* r0-r3, r12, pc from the Circle frame */
    stmia r0, {r1-r4}
    str r5, [r0, #48]
    str r6, [r0, #60]

    ldr r1, =.Lsaved_vfp
    vmrs r2, fpscr
    vmrs r3, fpexc
    stmia r1!, {r2, r3}
    vstmia r1!, {d0-d15}
    vstmia r1, {d16-d31}
    cps #0x1f
    ldr sp, =.Lmonitor_stack_end
    cpsie i
    bl cpm_monitor_paused
    cpsid i, #0x12
    ldr r1, =.Lsaved_vfp
    ldmia r1!, {r2, r3}
    vldmia r1!, {d0-d15}
    vldmia r1, {d16-d31}
    vmsr fpscr, r2
    vmsr fpexc, r3
    ldr r0, =cpm_monitor_frame
    ldr r1, [r0, #64]
    msr spsr_cxsf, r1
    ldr lr, [r0, #60]
    ldmia r0, {r0-r14}^
    nop
    movs pc, lr
.Lreturn_irq:
    ldmia sp!, {r0-r3, r12, pc}^
.size cpm_monitor_irq_gate, . - cpm_monitor_irq_gate

.bss
.balign 8
.Lsaved_vfp:
    .space 264
.balign 8
.Lmonitor_stack:
    .space 32768
.Lmonitor_stack_end:
