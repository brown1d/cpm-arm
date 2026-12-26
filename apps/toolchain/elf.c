/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "elf.h"

struct elf_section elf_section(const struct elf *e, unsigned i)
{
    const uint8_t *p = e->file.data + e->table + i * ELF_SECTION;
    return (struct elf_section){get32(p), get32(p + 4), get32(p + 8), get32(p + 12),
                                get32(p + 16), get32(p + 20), get32(p + 24),
                                get32(p + 28), get32(p + 32), get32(p + 36)};
}

struct elf_symbol elf_symbol(const struct elf *e, unsigned i)
{
    struct elf_section table = elf_section(e, e->symtab);
    const uint8_t *p = e->file.data + table.offset + i * ELF_SYMBOL;
    return (struct elf_symbol){get32(p), get32(p + 4), get32(p + 8), p[12], p[13], get16(p + 14)};
}

const char *elf_string(struct bytes strings, uint32_t offset)
{
    if (offset >= strings.size) return NULL;
    for (uint32_t i = offset; i < strings.size; ++i)
        if (!strings.data[i]) return (const char *)strings.data + offset;
    return NULL;
}

const char *elf_section_name(const struct elf *e, struct elf_section s)
{
    return elf_string(e->names, s.name);
}

const char *elf_symbol_name(const struct elf *e, struct elf_symbol s)
{
    return elf_string(e->strings, s.name);
}

bool elf_export(struct elf_symbol s)
{
    return (s.info >> 4 == B_GLOBAL || s.info >> 4 == B_WEAK) && s.section;
}

static bool uleb(const uint8_t **p, const uint8_t *end, uint32_t *value)
{
    *value = 0;
    for (unsigned shift = 0; shift <= 28 && *p < end; shift += 7) {
        uint32_t byte = *(*p)++;
        if (shift == 28 && byte > 15) return false;
        *value |= (byte & 127) << shift;
        if (!(byte & 128)) return true;
    }
    return false;
}

static bool skip_string(const uint8_t **p, const uint8_t *end)
{
    while (*p < end)
        if (!*(*p)++) return true;
    return false;
}

static const char *file_attributes(const uint8_t *p, const uint8_t *end)
{
    while (p < end) {
        uint32_t tag, value;
        if (!uleb(&p, end, &tag)) return "invalid ARM file attribute";
        if (tag == 4 || tag == 5 || (tag >= 32 && (tag & 1))) {
            if (!skip_string(&p, end)) return "invalid ARM attribute string";
            continue;
        }
        if (!uleb(&p, end, &value)) return "invalid ARM attribute value";
        if (tag == 28 && value != 0 && value != 3) return "unsupported ARM calling convention";
        if (tag == 32 && !skip_string(&p, end)) return "invalid ARM compatibility attribute";
    }
    return NULL;
}

static const char *check_attributes(struct bytes section)
{
    const uint8_t *p = section.data, *end = p + section.size;
    if (p == end || *p++ != 'A') return "invalid ARM attributes version";
    while (p < end) {
        if (end - p < 4) return "truncated ARM attribute vendor";
        uint32_t size = get32(p);
        if (size < 5 || size > (uint32_t)(end - p)) return "invalid ARM attribute vendor size";
        const uint8_t *vendor_end = p + size;
        p += 4;
        const char *vendor = (const char *)p;
        if (!skip_string(&p, vendor_end)) return "invalid ARM attribute vendor";
        if (!same(vendor, "aeabi")) { p = vendor_end; continue; }
        while (p < vendor_end) {
            const uint8_t *begin = p;
            uint32_t tag;
            if (!uleb(&p, vendor_end, &tag) || vendor_end - p < 4)
                return "invalid ARM attribute subsection";
            size = get32(p);
            p += 4;
            if (size < (uint32_t)(p - begin) || size > (uint32_t)(vendor_end - begin))
                return "invalid ARM attribute subsection size";
            const uint8_t *subsection_end = begin + size;
            if (tag == 1) {
                const char *error = file_attributes(p, subsection_end);
                if (error) return error;
            }
            p = subsection_end;
        }
    }
    return NULL;
}

