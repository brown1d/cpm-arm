/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "z80_guest.h"
#include "arm_abi.h"
#include "session.h"
#include "terminal_abi.h"
#include "z80core/z80emu.h"
#include "z80core/z80user.h"
#include "../bios/m3_bios.h"
#include "../bios/console_backend.h"
#include "disk_geometry.h"
#include <string.h>

enum {
    COM_BASE = 0x0100, DEFAULT_DMA = 0x0080, GUEST_BDOS = 0xf000,
    LOAD_LIMIT = GUEST_BDOS - 512, GUEST_BIOS = 0xf100,
    GUEST_DPB = 0xf200, GUEST_DPH = 0xf220, DIRECTORY = 0xf300,
    ALLOCATION = 0xf400, ALV_BYTES = (CPM_DISK_DSM + 8) / 8,
    RECORD = 128, GUEST_BYTES = 65536, FCB_SEQ = 33, FCB_RANDOM = 36,
    BDOS_FAILURE = 0xff
};

extern uint8_t __cpm_tpa_start[], cmdfcb[], dma[], *tail;
extern unsigned short user, cur_disk;

static Z80_STATE cpu;
static cpm_z80_bus bus;
static unsigned bdos_dma, bios_dma, drive, track, sector;
static unsigned saved_io;
static uint8_t *memory, *bounce;
static _Alignas(4) uint8_t fcb[FCB_RANDOM], search_fcb[FCB_RANDOM];
static int active, search_live;

int cpm_z80_active(void) { return active; }

static unsigned drive_status(unsigned selected)
{
    return cpm_bios_call(CPM_ARM_BIOS_DRIVE_STATUS, selected, 0);
}

void cpm_z80_reset(void)
{
    if (!active) return;
    active = 0;
    search_live = 0;
    cpm_console_end_raw();
    bios_setiobyte(saved_io);
    bdos(26, (uintptr_t)dma);
    bdos(32, user);
    bdos(14, drive_status(cur_disk) == CPM_ARM_DRIVE_UNAVAILABLE ? 0 : cur_disk);
}

static void notice(const char *message)
{
    while (*message) bios_conout((uint8_t)*message++);
}

static int span(unsigned address, unsigned count)
{
    return address <= GUEST_BDOS && count <= GUEST_BDOS - address;
}

static unsigned current_disk(void)
{
    return bdos(25, 0);
}

static void page_drive(void)
{
    memory[4] = (bdos(32, 0xff) << 4) | current_disk();
}

static void make_jump(unsigned address, unsigned target)
{
    memory[address] = 0xc3;
    z80_bus_store(memory, address + 1, target);
}

static uint16_t allocation_vector(unsigned disk)
{
    unsigned address = ALLOCATION + disk * ALV_BYTES;
    if (drive_status(disk) == CPM_ARM_DRIVE_UNAVAILABLE ||
        !cpm_bios_copy_allocation(disk, memory + address, ALV_BYTES))
        return 0;
    return address;
}

static int argument_end(uint8_t ch)
{
    return ch == 0 || ch == '!' || ch == ' ' || ch == '\t';
}

static const uint8_t *default_fcb(uint8_t *target, const uint8_t *text)
{
    while (*text == ' ' || *text == '\t') ++text;
    memset(target + 1, ' ', 11);
    if (*text >= 'A' && *text <= 'P' && text[1] == ':') {
        target[0] = *text - 'A' + 1;
        text += 2;
    }
    unsigned index = 1, end = 9;
    while (!argument_end(*text)) {
        uint8_t ch = *text++;
        if (ch == '.') {
            index = 9;
            end = 12;
        } else if (ch == '*') {
            while (index < end) target[index++] = '?';
        } else if (index < end) {
            target[index++] = ch;
        }
    }
    return text;
}

