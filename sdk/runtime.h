/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_SDK_RUNTIME_H
#define CPM_SDK_RUNTIME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { CPM_HEAP_ALIGNMENT = 8, CPM_CONSOLE_STREAMS = 3, CPM_FILE_SLOTS = 9 };

bool cpm_runtime_ready(void);
void cpm_close_streams(void);
struct cpm_file;
int cpm_scan_getc(struct cpm_file *);
uint64_t cpm_udivmod(uint64_t, uint64_t, uint64_t *);

struct output;
enum { FMT_LEFT = 1, FMT_ZERO = 2, FMT_ALT = 4, FMT_PLUS = 8, FMT_SPACE = 16 };
void cpm_emit(struct output *, const char *, unsigned char, size_t);
void cpm_format_float(struct output *, double, char, unsigned, int, unsigned);

#endif
