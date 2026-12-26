/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "arm_abi.h"
#include "native.h"
#include "session.h"
#include <cpm.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    LOAD_BAD_HEADER = 1, LOAD_READ_ERROR = 2, LOAD_WRONG_ARCH = 4,
    LOAD_WRONG_REGION = 5, LOAD_INVALID_ENTRY = 7, LOAD_TOO_LARGE = 8,
    RECORD_BYTES = 128
};

struct arm_header {
    uint32_t branch, tag, region, entry, format, size;
};

_Static_assert(sizeof(struct arm_header) == CPM_ARM_HEADER_BYTES, "ARM file header");
_Static_assert(sizeof(cpm_basepage_t) == 0x100, "M3 base page");
_Static_assert(sizeof(cpm_fcb_t) == 36, "M3 FCB");
_Static_assert(offsetof(cpm_basepage_t, bdos) == CPM_ARM_BDOS_OFFSET, "M3 BDOS");
_Static_assert(offsetof(cpm_basepage_t, fcb1) == CPM_ARM_FCB1_OFFSET, "M3 FCB1");
_Static_assert(offsetof(cpm_basepage_t, fcb2) == CPM_ARM_FCB2_OFFSET, "M3 FCB2");
_Static_assert(offsetof(cpm_basepage_t, tail) == CPM_ARM_TAIL_OFFSET, "M3 tail");
_Static_assert(offsetof(cpm_bpb_t, p1) == 2 && offsetof(cpm_bpb_t, p2) == 6 &&
               sizeof(cpm_bpb_t) == 10, "M3 BIOS block");

extern unsigned char __cpm_tpa_start[], __cpm_tpa_end[];
extern unsigned char cmdfcb[], *tail;
extern unsigned short user;
extern unsigned short fill_fcb(unsigned short which, cpm_fcb_t *fcb);
extern void cpm_sync_executable(void);
extern _Noreturn void cpm_enter_arm(cpm_basepage_t *page, uintptr_t entry, uintptr_t sp);

static uintptr_t pending_entry;
static int running;

void cpm_reset_native(void)
{
    pending_entry = 0;
    running = 0;
}

static unsigned short check_header(const struct arm_header *header, uintptr_t region,
                                   size_t capacity)
{
    if (header->tag != CPM_ARM_TAG)
        return LOAD_WRONG_ARCH;
    if (header->region != region)
        return LOAD_WRONG_REGION;
    if (header->format != CPM_ARM_FORMAT || header->size < sizeof *header)
        return LOAD_BAD_HEADER;
    if (header->size > capacity)
        return LOAD_TOO_LARGE;

    uintptr_t entry = header->entry & ~(uintptr_t)1;
    unsigned width = header->entry & 1 ? 2 : 4;
    if (entry % width || entry < region + sizeof *header ||
        entry - region > header->size - width)
        return LOAD_INVALID_ENTRY;
    return 0;
}

static unsigned short read_image(cpm_lpb_t *load, unsigned char *image, size_t capacity,
                                 struct arm_header *header)
{
    unsigned char record[RECORD_BYTES];
    uintptr_t fcb = (uintptr_t)load->fcb;
    bdos(bdos_setdmaaddress_c, (uintptr_t)record);
    unsigned int status = bdos(bdos_readsequential_c, fcb);
    if (status)
        return status == 1 ? LOAD_BAD_HEADER : LOAD_READ_ERROR;

    memcpy(header, record, sizeof *header);
    status = check_header(header, (uintptr_t)image, capacity);
    if (status)
        return status;

    size_t remaining = header->size;
    for (;;) {
        size_t count = remaining < sizeof record ? remaining : sizeof record;
        memcpy(image, record, count);
        image += count;
        remaining -= count;

        status = bdos(bdos_readsequential_c, fcb);
        if (!remaining) {
            if (status == 1)
                return 0;
            return status == 0 ? LOAD_BAD_HEADER : LOAD_READ_ERROR;
        }
        if (status)
            return LOAD_READ_ERROR;
    }
}

/* BDOS 59 receives an already-open sequential FCB and the caller's DMA address. */
unsigned short pgmld(void *request, void *dma)
{
    if (running)
        return LOAD_BAD_HEADER;
    pending_entry = 0;
    if (!request)
        return LOAD_BAD_HEADER;
    cpm_lpb_t *load = request;
    load->basepage = NULL;
    if (!load->fcb || (load->fcb[9] & 0x7f) != 'A' ||
        (load->fcb[10] & 0x7f) != 'R' || (load->fcb[11] & 0x7f) != 'M' || load->flags)
        return LOAD_BAD_HEADER;

    uintptr_t base = (uintptr_t)__cpm_tpa_start;
    uintptr_t top = (uintptr_t)__cpm_tpa_end;
    if (load->tpabase != base || load->tpatop != top)
        return LOAD_WRONG_REGION;

    cpm_basepage_t *page = (cpm_basepage_t *)base;
    unsigned char *image = (unsigned char *)(base + sizeof *page);
    size_t capacity = top - CPM_ARM_STACK_BYTES - (uintptr_t)image;
    struct arm_header header;
    unsigned short status = read_image(load, image, capacity, &header);
    bdos(bdos_setdmaaddress_c, (uintptr_t)dma);
    if (status)
        return status;

    memset(page, 0, sizeof *page);
    page->tpabase = (void *)base;
    page->tpatop = (void *)top;
    page->textbase = image;
    page->textlen = header.size;
    page->database = page->bssbase = image + header.size;
    page->freelen = capacity - header.size;
    page->loadedfrom = load->fcb[0] ? load->fcb[0] : bdos(bdos_getcurrentdisk_c, 0) + 1;
    page->bdos = bdos;
    page->entry = (void (*)(cpm_basepage_t *))header.entry;
    page->initialsp = (void *)top;
    load->basepage = page;
    pending_entry = header.entry;
    return 0;
}

unsigned int glue_enterprogram(cpm_basepage_t *page)
{
    if (!pending_entry || (uintptr_t)page != (uintptr_t)__cpm_tpa_start)
        return LOAD_INVALID_ENTRY;

    uintptr_t entry = pending_entry;
    pending_entry = 0;
    running = 1;
    cpm_sync_executable();
    cpm_enter_arm(page, entry, (uintptr_t)__cpm_tpa_end);
}

unsigned short glue_loadcom(void)
{
    cpm_tpa_t limits = {0};
    bdos(bdos_getsettpalimits_c, (uintptr_t)&limits);
    cpm_lpb_t load = {
        .fcb = cmdfcb, .tpabase = (uintptr_t)limits.base, .tpatop = (uintptr_t)limits.top
    };
    unsigned short status = bdos(bdos_loadprogram_c, (uintptr_t)&load);
    unsigned int closed = bdos(bdos_closefile_c, (uintptr_t)cmdfcb);
    if (status)
        return status;
    if (closed > 3) {
        pending_entry = 0;
        return LOAD_READ_ERROR;
    }

    cpm_basepage_t *page = load.basepage;
    size_t length = 0;
    while (length + 1 < sizeof page->tail && tail[length] && tail[length] != '!') {
        page->tail[length + 1] = tail[length];
        ++length;
    }
    page->tail[0] = length;
    fill_fcb(1, &page->fcb1);
    fill_fcb(2, &page->fcb2);

    bdos(bdos_setdmaaddress_c, (uintptr_t)page->tail);
    bdos(bdos_getsetusernumber_c, user);
    return bdos(bdos_enterprogram_c, (uintptr_t)page);
}
