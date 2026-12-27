// SPDX-License-Identifier: GPL-3.0-or-later
#include "bios_probe.h"
#include "../bios/m3_bios.h"
#include "../bios/console_backend.h"
#include "../cpm/aux_abi.h"
#include "../cpm/clock.h"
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

static uint32_t fake_time;
static uint32_t read_time(void) { return fake_time; }
static int set_time(uint32_t value) { fake_time = value; return 1; }

static void clock_checks(void)
{
    uint8_t date[4];
    cpm_clock_bind(read_time, set_time);
    assert(!cpm_clock_get(date) && !date[0] && !date[1]);
    const uint8_t manual[4] = {1, 0, 0x23, 0x59};
    assert(!cpm_clock_set(manual));
    fake_time += 61;
    assert(cpm_clock_get(date) == 1 && date[0] == 2 && !date[2] && !date[3]);
    const uint8_t invalid[4] = {1, 0, 0x2a, 0};
    assert(cpm_clock_set(invalid) == 255 && cpm_clock_state() == 1);
    const uint8_t challenge[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    uint8_t reply[48] = {0x24, 1, [24] = 1, 2, 3, 4, 5, 6, 7, 8,
                        [40] = 0xeb, 0x1f, 0x4, 0x0};
    uint32_t received = cpm_clock_ntp_reply(reply, sizeof reply, challenge);
    assert(received == 1735689600u && cpm_clock_sync(received));
    assert(cpm_clock_state() == 2 && cpm_clock_last_sync() == received);
    assert(!cpm_clock_ntp_reply(reply, sizeof reply - 1, challenge));
    reply[31] ^= 1;
    assert(!cpm_clock_ntp_reply(reply, sizeof reply, challenge));
    reply[31] ^= 1;
    reply[0] |= 0xc0;
    assert(!cpm_clock_ntp_reply(reply, sizeof reply, challenge));
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    clock_checks();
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
    assert(cpm_bios_call(CPM_PLUS_BIOS + CPM_PLUS_AUXIST, 0, 0) == 0xff);
    assert(cpm_bios_call(CPM_PLUS_BIOS + CPM_PLUS_AUXIST, 0, 0) == 0xff);
    assert(cpm_bios_call(CPM_AUX_IO, CPM_AUX_POLL, 0) == 0x91);
    assert(cpm_bios_call(CPM_PLUS_BIOS + CPM_PLUS_AUXIST, 0, 0) == 0);
    assert(cpm_bios_call(CPM_PLUS_BIOS + CPM_PLUS_AUXOST, 0, 0) == 0xff);
    assert(cpm_bios_call(26, 0, 0) == 0);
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
