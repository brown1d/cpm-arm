/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_STDLIB_H
#define CPM_STDLIB_H
#include <stddef.h>
#define CPM_STDLIB_VERSION 3
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
void *malloc(size_t);
void *calloc(size_t, size_t);
void *realloc(void *, size_t);
void free(void *);
void exit(int) __attribute__((noreturn));
void abort(void) __attribute__((noreturn));
int atoi(const char *);
double atof(const char *);
float strtof(const char *, char **);
double strtod(const char *, char **);
long double strtold(const char *, char **);
long strtol(const char *, char **, int);
unsigned long strtoul(const char *, char **, int);
long long strtoll(const char *, char **, int);
unsigned long long strtoull(const char *, char **, int);
int abs(int);
void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
#endif
