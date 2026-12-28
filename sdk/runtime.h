/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_SDK_RUNTIME_H
#define CPM_SDK_RUNTIME_H

#include <stdbool.h>
#include <stdint.h>

enum { CPM_HEAP_ALIGNMENT = 8, CPM_CONSOLE_STREAMS = 3, CPM_FILE_SLOTS = 9 };

bool cpm_runtime_ready(void);
void cpm_close_streams(void);
uint64_t cpm_udivmod(uint64_t, uint64_t, uint64_t *);

#endif
