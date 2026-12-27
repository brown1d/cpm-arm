/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_ARM_DR_RUNTIME_H
#define CPM_ARM_DR_RUNTIME_H

/* The legacy declarations do not tell a modern compiler about the second return. */
int dr_setjmp(int *context) __attribute__((returns_twice));
int dr_longjmp(int *context, int value) __attribute__((noreturn));
int dr_aux_available(void);

#endif
