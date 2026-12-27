// SPDX-License-Identifier: GPL-3.0-or-later
#include "bios_probe.h"
#include "../bios/m3_bios.h"
#include "../bios/console_backend.h"
#include "../cpm/aux_abi.h"
#include "../tools/host_disk.h"

#include <assert.h>
#include <stdio.h>

static _Alignas(uint16_t) unsigned char tpa[512];
static unsigned cold_count, warm_count;

static void enter(int cold)
{
    if (cold)
        ++cold_count;
    else
        ++warm_count;
}

static int input(void *context)
{
    int *key = context;
    int result = *key;
    *key = -1;
    return result;
}

static void output(void *context, unsigned char key)
{
    int *last = context;
    *last = key;
}

static int aux_input(void *context)
{
    int *byte = context;
    int result = *byte;
    *byte = CPM_AUX_EMPTY;
    return result;
}

static int aux_output(void *context, uint8_t byte)
{
    *(int *)context = byte;
    return 0;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    cpm_disk_set disks = {0};
    cpm_host_files files;
    assert(cpm_host_mount(&disks, &files, argv[1], 0) == CPM_DISK_OK);
    int key = 'Q';
    cpm_console_bind(input, output, &key);
    cpm_bios_bind(&disks, tpa, sizeof tpa, enter);

    /* Direct BIOS block deliberately misaligned, including its 32-bit p1. */
    unsigned char bpb[11] = {0, M3_CONST};
    assert(glue_callbios((cpm_bpb_t *)(bpb + 1)) == 0xff);
    bpb[1] = M3_CONIN;
    assert(glue_callbios((cpm_bpb_t *)(bpb + 1)) == 'Q');
    assert(cpm_bios_call(M3_CONST, 0, 0) == 0);
    bpb[1] = M3_CONOUT;
    bpb[3] = 'Z';
    assert(glue_callbios((cpm_bpb_t *)(bpb + 1)) == 0 && key == 'Z');
    assert(cpm_bios_call(M3_LISTST, 0, 0) == 0);
    assert(cpm_bios_call(CPM_AUX_IO, CPM_AUX_INFO, 0) == CPM_AUX_UNAVAILABLE);
    assert(bios_reader() == 0x1a);
    assert(cpm_bios_call(CPM_AUX_IO, CPM_AUX_POLL, 0) == CPM_AUX_ERROR);
    int wire = 0x91;
    cpm_bios_bind_aux(aux_input, aux_output, &wire);
    assert(cpm_bios_call(CPM_AUX_IO, CPM_AUX_INFO, 0) == CPM_AUX_UART);
    assert(cpm_bios_call(CPM_AUX_IO, CPM_AUX_POLL, 0) == 0x91);
    assert(cpm_bios_call(CPM_AUX_IO, CPM_AUX_POLL, 0) == CPM_AUX_EMPTY);
    assert(cpm_bios_call(CPM_AUX_IO, CPM_AUX_WRITE, 256) == CPM_AUX_ERROR);
    bios_punch(0x80);
    assert(bios_reader() == 0x80);
    assert(key == 'Z');

    bios_mrt_t *mrt = (bios_mrt_t *)cpm_bios_call(M3_GETMRT, 0, 0);
    assert(mrt->count == 1 && mrt->regions[0].base == tpa && mrt->regions[0].length == sizeof tpa);
    assert(cpm_bios_call(M3_SETDMA, (uintptr_t)(tpa + sizeof tpa - 127), 0) == 1);
    uint16_t *table = (uint16_t *)(void *)(tpa + 256);
    table[0] = 7;
    assert(cpm_bios_call(M3_SECTRAN, 0, (uintptr_t)table) == 7);

    int failed = cpm_bios_probe(cpm_bios_call, tpa);
    if (failed) {
        fprintf(stderr, "BIOS probe failed at line %d\n", failed);
        return 1;
    }
    assert(cold_count == 1 && warm_count == 1);
    assert(cpm_bios_call(M3_SELDSK, 1, 0) != 0);
    assert(cpm_bios_call(M3_WBOOT, 0, 0) == 0);
    assert(cpm_bios_call(M3_SETDMA, (uintptr_t)tpa, 0) == 0);
    assert(cpm_bios_call(M3_READ, 0, 0) == 0 && tpa[7] == 'B');
    assert(cpm_host_unmount(&disks, &files) == CPM_DISK_OK);
    puts("PASS numbered CP/M-M3 BIOS dispatch");
}
