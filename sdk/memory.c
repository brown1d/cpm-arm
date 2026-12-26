/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cpm.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern unsigned char __bss_end[];
enum { STACK_START = 0x013fc000, ALIGN = 8 };
struct node { size_t size; struct node *next; };
static struct node *available;
static uintptr_t end;
static unsigned peak;

unsigned cpm_heap_peak(void) { return peak; }

void *malloc(size_t size)
{
    if (!size) size = 1;
    if (size > STACK_START || size > SIZE_MAX - ALIGN - sizeof(struct node)) {
        errno = ENOMEM;
        return NULL;
    }
    size = (size + ALIGN - 1) & ~(ALIGN - 1);
    struct node **link = &available;
    while (*link && (*link)->size < size) link = &(*link)->next;
    struct node *block = *link;
    if (block) {
        *link = block->next;
        if (block->size >= size + sizeof *block + ALIGN) {
            struct node *rest = (struct node *)((unsigned char *)(block + 1) + size);
            *rest = (struct node){block->size - size - sizeof *block, *link};
            *link = rest;
            block->size = size;
        }
    } else {
        uintptr_t first = ((uintptr_t)__bss_end + ALIGN - 1) & ~(ALIGN - 1);
        if (!end) end = first;
        if (end >= STACK_START || size + sizeof *block > STACK_START - end) {
            errno = ENOMEM;
            return NULL;
        }
        block = (struct node *)end;
        block->size = size;
        end += size + sizeof *block;
        peak = end - first;
    }
    return block + 1;
}

void free(void *pointer)
{
    if (!pointer) return;
    struct node *block = (struct node *)pointer - 1;
    struct node *previous = NULL;
    struct node **link = &available;
    while (*link && (uintptr_t)*link < (uintptr_t)block) {
        previous = *link;
        link = &previous->next;
    }
    block->next = *link;
    if (block->next == (struct node *)((unsigned char *)pointer + block->size)) {
        block->size += sizeof *block + block->next->size;
        block->next = block->next->next;
    }
    *link = block;
    if (previous && block == (struct node *)((unsigned char *)(previous + 1) + previous->size)) {
        previous->size += sizeof *block + block->size;
        previous->next = block->next;
    }
}

void *calloc(size_t count, size_t size)
{
    if (count && size > SIZE_MAX / count) { errno = ENOMEM; return NULL; }
    size *= count;
    void *result = malloc(size);
    return result ? memset(result, 0, size) : NULL;
}

void *realloc(void *pointer, size_t size)
{
    if (!pointer) return malloc(size);
    if (!size) { free(pointer); return NULL; }
    size_t old = ((struct node *)pointer - 1)->size;
    if (size <= old) return pointer;
    void *next = malloc(size);
    if (next) {
        memcpy(next, pointer, old);
        free(pointer);
    }
    return next;
}
