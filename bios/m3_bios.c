// SPDX-License-Identifier: GPL-3.0-or-later
#include "m3_bios.h"
#include "../cpm/clock.h"
#include "../cpm/monitor_abi.h"
#include "console.h"
#include "console_backend.h"
#include "../cpm/terminal_abi.h"
#include "../cpm/arm_abi.h"
#include "../cpm/aux_abi.h"
#include <string.h>

_Static_assert(sizeof(cpm_bpb_t) == 10 && offsetof(cpm_bpb_t, p1) == 2 &&
               offsetof(cpm_bpb_t, p2) == 6, "CP/M-M3 direct BIOS block");
_Static_assert(sizeof(bios_dpb_t) == 16 && offsetof(bios_dpb_t, dsm) == 6 &&
               offsetof(bios_dpb_t, cks) == 12, "CP/M-M3 DPB");
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(bios_dph_t) == 26 && offsetof(bios_dph_t, dirbuf) == 10 &&
               offsetof(bios_dph_t, alv) == 22, "CP/M-M3 DPH");
_Static_assert(sizeof(bios_mrt_t) == 10 && offsetof(bios_mrt_t, regions[0].base) == 2 &&
               offsetof(bios_mrt_t, regions[0].length) == 6, "CP/M-M3 MRT");
#endif

static cpm_disk_set *disks;
static void (*boot_entry)(int);
static bios_mrt_t memory;
static bios_descriptor_t descriptor = {0x33495043u, 1u}; /* CPI3 */
static bios_dpb_t parameters = CPM_M3_DPB_INITIALIZER;
static bios_dph_t headers[CPM_DRIVE_COUNT];
static uint8_t allocation[CPM_DRIVE_COUNT][(CPM_DISK_DSM + 8) / 8];
static uint8_t directory[CPM_DISK_RECORD_BYTES];
static uint8_t initial_dma[CPM_DISK_RECORD_BYTES];
static unsigned selected = CPM_DRIVE_COUNT;
static uint16_t track, sector, iobyte, boot_status;
static void *dma;
static int (*aux_poll)(void *);
static int (*aux_write)(void *, uint8_t);
static void *aux_context;
static unsigned aux_endpoint;
static int (*aux_output_ready)(void *);
static int aux_pending = -1;

void cpm_bios_bind_aux(int (*poll)(void *), int (*write)(void *, uint8_t), void *context)
{
    aux_poll = poll;
    aux_write = write;
    aux_context = context;
    aux_endpoint = poll && write ? CPM_AUX_UART : CPM_AUX_UNAVAILABLE;
}

void cpm_bios_aux_endpoint(unsigned endpoint)
{
    aux_endpoint = endpoint;
    aux_pending = -1;
}

void cpm_bios_bind_aux_ready(int (*ready)(void *)) { aux_output_ready = ready; }

static int next_aux_byte(void)
{
    if (aux_pending >= 0) {
        int byte = aux_pending;
        aux_pending = -1;
        return byte;
    }
    return aux_poll ? aux_poll(aux_context) : -1;
}

void cpm_bios_bind(cpm_disk_set *set, void *tpa, unsigned long length, void (*enter)(int))
{
    disks = set;
    memory.count = 1;
    memory.regions[0].base = tpa;
    memory.regions[0].length = length;
    boot_entry = enter;
    for (unsigned i = 0; i < CPM_DRIVE_COUNT; ++i) {
        headers[i] = (bios_dph_t){0};
        headers[i].dirbuf = directory;
        headers[i].dpb = &parameters;
        headers[i].alv = allocation[i];
    }
}

static int available(unsigned drive)
{
    return disks && drive < CPM_DRIVE_COUNT && (disks->open_mask & (1u << drive));
}

int cpm_bios_copy_allocation(unsigned drive, uint8_t *out, size_t size)
{
    if (!available(drive) || size != sizeof allocation[0]) return 0;
    memcpy(out, allocation[drive], size);
    return 1;
}

int cpm_bios_read_record(unsigned drive, unsigned at_track, unsigned at_sector, uint8_t *out)
{
    return !available(drive) ||
           cpm_disk_read(disks, drive, at_track, at_sector, out) != CPM_DISK_OK;
}

