// SPDX-License-Identifier: GPL-3.0-or-later
/* Standalone AArch32 diagnostic. Call after cold BDOS setup on the LONG.BIN
   fixture described by cpm_bdos_probe. Zero means pass; failures return a line. */
#include "../cpm/session.h"
#include <cpm.h>
#include <stdint.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

static void set_fcb(cpm_fcb_t *fcb, const char name[11])
{
    memset(fcb, 0, sizeof *fcb);
    memcpy(fcb->f, name, 8);
    memcpy(fcb->t, name + 8, 3);
}

int cpm_bdos_probe(void)
{
    static unsigned char dma[128];
    cpm_fcb_t fcb;
    cpm_bpb_t bios = {4, '!', 0};
    CHECK(sizeof(fcb) == 36 && sizeof(bios) == 10);
    CHECK(bdos(bdos_version_c, 0) == 0xff22);
    CHECK(bdos(bdos_consolestatus_c, 0) == 0);
    CHECK(bdos(bdos_rawconsoleio_c, 0xfe) == 0);
    CHECK(bdos(bdos_getcurrentdisk_c, 0) == 0);
    CHECK(bdos(bdos_getsetusernumber_c, 255) == 0);
    CHECK(bdos(bdos_setdmaaddress_c, (uintptr_t)dma) == 0);

    set_fcb(&fcb, "README  TXT");
    unsigned int index = bdos(bdos_searchfirst_c, (uintptr_t)&fcb);
    CHECK(index < 4 && !memcmp(dma + index * 32 + 1, "README  TXT", 11));
    CHECK(bdos(bdos_searchnext_c, 0) == 255);
    CHECK(bdos(bdos_getsetusernumber_c, 1) == 1);
    CHECK(bdos(bdos_openfile_c, (uintptr_t)&fcb) == 255);
    CHECK(bdos(bdos_getsetusernumber_c, 0) == 0);

    set_fcb(&fcb, "LONG    BIN");
    CHECK(bdos(bdos_openfile_c, (uintptr_t)&fcb) < 4);
    /* 263 records are seven records beyond a 32 KiB physical extent.
       Each record starts with its two-byte index and fills with index ^ 0x5a. */
    for (unsigned int record = 0; record < 263; ++record) {
        CHECK(bdos(bdos_readsequential_c, (uintptr_t)&fcb) == 0);
        CHECK(dma[0] == (unsigned char)record && dma[1] == record >> 8);
        for (unsigned int i = 2; i < sizeof dma; ++i)
            CHECK(dma[i] == (unsigned char)(record ^ 0x5a));
    }
    CHECK(bdos(bdos_readsequential_c, (uintptr_t)&fcb) == 1);
    CHECK(bdos(bdos_closefile_c, (uintptr_t)&fcb) < 4);

    CHECK(bdos(bdos_selectdisk_c, 1) == 0);
    CHECK(bdos(bdos_getcurrentdisk_c, 0) == 1);
    CHECK(bdos(bdos_selectdisk_c, 0) == 0);
    CHECK(bdos(bdos_callbios_c, (uintptr_t)&bios) == 0);
    CHECK(bdos(bdos_loadprogram_c, 0) == 1);
    CHECK(bdos(bdos_enterprogram_c, 0) == 1);
    return 0;
}