const char *elf_open(struct bytes file, struct elf *out, bool record_padding)
{
    const uint8_t *p = file.data;
    if (file.size < ELF_HEADER || p[0] != 127 || p[1] != 'E' || p[2] != 'L' || p[3] != 'F' ||
        p[4] != 1 || p[5] != 1 || p[6] != 1 || get16(p + 16) != 1 ||
        get16(p + 18) != ELF_ARM || get32(p + 20) != 1 ||
        get16(p + 40) != ELF_HEADER || get16(p + 46) != ELF_SECTION ||
        (get32(p + 36) & 0xff000400u) != 0x05000000u)
        return "expected an ELF32 little-endian ARM EABI5 object (base PCS)";

    *out = (struct elf){.file = file, .table = get32(p + 32), .sections = get16(p + 48)};
    unsigned shstr = get16(p + 50);
    if (!out->sections || out->sections > ELF_LIMIT || !shstr || shstr >= out->sections ||
        !range(file.size, out->table, out->sections * ELF_SECTION))
        return "invalid section table";
    uint32_t logical = out->table + out->sections * ELF_SECTION;
    for (unsigned i = 1; i < out->sections; ++i) {
        struct elf_section s = elf_section(out, i);
        if (s.align && !power_of_two(s.align)) return "invalid section alignment";
        if (s.type != S_NOBITS) {
            if (!range(file.size, s.offset, s.size)) return "section lies outside file";
            if (s.offset + s.size > logical) logical = s.offset + s.size;
        }
        if (s.type == S_ATTRIBUTES) {
            const char *error = check_attributes((struct bytes){p + s.offset, s.size});
            if (error) return error;
        }
        if (s.type == S_SYMTAB) {
            if (out->symtab || s.link >= out->sections || s.entry != ELF_SYMBOL ||
                !s.size || s.size % ELF_SYMBOL || s.size / ELF_SYMBOL > UINT16_MAX ||
                elf_section(out, s.link).type != S_STRTAB)
                return "invalid symbol table";
            out->symtab = i;
            out->symbols = s.size / ELF_SYMBOL;
        }
    }
    if (record_padding && !padding(file, logical, TEXT_EOF) && !padding(file, logical, 0))
        return "unexpected bytes after ELF object";
    if (!out->symtab) return "missing symbol table";
    struct elf_section str = elf_section(out, shstr);
    if (str.type != S_STRTAB) return "invalid section names";
    out->names = (struct bytes){p + str.offset, str.size};
    str = elf_section(out, elf_section(out, out->symtab).link);
    out->strings = (struct bytes){p + str.offset, str.size};

    for (unsigned i = 1; i < out->sections; ++i) {
        struct elf_section s = elf_section(out, i);
        if (!elf_section_name(out, s)) return "invalid section name";
        if (s.type == S_REL && (s.link != out->symtab || !s.info || s.info >= out->sections ||
                                s.size % ELF_REL || s.entry != ELF_REL))
            return "invalid relocation section";
    }
    for (unsigned i = 0; i < out->symbols; ++i) {
        struct elf_symbol s = elf_symbol(out, i);
        if (!elf_symbol_name(out, s) ||
            (s.section >= out->sections && s.section != SEC_ABS && s.section != SEC_COMMON))
            return "invalid symbol";
    }
    out->file.size = logical;
    return NULL;
}

void elf_put_section(struct writer *w, struct elf_section s)
{
    w32(w, s.name); w32(w, s.type); w32(w, s.flags); w32(w, s.address);
    w32(w, s.offset); w32(w, s.size); w32(w, s.link); w32(w, s.info);
    w32(w, s.align); w32(w, s.entry);
}

void elf_put_symbol(struct writer *w, struct elf_symbol s)
{
    w32(w, s.name); w32(w, s.value); w32(w, s.size);
    w8(w, s.info); w8(w, s.other); w16(w, s.section);
}
