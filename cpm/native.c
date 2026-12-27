/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "arm_image.h"
#include "native.h"
#include "session.h"
#include <cpm.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum { RECORD_BYTES = 128 };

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

int cpm_native_running(void) { return running; }

void cpm_reset_native(void)
{
    pending_entry = 0;
    running = 0;
}

static unsigned short read_image(cpm_lpb_t *load, struct arm_image *header)
{
    unsigned char record[RECORD_BYTES];
    uintptr_t fcb = (uintptr_t)load->fcb;
    bdos(bdos_setdmaaddress_c, (uintptr_t)record);
    unsigned status = bdos(bdos_readsequential_c, fcb);
    if (status)
        return status == 1 ? ARM_IMAGE_HEADER : ARM_IMAGE_IO;

    status = arm_image_header(record, sizeof record, header);
    if (status) return status;
    unsigned char *start = (unsigned char *)(uintptr_t)header->base;
    unsigned char *image = start;
    size_t remaining = header->file_bytes;
    for (;;) {
        size_t count = remaining < sizeof record ? remaining : sizeof record;
        memcpy(image, record, count);
        image += count;
        remaining -= count;

        status = bdos(bdos_readsequential_c, fcb);
        if (!remaining) {
            if (status == 1) {
                unsigned error = arm_image_relocate(start, header, header->base);
                if (!error && header->version == ARM_RELOC_FORMAT) {
                    uint32_t end = header->bss_offset + header->bss_bytes;
                    if (end < header->file_bytes) end = header->file_bytes;
                    memset(start + header->initialized, 0, end - header->initialized);
                }
                return error;
            }
            return status == 0 ? ARM_IMAGE_HEADER : ARM_IMAGE_IO;
        }
        if (status)
            return ARM_IMAGE_IO;
    }
}

/* BDOS 59 receives an already-open sequential FCB and the caller's DMA address. */
unsigned short pgmld(void *request, void *dma)
{
    if (running)
        return ARM_IMAGE_HEADER;
    pending_entry = 0;
    if (!request)
        return ARM_IMAGE_HEADER;
    cpm_lpb_t *load = request;
    load->basepage = NULL;
    if (!load->fcb || (load->fcb[9] & 0x7f) != 'A' ||
        (load->fcb[10] & 0x7f) != 'R' || (load->fcb[11] & 0x7f) != 'M' || load->flags)
        return ARM_IMAGE_HEADER;

    uintptr_t base = (uintptr_t)__cpm_tpa_start;
    uintptr_t top = (uintptr_t)__cpm_tpa_end;
    if (load->tpabase != base || load->tpatop != top ||
        base + sizeof(cpm_basepage_t) != ARM_IMAGE_BASE || top - CPM_ARM_STACK_BYTES != ARM_STACK_BASE)
        return ARM_IMAGE_REGION;

    cpm_basepage_t *page = (cpm_basepage_t *)base;
    struct arm_image header;
    unsigned short status = read_image(load, &header);
    bdos(bdos_setdmaaddress_c, (uintptr_t)dma);
    if (status)
        return status;

    unsigned char *image = (unsigned char *)(uintptr_t)header.base;
    memset(page, 0, sizeof *page);
    page->tpabase = (void *)base;
    page->tpatop = (void *)top;
    page->textbase = image;
    page->textlen = header.initialized;
    page->database = image + header.initialized;
    page->bssbase = image + header.bss_offset;
    page->bsslen = header.bss_bytes;
    page->freelen = ARM_STACK_BASE - header.base - header.bss_offset - header.bss_bytes;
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
        return ARM_IMAGE_ENTRY;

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
        return ARM_IMAGE_IO;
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
