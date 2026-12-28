/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_ARM_IMAGE_H
#define CPM_ARM_IMAGE_H
#include <stddef.h>
#include <stdint.h>
#include "arm_abi.h"

enum arm_image_status {
    ARM_IMAGE_OK, ARM_IMAGE_HEADER, ARM_IMAGE_IO, ARM_IMAGE_ARCH = 4,
    ARM_IMAGE_REGION, ARM_IMAGE_ENTRY = 7, ARM_IMAGE_SIZE, ARM_IMAGE_RELOCATION
};

enum {
    ARM_IMAGE_BASE = CPM_ARM_BASEPAGE_ADDRESS + 0x100, ARM_STACK_BASE = CPM_ARM_STACK_BASE,
    ARM_RELOC_FORMAT = 2, ARM_RELOC_HEADER = 40, ARM_RELOC_ALIGNMENT = 4096
};

struct arm_image {
    uint32_t base, entry, version, initialized, bss_offset, bss_bytes, relocations, file_bytes;
};

uint32_t arm_word(const unsigned char *);
void arm_set_word(unsigned char *, uint32_t);
unsigned arm_image_header(const unsigned char *, size_t, struct arm_image *);
unsigned arm_image_relocate(unsigned char *, const struct arm_image *, uint32_t);
#endif
