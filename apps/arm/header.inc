/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../../cpm/arm_abi.h"

.syntax unified
.section .cpm.arm.header, "ax", %progbits
.arm
    ldr pc, [pc, #4]
    .word CPM_ARM_TAG
    .word __image_start
    .word _start
    .word CPM_ARM_FORMAT
    .word __image_size
.text
