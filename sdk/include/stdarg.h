/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_STDARG_H
#define CPM_STDARG_H
#ifdef __TINYC__
typedef char *va_list;
#define CPM_VA_ROUND(n, alignment) (((unsigned)(n) + (alignment) - 1) & ~((alignment) - 1))
#define va_start(ap, last) ((ap) = (char *)(&(last)) + CPM_VA_ROUND(sizeof(last), 4))
#define va_arg(ap, T) (*((T *)(((ap) = (char *)CPM_VA_ROUND(CPM_VA_ROUND(ap, __alignof__(T)) + sizeof(T), 4)) - CPM_VA_ROUND(sizeof(T), 4))))
#define va_copy(to, from) ((to) = (from))
#define va_end(ap) ((void)(ap))
#else
typedef __builtin_va_list va_list;
#define va_start(ap, last) __builtin_va_start(ap, last)
#define va_arg(ap, T) __builtin_va_arg(ap, T)
#define va_copy(to, from) __builtin_va_copy(to, from)
#define va_end(ap) __builtin_va_end(ap)
#endif
#endif
