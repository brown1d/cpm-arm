/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "arm_image.h"

uint32_t arm_word(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

void arm_set_word(unsigned char *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (unsigned char)(value >> (8 * i));
}

static unsigned placement(const struct arm_image *image, uint32_t base)
{
    if (base < ARM_IMAGE_BASE || base >= ARM_STACK_BASE ||
        (base - ARM_IMAGE_BASE) % ARM_RELOC_ALIGNMENT ||
        (image->version == CPM_ARM_FORMAT && base != ARM_IMAGE_BASE))
        return ARM_IMAGE_REGION;
    uint32_t capacity = ARM_STACK_BASE - base;
    if (image->file_bytes > capacity || image->bss_offset > capacity ||
        image->bss_bytes > capacity - image->bss_offset)
        return ARM_IMAGE_SIZE;
    return ARM_IMAGE_OK;
}

unsigned arm_image_header(const unsigned char *p, size_t available, struct arm_image *image)
{
    if (available < CPM_ARM_HEADER_BYTES) return ARM_IMAGE_HEADER;
    if (arm_word(p + 4) != CPM_ARM_TAG) return ARM_IMAGE_ARCH;
    *image = (struct arm_image){
        .base = arm_word(p + 8), .entry = arm_word(p + 12), .version = arm_word(p + 16),
        .initialized = arm_word(p + 20), .file_bytes = arm_word(p + 20),
        .bss_offset = arm_word(p + 20)
    };
    unsigned header = CPM_ARM_HEADER_BYTES;
    if (image->version == ARM_RELOC_FORMAT) {
        header = ARM_RELOC_HEADER;
        if (available < header || arm_word(p) != 0xe59ff004 || arm_word(p + 36))
            return ARM_IMAGE_HEADER;
        image->bss_offset = arm_word(p + 24);
        image->bss_bytes = arm_word(p + 28);
        image->relocations = arm_word(p + 32);
        if (image->bss_offset < image->initialized ||
            image->relocations > (UINT32_MAX - image->initialized) / 4)
            return ARM_IMAGE_HEADER;
        image->file_bytes += 4 * image->relocations;
    } else if (image->version != CPM_ARM_FORMAT) return ARM_IMAGE_HEADER;
    if (image->initialized < header) return ARM_IMAGE_HEADER;
    unsigned error = placement(image, image->base);
    if (error) return error;
    uint32_t instruction = image->entry & ~1u;
    unsigned width = image->entry & 1 ? 2 : 4;
    if (instruction % width || instruction < image->base + header ||
        instruction - image->base > image->initialized - width)
        return ARM_IMAGE_ENTRY;
    return ARM_IMAGE_OK;
}

unsigned arm_image_relocate(unsigned char *p, const struct arm_image *image, uint32_t base)
{
    unsigned error = placement(image, base);
    if (error || image->version == CPM_ARM_FORMAT) return error;
    uint32_t previous = ARM_RELOC_HEADER - 4;
    uint32_t end = image->base + image->bss_offset + image->bss_bytes;
    for (uint32_t i = 0; i < image->relocations; ++i) {
        uint32_t offset = arm_word(p + image->initialized + 4 * i);
        if ((offset & 3) || offset <= previous || offset > image->initialized - 4)
            return ARM_IMAGE_RELOCATION;
        uint32_t value = arm_word(p + offset);
        if (value < image->base || value > end) return ARM_IMAGE_RELOCATION;
        previous = offset;
    }
    uint32_t delta = base - image->base;
    for (uint32_t i = 0; i < image->relocations; ++i) {
        uint32_t offset = arm_word(p + image->initialized + 4 * i);
        arm_set_word(p + offset, arm_word(p + offset) + delta);
    }
    arm_set_word(p + 8, base);
    arm_set_word(p + 12, image->entry + delta);
    return ARM_IMAGE_OK;
}
