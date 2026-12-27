// SPDX-License-Identifier: GPL-3.0-or-later
#include "bios_probe.h"
#include "../bios/m3_bios.h"
#include <string.h>

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

int cpm_bios_probe(uintptr_t (*call)(unsigned, uintptr_t, uintptr_t), unsigned char *dma)
{
    CHECK(call(M3_BOOT, 0, 0) == 0);
    CHECK(call(M3_SETDMA, (uintptr_t)dma, 0) == 0);
    for (unsigned drive = 0; drive < CPM_DRIVE_COUNT; ++drive) {
        bios_dph_t *dph = (bios_dph_t *)call(M3_SELDSK, drive, 0);
        CHECK(dph && dph->xlt == NULL && dph->dirbuf && dph->alv && dph->dpb);
        CHECK(dph->dpb->spt == CPM_DISK_SPT && dph->dpb->drm == CPM_DISK_DRM);
        CHECK(call(M3_HOME, 0, 0) == 0);
        CHECK(call(M3_SETSEC, call(M3_SECTRAN, 0, 0), 0) == 0);
        CHECK(call(M3_READ, 0, 0) == 0);
        CHECK(dma[0] == 0 && !memcmp(dma + 1, "DRIVE-", 6));
        CHECK(dma[7] == 'A' + drive && !memcmp(dma + 9, "TXT", 3));
    }

    memset(dma, 0x6d, CPM_DISK_RECORD_BYTES);
    CHECK(call(M3_SELDSK, 256, 0) == 0);
    CHECK(call(M3_READ, 0, 0) == 1 && call(M3_WRITE, 0, 0) == 1 && dma[0] == 0x6d);
    CHECK(call(M3_SELDSK, CPM_DRIVE_COUNT, 0) == 0);
    CHECK(call(M3_WRITE, 0, 0) == 1);
    CHECK(call(M3_SELDSK, 0, 1) != 0);
    CHECK(call(M3_SETTRK, CPM_DISK_TRACKS, 0) == 0 && call(M3_WRITE, 0, 0) == 1);
    CHECK(call(M3_SETTRK, 65536, 0) == 0 && call(M3_WRITE, 0, 0) == 1);
    CHECK(call(M3_SETTRK, 0, 0) == 0);
    CHECK(call(M3_SETSEC, CPM_DISK_SPT, 0) == 0 && call(M3_READ, 0, 0) == 1);
    CHECK(call(M3_WRITE, 0, 0) == 1 && dma[0] == 0x6d);
    CHECK(call(M3_SECTRAN, CPM_DISK_SPT, 0) == UINT16_MAX);
    CHECK(call(M3_SETSEC, 0, 0) == 0);
    CHECK(call(M3_SETDMA, 0, 0) == 1 && call(M3_WRITE, 0, 0) == 1);

    CHECK(call(M3_SETDMA, (uintptr_t)dma, 0) == 0);
    CHECK(call(M3_SETTRK, CPM_DISK_TRACKS - 1, 0) == 0);
    CHECK(call(M3_SETSEC, CPM_DISK_SPT - 1, 0) == 0);
    CHECK(call(M3_WRITE, 3, 0) == 1);
    CHECK(call(M3_WRITE, 1, 0) == 0 && call(M3_FLUSH, 0, 0) == 0);
    CHECK(call(M3_SELDSK, 'E' - 'A', 0) != 0);
    CHECK(call(M3_WRITE, 1, 0) == 0 && call(M3_FLUSH, 0, 0) == 0);
    CHECK(call(M3_SELDSK, 0, 0) != 0);
    CHECK(call(M3_SETIO, 0x55, 0) == 0);
    CHECK(call(M3_WBOOT, 0, 0) == 0 && call(M3_GETIO, 0, 0) == 0x55);
    memset(dma, 0xcc, CPM_DISK_RECORD_BYTES);
    CHECK(call(M3_READ, 0, 0) == 0 && dma[0] == 0xcc);
    CHECK(call(M3_SETDMA, (uintptr_t)dma, 0) == 0);
    CHECK(call(M3_READ, 0, 0) == 0 && dma[7] == 'A');
    CHECK(call(M3_SETTRK, CPM_DISK_TRACKS - 1, 0) == 0);
    CHECK(call(M3_SETSEC, CPM_DISK_SPT - 1, 0) == 0);
    CHECK(call(M3_READ, 0, 0) == 0);
    for (unsigned i = 0; i < CPM_DISK_RECORD_BYTES; ++i)
        CHECK(dma[i] == 0x6d);
    return 0;
}