static void make_page(void)
{
    make_jump(0, GUEST_BIOS + 3);
    make_jump(5, GUEST_BDOS);
    memory[3] = saved_io;
    page_drive();

    /* CP/M-80 overlays the first FCB's allocation area with FCB2. */
    default_fcb(memory + 0x6c, default_fcb(memory + 0x5c, tail));

    /* CCP tail omits the first separator. CP/M-80 includes it. */
    unsigned length = 0;
    if (*tail && *tail != '!') memory[DEFAULT_DMA + 1 + length++] = ' ';
    for (unsigned i = 0; length < 126 && tail[i] && tail[i] != '!'; ++i)
        memory[DEFAULT_DMA + 1 + length++] = tail[i];
    memory[DEFAULT_DMA] = length;
    memory[DEFAULT_DMA + 1 + length] = '\r';

    for (unsigned fn = 0; fn <= 16; ++fn)
        make_jump(GUEST_BIOS + 3 * fn, GUEST_BIOS + 3 * fn);

    z80_bus_store(memory, GUEST_DPB, CPM_DISK_SPT);
    memory[GUEST_DPB + 2] = CPM_DISK_BSH;
    memory[GUEST_DPB + 3] = CPM_DISK_BLM;
    memory[GUEST_DPB + 4] = CPM_DISK_EXM;
    z80_bus_store(memory, GUEST_DPB + 5, CPM_DISK_DSM);
    z80_bus_store(memory, GUEST_DPB + 7, CPM_DISK_DRM);
    memory[GUEST_DPB + 9] = CPM_DISK_AL0;
    memory[GUEST_DPB + 10] = CPM_DISK_AL1;
    z80_bus_store(memory, GUEST_DPB + 11, CPM_DISK_CKS);
    z80_bus_store(memory, GUEST_DPB + 13, CPM_DISK_OFF);
    for (unsigned disk = 0; disk < CPM_DRIVE_COUNT; ++disk) {
        unsigned header = GUEST_DPH + 16 * disk;
        z80_bus_store(memory, header + 8, DIRECTORY);
        z80_bus_store(memory, header + 10, GUEST_DPB);
        z80_bus_store(memory, header + 14, ALLOCATION + disk * ALV_BYTES);
    }
}

void cpm_z80_console_wait(void)
{
    if (!active) return;
    while (!bios_const()) cpm_z80_service();
}

static unsigned search(unsigned function, unsigned address)
{
    if (!span(bdos_dma, RECORD)) return BDOS_FAILURE;
    if (function == 17) {
        search_live = 0;
        if (!span(address, FCB_SEQ)) return BDOS_FAILURE;
        unsigned disk = memory[address] ? memory[address] - 1u : current_disk();
        if (memory[address] != '?' && drive_status(disk) == CPM_ARM_DRIVE_UNAVAILABLE)
            return BDOS_FAILURE;
        memcpy(search_fcb, memory + address, FCB_SEQ);
        search_live = 1;
    }
    if (!search_live) return BDOS_FAILURE;
    bdos(26, (uintptr_t)bounce);
    unsigned result = bdos(function, (uintptr_t)search_fcb);
    if (function == 17) memcpy(memory + address, search_fcb, FCB_SEQ);
    if (result < 4) memcpy(memory + bdos_dma, bounce, RECORD);
    else search_live = 0;
    return result;
}

static unsigned file_call(unsigned function, unsigned address)
{
    unsigned size = function >= 33 ? FCB_RANDOM : FCB_SEQ;
    if (!span(address, size)) return BDOS_FAILURE;
    unsigned disk = memory[address] ? memory[address] - 1u : current_disk();
    unsigned status = drive_status(disk);
    if (status == CPM_ARM_DRIVE_UNAVAILABLE) return BDOS_FAILURE;

    int reads = function == 20 || function == 33;
    int writes = function == 21 || function == 34 || function == 40;
    int changes = writes || function == 19 || function == 22 ||
                  function == 23 || function == 30;
    if ((reads || writes) && !span(bdos_dma, RECORD)) return BDOS_FAILURE;
    if (changes && (status == CPM_ARM_DRIVE_READ_ONLY || (bdos(29, 0) & (1u << disk))))
        return BDOS_FAILURE;

    memcpy(fcb, memory + address, size);
    if ((function == 20 || function == 21 || function == 36) && fcb[32] > 128)
        return BDOS_FAILURE;
    if (writes && (fcb[9] & 0x80)) return BDOS_FAILURE;
    if (writes || (function == 16 && !(fcb[14] & 0x80))) {
        /* A dirty FCB must not commit directory blocks or out-of-range entries. */
        for (unsigned at = 16; at < 32; at += 2) {
            unsigned block = fcb[at] | ((unsigned)fcb[at + 1] << 8);
            if (block && (block < CPM_DISK_DIRECTORY_BLOCKS || block > CPM_DISK_DSM))
                return BDOS_FAILURE;
        }
    }
    if (function == 16 && !(fcb[14] & 0x80) &&
        (status == CPM_ARM_DRIVE_READ_ONLY || (bdos(29, 0) & (1u << disk))))
        return BDOS_FAILURE;
    if (writes) memcpy(bounce, memory + bdos_dma, RECORD);
    if (reads || writes) bdos(26, (uintptr_t)bounce);
    search_live = 0;
    unsigned result = bdos(function, (uintptr_t)fcb);
    memcpy(memory + address, fcb, size);
    if (reads && result == 0) memcpy(memory + bdos_dma, bounce, RECORD);
    return result;
}

