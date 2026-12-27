/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_ARM_DEBUG_H
#define CPM_ARM_DEBUG_H
#include <stdint.h>

enum { CPM_DEBUG_START = 253, CPM_DEBUG_IMAGE_MAX = 128 * 1024 };
struct cpm_debug_request {
    const unsigned char *image;
    uint32_t size;
    char tail[64];
};

unsigned cpm_debug_start(const struct cpm_debug_request *);
void cpm_debug_reset(void);
int cpm_debug_is_active(void);
#endif
