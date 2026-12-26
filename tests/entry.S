// QEMU raspi3b starts at EL3 in AArch64. Enter non-secure AArch32 SVC.
.text
.global _start
_start:
    mrs x0, mpidr_el1
    tst x0, #3
    b.eq 2f
1:  wfe
    b 1b
2:
    mov x0, #0x31
    msr scr_el3, x0
    msr hcr_el2, xzr
    msr cptr_el3, xzr
    msr cptr_el2, xzr
    mov x0, #0x1d3
    msr spsr_el3, x0
    mov x0, #0x8000
    msr elr_el3, x0
    mov x0, xzr
    mov x1, xzr
    mov x2, xzr
    eret
