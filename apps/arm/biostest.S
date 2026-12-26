/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "header.inc"

.global _start
.type _start, %function
_start:
    ldr r4, [r0, #CPM_ARM_BDOS_OFFSET]
    mov r0, #50
    adr r1, .Lbpb
    blx r4
    mov r0, #0
    mov r1, #0
    blx r4
    udf #0
.size _start, . - _start

.balign 2
.Lbpb:
    .hword 4
    .word 0x42, 0
