/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_Z80USER_H
#define CPM_Z80USER_H

#include <stdint.h>

typedef struct {
    uint8_t *memory;
    uint16_t resident_base;
    int port_access;
} cpm_z80_bus;

static inline uint16_t z80_bus_word(const uint8_t *memory, uint16_t addr)
{
    return memory[addr] | ((uint16_t)memory[(uint16_t)(addr + 1)] << 8);
}

static inline void z80_bus_store(uint8_t *memory, uint16_t addr, uint16_t value)
{
    memory[addr] = (uint8_t)value;
    memory[(uint16_t)(addr + 1)] = (uint8_t)(value >> 8);
}

#define Z80_BUS ((cpm_z80_bus *)context)
#define Z80_TRAP_PC(addr) ((uint16_t)(addr) == 0 || (uint16_t)(addr) == 5 || \
                          (uint16_t)(addr) >= Z80_BUS->resident_base)
#define Z80_READ_BYTE(addr, value) ((value) = Z80_BUS->memory[(uint16_t)(addr)])
#define Z80_WRITE_BYTE(addr, value) (Z80_BUS->memory[(uint16_t)(addr)] = (uint8_t)(value))
#define Z80_READ_WORD(addr, value) ((value) = z80_bus_word(Z80_BUS->memory, (uint16_t)(addr)))
#define Z80_WRITE_WORD(addr, value) z80_bus_store(Z80_BUS->memory, (uint16_t)(addr), (uint16_t)(value))
#define Z80_FETCH_BYTE Z80_READ_BYTE
#define Z80_FETCH_WORD Z80_READ_WORD
#define Z80_READ_WORD_INTERRUPT Z80_READ_WORD
#define Z80_WRITE_WORD_INTERRUPT Z80_WRITE_WORD
#define Z80_INPUT_BYTE(port, value) do { \
    (void)(port); (value) = 0xff; Z80_BUS->port_access = 1; number_cycles = 0; \
} while (0)
#define Z80_OUTPUT_BYTE(port, value) do { \
    (void)(port); (void)(value); Z80_BUS->port_access = 1; number_cycles = 0; \
} while (0)
#endif