uint16_t bios_flush(void)
{
    uint16_t status = 0;
    for (unsigned i = 0; i < CPM_DRIVE_COUNT; ++i) {
        if (available(i) && cpm_disk_flush(disks, i) != CPM_DISK_OK)
            status = 1;
    }
    return status;
}

static void boot(int cold)
{
    cpm_console_end_raw();
    boot_status = bios_flush();
    if (cold || !available(selected))
        selected = available(0) ? 0 : CPM_DRIVE_COUNT;
    if (!available(0))
        boot_status = 1;
    track = sector = 0;
    dma = initial_dma;
    if (cold) {
        iobyte = 0;
        memset(initial_dma, 0, sizeof initial_dma);
        memset(directory, 0, sizeof directory);
        memset(allocation, 0, sizeof allocation);
        for (unsigned i = 0; i < CPM_DRIVE_COUNT; ++i)
            memset(headers[i].scratch, 0, sizeof headers[i].scratch);
    }
    if (!boot_status && boot_entry)
        boot_entry(cold);
}

void bios_cboot(void) { boot(1); }
void bios_wboot(void) { boot(0); }
uint16_t bios_const(void) { return cpm_console_status() ? 0xff : 0; }
uint8_t bios_conin(void) { return cpm_console_getchar(); }
void bios_conout(uint8_t byte) { cpm_console_putchar(byte); }
void bios_list(uint8_t byte) { (void)byte; }
void bios_punch(uint8_t byte) { if (aux_write) aux_write(aux_context, byte); }
uint8_t bios_reader(void)
{
    if (!aux_poll) return 0x1a;
    int result;
    do result = next_aux_byte(); while (result == CPM_AUX_EMPTY);
    return result >= 0 && result < 256 ? result : 0x1a;
}
void bios_home(void) { track = 0; }

bios_dph_t *bios_seldsk(uint8_t drive, uint8_t logged)
{
    (void)logged;
    selected = available(drive) ? drive : CPM_DRIVE_COUNT;
    return selected < CPM_DRIVE_COUNT ? &headers[selected] : NULL;
}

void bios_settrk(uint16_t value) { track = value; }
void bios_setsec(uint16_t value) { sector = value; }
void bios_setdma(void *address) { dma = address; }

uint16_t bios_read(void)
{
    if (!available(selected) || !dma)
        return 1;
    uint8_t buffer[CPM_DISK_RECORD_BYTES];
    if (cpm_bios_read_record(selected, track, sector, buffer))
        return 1;
    memcpy(dma, buffer, sizeof buffer);
    return 0;
}

uint16_t bios_write(uint16_t type)
{
    if (!available(selected) || !dma || type > 2 ||
        cpm_disk_write(disks, selected, track, sector, dma) != CPM_DISK_OK)
        return 1;
    return type == 1 && cpm_disk_flush(disks, selected) != CPM_DISK_OK;
}

uint16_t bios_listst(void) { return 0; }

uint16_t bios_sectran(uint16_t logical, uint16_t *table)
{
    return logical >= CPM_DISK_SPT ? UINT16_MAX : table ? table[logical] : logical;
}

bios_mrt_t *bios_getmrt(void) { return &memory; }
uint16_t bios_getiobyte(void) { return iobyte; }
void bios_setiobyte(uint16_t value) { iobyte = value & 0xff; }
void *bios_setexc(uint16_t vector, void *handler) { (void)vector; (void)handler; return NULL; }
bios_descriptor_t *bios_getbios(void) { return &descriptor; }

int cpm_bios_in_tpa(uintptr_t address, size_t bytes)
{
    uintptr_t start = (uintptr_t)memory.regions[0].base;
    unsigned long length = memory.regions[0].length;
    return start && address >= start && bytes <= length && address - start <= length - bytes;
}

