/* SPDX-License-Identifier: GPL-3.0-or-later */
typedef unsigned jmp_buf[10];
int setjmp(jmp_buf) __attribute__((returns_twice));
void longjmp(jmp_buf, int) __attribute__((noreturn));
