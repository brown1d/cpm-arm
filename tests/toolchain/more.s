.syntax unified
.arm
.text
.global tool_emit
.type tool_emit, %function
tool_emit:
    bx r5
.size tool_emit, . - tool_emit