uintptr_t cpm_bios_call(unsigned function, uintptr_t p1, uintptr_t p2)
{
    switch (function) {
    case M3_BOOT: bios_cboot(); return boot_status;
    case M3_WBOOT: bios_wboot(); return boot_status;
    case M3_CONST: return bios_const();
    case M3_CONIN: return bios_conin();
    case M3_CONOUT: bios_conout((uint8_t)p1); return 0;
    case M3_LIST: bios_list((uint8_t)p1); return 1;
    case M3_PUNCH: bios_punch((uint8_t)p1); return 1;
    case M3_READER: return bios_reader();
    case M3_HOME: bios_home(); return 0;
    case M3_SELDSK: return (uintptr_t)bios_seldsk(p1 < CPM_DRIVE_COUNT ? (uint8_t)p1 : UINT8_MAX,
                                                (uint8_t)p2);
    case M3_SETTRK: bios_settrk(p1 <= UINT16_MAX ? (uint16_t)p1 : UINT16_MAX); return 0;
    case M3_SETSEC: bios_setsec(p1 <= UINT16_MAX ? (uint16_t)p1 : UINT16_MAX); return 0;
    case M3_SETDMA:
        bios_setdma(cpm_bios_in_tpa(p1, CPM_DISK_RECORD_BYTES) ? (void *)p1 : NULL);
        return dma ? 0 : 1;
    case M3_READ: return bios_read();
    case M3_WRITE: return p1 <= 2 ? bios_write((uint16_t)p1) : 1;
    case M3_LISTST: return bios_listst();
    case M3_SECTRAN:
        if (p1 >= CPM_DISK_SPT || (p2 && ((p2 & 1) || !cpm_bios_in_tpa(p2, CPM_DISK_SPT * 2u))))
            return UINT16_MAX;
        return bios_sectran((uint16_t)p1, (uint16_t *)p2);
    case M3_GETMRT: return (uintptr_t)bios_getmrt();
    case M3_GETIO: return bios_getiobyte();
    case M3_SETIO: bios_setiobyte((uint16_t)p1); return 0;
    case M3_FLUSH: return bios_flush();
    case M3_SETVEC: return (uintptr_t)bios_setexc((uint16_t)p1, (void *)p2);
    case CPM_ARM_BIOS_DRIVE_STATUS:
        if (p1 >= CPM_DRIVE_COUNT || !available((unsigned)p1))
            return CPM_ARM_DRIVE_UNAVAILABLE;
        return disks->read_only_mask & (1u << p1) ?
               CPM_ARM_DRIVE_READ_ONLY : CPM_ARM_DRIVE_WRITABLE;
    case CPM_TERM_INFO: case CPM_TERM_SET: case CPM_TERM_CELL: case CPM_TERM_CURSOR: case CPM_TERM_COLOR:
    case CPM_TERM_RAW: case CPM_TERM_POLL: case CPM_TERM_CLOCK: case CPM_MONITOR_IO:
        return cpm_console_control(function, p1, p2);
    case 26: return p2 ? UINT32_MAX : cpm_clock_bios(p1); /* CP/M Plus TIME */
    case CPM_PLUS_BIOS + CPM_PLUS_AUXIST:
        if (p1 || p2) return CPM_AUX_ERROR;
        if (aux_pending < 0 && aux_poll) {
            int byte = aux_poll(aux_context);
            if (byte >= 0 && byte < 256) aux_pending = byte;
        }
        return aux_pending >= 0 ? 0xff : 0;
    case CPM_PLUS_BIOS + CPM_PLUS_AUXOST:
        if (p1 || p2) return CPM_AUX_ERROR;
        return aux_output_ready ? (aux_output_ready(aux_context) ? 0xff : 0) :
                                  (aux_endpoint == CPM_AUX_UART ? 0xff : 0);
    case CPM_AUX_IO:
        if (p1 == CPM_AUX_INFO && !p2)
            return aux_endpoint;
        if (p1 == CPM_AUX_POLL && !p2 && aux_poll)
            return (uint32_t)next_aux_byte();
        if (p1 == CPM_AUX_WRITE && p2 <= UINT8_MAX && aux_write)
            return (uint32_t)aux_write(aux_context, p2);
        return CPM_AUX_ERROR;
    case M3_GETBIOS: return (uintptr_t)bios_getbios();
    default: return 0;
    }
}

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

unsigned int glue_callbios(cpm_bpb_t *block)
{
    if (!block)
        return 1;
    const uint8_t *p = (const uint8_t *)block;
    return (unsigned int)cpm_bios_call(p[0] | (unsigned)p[1] << 8, read_le32(p + 2),
                                      read_le32(p + 6));
}
