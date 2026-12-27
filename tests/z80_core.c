/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../cpm/z80core/z80emu.h"
#include "../cpm/z80core/z80user.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t memory[65536];
static cpm_z80_bus bus = {memory, 0xf000, 0};
static Z80_STATE cpu;

static void reset(uint16_t address)
{
    memset(&cpu, 0, sizeof cpu);
    memset(memory, 0, sizeof memory);
    bus.port_access = 0;
    Z80Reset(&cpu);
    cpu.pc = address;
}

static void smoke(void)
{
    reset(0x100);
    const uint8_t code[] = {
        0x31, 0x00, 0x80,       /* LD SP,8000h */
        0xdd, 0x21, 0xfe, 0xff, /* LD IX,FFFEh */
        0xdd, 0xcb, 2, 0xc6,    /* SET 0,(IX+2), wraps to zero */
        0xcd, 5, 0,            /* CALL 5 */
        0x76                    /* HALT */
    };
    memcpy(memory + 0x100, code, sizeof code);
    Z80Emulate(&cpu, 1000, &bus);
    assert(cpu.pc == 5 && !cpu.status && memory[0] == 1);
    assert(cpu.registers.word[Z80_SP] == 0x7ffe);
    cpu.pc = z80_bus_word(memory, 0x7ffe);
    Z80Emulate(&cpu, 1000, &bus);
    assert(cpu.status == Z80_STATUS_HALT);

    reset(0x100);
    memory[0x100] = 0xd3; /* OUT (20h),A */
    memory[0x101] = 0x20;
    Z80Emulate(&cpu, 1000, &bus);
    assert(bus.port_access && cpu.pc == 0x102);

    reset(0x100);
    memset(memory, 0xdd, sizeof memory);
    Z80Emulate(&cpu, 1024, &bus);
    assert(cpu.status == Z80_STATUS_PREFIX);
    puts("PASS Z80 wrap, instruction boundary, HALT, prefix budget and port stop");
}

static void exerciser(const char *file)
{
    FILE *input = fopen(file, "rb");
    assert(input);
    reset(0x100);
    assert(fread(memory + 0x100, 1, 0xe000, input) > 0 && feof(input));
    fclose(input);
    cpu.registers.word[Z80_SP] = 0xeffe;
    for (;;) {
        Z80Emulate(&cpu, 1000000, &bus);
        if (cpu.status || bus.port_access)
            fprintf(stderr, "exerciser stopped at %04x status=%d port=%d\n",
                    cpu.pc, cpu.status, bus.port_access);
        assert(!cpu.status && !bus.port_access);
        if (!cpu.pc) break;
        if (cpu.pc != 5) continue;
        unsigned arg = cpu.registers.word[Z80_DE];
        unsigned fn = cpu.registers.byte[Z80_C];
        if (!fn) break;
        if (fn == 2) putchar(arg & 0xff);
        else if (fn == 9) {
            for (; arg < 0xf000 && memory[arg] != '$'; ++arg) putchar(memory[arg]);
            assert(arg < 0xf000);
        } else assert(!"unsupported exerciser BDOS function");
        fflush(stdout);
        uint16_t sp = cpu.registers.word[Z80_SP];
        cpu.pc = z80_bus_word(memory, sp);
        cpu.registers.word[Z80_SP] = sp + 2;
    }
}

int main(int argc, char **argv)
{
    smoke();
    for (int i = 1; i < argc; ++i) exerciser(argv[i]);
    return 0;
}
