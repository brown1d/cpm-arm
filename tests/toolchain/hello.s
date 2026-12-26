.syntax unified
.arm
.text
.global _start, tool_puts, __bss_start, __bss_end
.type _start, %function
_start:
    push {r4-r8, lr}
    mov r4, r0
    ldr r5, [r0, #40]
    ldr r6, =__bss_start
    ldr r7, =__bss_end
    mov r0, #0
clear_bss:
    cmp r6, r7
    strlo r0, [r6], #4
    blo clear_bss
    ldr r0, =banner
    bl tool_puts
    add r6, r4, #128
    ldrb r7, [r6], #1
    mov r8, #0
print_tail:
    cmp r7, #0
    beq end_tail
    ldrb r1, [r6], #1
    cmp r1, #32
    beq skip_space
    cmp r1, #69
    moveq r8, #1
    mov r0, #2
    blx r5
skip_space:
    subs r7, r7, #1
    b print_tail
end_tail:
    ldr r0, =newline
    bl tool_puts
    cmp r8, #1
    moveq r0, #0
    moveq r1, #0
    blxeq r5
    pop {r4-r8, pc}
.size _start, . - _start
.ltorg
.section .rodata
.global banner, newline
banner:
    .ascii "Hello, $"
newline:
    .ascii "\r\n$"
.data
.balign 8
    .word banner
.bss
.balign 8
    .space 16
