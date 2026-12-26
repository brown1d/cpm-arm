/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_STDDEF_H
#define CPM_STDDEF_H
#define NULL ((void *)0)
#ifdef __TINYC__
#define offsetof(t, m) ((size_t)&((t *)0)->m)
#else
#define offsetof(t, m) __builtin_offsetof(t, m)
#endif
typedef unsigned int size_t;
typedef int ptrdiff_t;
#endif
