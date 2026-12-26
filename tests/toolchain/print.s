.syntax unified
.arm
.text
.global tool_puts, tool_emit
.type tool_puts, %function
tool_puts:
    mov r1, r0
    mov r0, #9
    b tool_emit
.size tool_puts, . - tool_puts