static unsigned guest_bdos(unsigned function, unsigned arg)
{
    unsigned byte = arg & 0xff;
    switch (function) {
    case 1:
        cpm_z80_console_wait();
        return bdos(1, 0);
    case 2: case 3: case 4: case 5:
        return bdos(function, byte);
    case 6:
        if (byte == 0xff) return bios_const() ? bios_conin() : 0;
        bios_conout(byte);
        return 0;
    case 7:
        return bios_getiobyte();
    case 8:
        bios_setiobyte(byte);
        memory[3] = byte;
        return 0;
    case 9:
        for (unsigned i = arg; i < GUEST_BDOS; ++i)
            if (memory[i] == '$') return bdos(9, (uintptr_t)(memory + arg));
        return BDOS_FAILURE;
    case 10:
        if (!span(arg, 2) || !span(arg, 2u + memory[arg]))
            return BDOS_FAILURE;
        return bdos(10, (uintptr_t)(memory + arg));
    case 11:
        return bios_const();
    case 12:
        return 0x0022;
    case 13:
        search_live = 0;
        bdos_dma = DEFAULT_DMA;
        bdos(13, 0);
        bdos(14, 0);
        page_drive();
        return 0;
    case 14:
        if (drive_status(byte) == CPM_ARM_DRIVE_UNAVAILABLE) return BDOS_FAILURE;
        search_live = 0;
        bdos(14, byte);
        page_drive();
        return 0;
    case 15: case 16: case 19: case 20: case 21: case 22: case 23:
    case 30: case 33: case 34: case 35: case 36: case 40:
        return file_call(function, arg);
    case 17: case 18:
        return search(function, arg);
    case 24: case 25: case 28:
        return bdos(function, 0);
    case 26:
        bdos_dma = arg;
        return span(arg, RECORD) ? 0 : BDOS_FAILURE;
    case 27: {
        unsigned disk = current_disk();
        if (drive_status(disk) == CPM_ARM_DRIVE_UNAVAILABLE) return 0;
        if (!(bdos(24, 0) & (1u << disk))) bdos(14, disk);
        return allocation_vector(disk);
    }
    case 29: {
        unsigned vector = bdos(29, 0);
        for (unsigned disk = 0; disk < CPM_DRIVE_COUNT; ++disk)
            if (drive_status(disk) == CPM_ARM_DRIVE_READ_ONLY) vector |= 1u << disk;
        return vector;
    }
    case 31:
        return GUEST_DPB;
    case 32: {
        if (byte != 0xff && byte > 15) return BDOS_FAILURE;
        unsigned result = bdos(32, byte);
        if (byte != 0xff) {
            search_live = 0;
            page_drive();
        }
        return result;
    }
    case 37:
        search_live = 0;
        return bdos(37, arg);
    default:
        return BDOS_FAILURE;
    }
}

static void guest_bios(unsigned fn)
{
    unsigned bc = cpu.registers.word[Z80_BC];
    unsigned de = cpu.registers.word[Z80_DE];
    switch (fn) {
    case M3_CONIN:
        cpm_z80_console_wait();
        /* Fall through to the native BIOS console input. */
        /* fall through */
    case M3_CONST: case M3_CONOUT: case M3_LIST: case M3_PUNCH:
    case M3_READER: case M3_LISTST:
        cpu.registers.byte[Z80_A] = cpm_bios_call(fn, bc & 0xff, 0);
        break;
    case M3_HOME:
        track = 0;
        break;
    case M3_SELDSK:
        drive = bc & 0xff;
        cpu.registers.word[Z80_HL] = drive_status(drive) == CPM_ARM_DRIVE_UNAVAILABLE
            ? 0 : GUEST_DPH + 16 * drive;
        if (cpu.registers.word[Z80_HL]) allocation_vector(drive);
        break;
    case M3_SETTRK: track = bc; break;
    case M3_SETSEC: sector = bc; break;
    case M3_SETDMA: bios_dma = bc; break;
    case M3_READ:
        cpu.registers.byte[Z80_A] = 1;
        if (span(bios_dma, RECORD) && cpm_bios_read_record(drive, track, sector, bounce) == 0) {
            memcpy(memory + bios_dma, bounce, RECORD);
            cpu.registers.byte[Z80_A] = 0;
        }
        break;
    case M3_WRITE:
        cpu.registers.byte[Z80_A] = 1;
        break;
    case M3_SECTRAN:
        cpu.registers.word[Z80_HL] = UINT16_MAX;
        if (bc < CPM_DISK_SPT && (!de || span(de, bc + 1)))
            cpu.registers.word[Z80_HL] = bios_sectran(de ? memory[de + bc] : bc, NULL);
        break;
    }
}

