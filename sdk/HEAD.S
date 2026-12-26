/* SPDX-License-Identifier: GPL-3.0-or-later */
.syntax unified
.arm
.section .cpm.arm.header
    .word 0xe59ff004, 0x004d5241, 0x00400100, _start, 1, __image_size
