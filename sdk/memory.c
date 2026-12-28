/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cpm.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../cpm/arm_abi.h"
#include "runtime.h"

extern unsigned char __bss_end[];
struct node { size_t size; struct node *next; };
static struct node *available;
static uintptr_t end;
static size_t live;

static uintptr_t heap_start(void)
{
    return ((uintptr_t)__bss_end + CPM_HEAP_ALIGNMENT - 1) & ~(uintptr_t)(CPM_HEAP_ALIGNMENT - 1);
}

unsigned cpm_heap_peak(void) { return end ? end - heap_start() : 0; }
unsigned cpm_heap_used(void) { return live; }

void *malloc(size_t size)
{
    if (!size) size = 1;
    uintptr_t first = heap_start();
    if (first >= CPM_ARM_STACK_BASE || size > CPM_ARM_STACK_BASE - first) {
        errno = ENOMEM;
        return NULL;
    }
    size = (size + CPM_HEAP_ALIGNMENT - 1) & ~(size_t)(CPM_HEAP_ALIGNMENT - 1);
    struct node **link = &available;
    while (*link && (*link)->size < size) link = &(*link)->next;
    struct node *block = *link;
    if (block) {
        *link = block->next;
        if (block->size - size >= sizeof *block + CPM_HEAP_ALIGNMENT) {
            struct node *rest = (struct node *)((unsigned char *)(block + 1) + size);
            *rest = (struct node){block->size - size - sizeof *block, *link};
            *link = rest;
            block->size = size;
        }
    } else {
        uintptr_t current = end ? end : first;
        if (size + sizeof *block > CPM_ARM_STACK_BASE - current) {
            errno = ENOMEM;
            return NULL;
        }
        block = (struct node *)current;
        block->size = size;
        end = current + size + sizeof *block;
    }
    live += block->size;
    return block + 1;
}

void free(void *pointer)
{
    if (!pointer) return;
    struct node *block = (struct node *)pointer - 1;
    live -= block->size;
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