static void execute(void)
{
    for (;;) {
        cpm_z80_service();
        Z80Emulate(&cpu, 16384, &bus);
        if (cpu.status || bus.port_access) {
            notice(cpu.status == Z80_STATUS_HALT ? "\r\nZ80 HALT\r\n" :
                   "\r\nUnsupported Z80 operation\r\n");
            return;
        }

        unsigned pc = cpu.pc;
        if (pc == 0 || pc == GUEST_BIOS || pc == GUEST_BIOS + 3) return;
        if (pc != 5 && pc < GUEST_BDOS) continue;
        unsigned sp = cpu.registers.word[Z80_SP];
        if (!span(sp, 2)) {
            notice("\r\nInvalid Z80 stack\r\n");
            return;
        }
        bios_setiobyte(memory[3]);
        if (pc == 5 || pc == GUEST_BDOS) {
            unsigned fn = cpu.registers.byte[Z80_C];
            if (!fn) return;
            unsigned result = guest_bdos(fn, cpu.registers.word[Z80_DE]);
            cpu.registers.word[Z80_HL] = result;
            cpu.registers.byte[Z80_A] = result;
            cpu.registers.byte[Z80_B] = result >> 8;
        } else if (pc >= GUEST_BIOS && pc <= GUEST_BIOS + 3 * 16 &&
                   (pc - GUEST_BIOS) % 3 == 0) {
            guest_bios((pc - GUEST_BIOS) / 3);
        } else {
            notice("\r\nInvalid Z80 entry\r\n");
            return;
        }
        cpu.pc = z80_bus_word(memory, sp);
        cpu.registers.word[Z80_SP] = sp + 2;
    }
}

unsigned short glue_loadz80(void)
{
    memory = __cpm_tpa_start;
    bounce = memory + GUEST_BYTES;
    if (!cpm_bios_in_tpa((uintptr_t)memory, GUEST_BYTES + RECORD)) {
        bdos(16, (uintptr_t)cmdfcb);
        return 8;
    }
    memset(memory, 0, GUEST_BYTES);
    saved_io = bios_getiobyte();
    active = 1;
    bdos(26, (uintptr_t)bounce);
    unsigned end = COM_BASE, result;
    unsigned short error = 0;
    while ((result = bdos(20, (uintptr_t)cmdfcb)) == 0) {
        if (end == COM_BASE &&
            ((!memcmp(bounce + 4, "ARM\0", 4)) ||
             (!memcmp(bounce, "\x7f" "ELF", 4)))) {
            error = 9;
            break;
        }
        if (end > LOAD_LIMIT - RECORD) {
            error = 10;
            break;
        }
        memcpy(memory + end, bounce, RECORD);
        end += RECORD;
    }
    if (bdos(16, (uintptr_t)cmdfcb) > 3 && !error) error = 5;
    if (!error && result != 1) error = 5;
    if (!error && end == COM_BASE) error = 11;
    if (error) {
        cpm_z80_reset();
        return error;
    }

    bdos(32, user);
    bdos(14, cur_disk);
    make_page();
    bdos_dma = bios_dma = DEFAULT_DMA;
    drive = current_disk();
    track = sector = 0;
    search_live = 0;
    memset(&cpu, 0, sizeof cpu);
    Z80Reset(&cpu);
    cpu.pc = COM_BASE;
    cpu.registers.word[Z80_SP] = GUEST_BDOS - 2;
    cpu.registers.byte[Z80_C] = memory[4];
    bus = (cpm_z80_bus){memory, GUEST_BDOS, 0};
    cpm_bios_call(CPM_TERM_RAW, CPM_TERM_RAW_VERSION, 1);

    execute();
    bdos(0, 0);
    return 0;
}
