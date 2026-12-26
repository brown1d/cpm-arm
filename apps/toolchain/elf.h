/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_TOOLCHAIN_ELF_H
#define CPM_TOOLCHAIN_ELF_H

#include "common.h"

enum {
    ELF_HEADER = 52, ELF_SECTION = 40, ELF_SYMBOL = 16, ELF_REL = 8,
    ELF_LIMIT = 128, ELF_ARM = 40,
    S_PROGBITS = 1, S_SYMTAB = 2, S_STRTAB = 3, S_NOBITS = 8, S_REL = 9,
    S_ATTRIBUTES = 0x70000003, S_RELA = 4,
    F_WRITE = 1, F_ALLOC = 2, F_EXEC = 4, F_TLS = 1024,
    B_LOCAL = 0, B_GLOBAL = 1, B_WEAK = 2,
    T_NOTYPE = 0, T_OBJECT = 1, T_FUNC = 2, T_SECTION = 3, T_FILE = 4,
    SEC_ABS = 0xfff1, SEC_COMMON = 0xfff2,
    R_PC24 = 1, R_ABS32 = 2, R_REL32 = 3, R_CALL = 28, R_JUMP24 = 29
};

struct elf_section {
    uint32_t name, type, flags, address, offset, size, link, info, align, entry;
};
struct elf_symbol {
    uint32_t name, value, size;
    uint8_t info, other;
    uint16_t section;
};
struct elf {
    struct bytes file, names, strings;
    uint32_t table;
    uint16_t sections, symtab, symbols;
};

struct elf_section elf_section(const struct elf *, unsigned);
struct elf_symbol elf_symbol(const struct elf *, unsigned);
const char *elf_string(struct bytes, uint32_t);
const char *elf_open(struct bytes, struct elf *, bool record_padding);
const char *elf_section_name(const struct elf *, struct elf_section);
const char *elf_symbol_name(const struct elf *, struct elf_symbol);
bool elf_export(struct elf_symbol);
void elf_put_section(struct writer *, struct elf_section);
void elf_put_symbol(struct writer *, struct elf_symbol);
#endif
