/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "archive.h"
#include "../../cpm/arm_image.h"

enum {
    IMAGE_BASE = ARM_IMAGE_BASE, STACK_BASE = ARM_STACK_BASE, OBJECTS = 64,
    LIBRARIES = 8, SYMBOLS = 2048, MAP_BYTES = 128 * 1024
};

struct object {
    const char *name, *archive;
    struct elf elf;
    uint32_t address[ELF_LIMIT];
};

struct library {
    char name[13];
    struct member members[AR_MEMBERS];
    unsigned count;
    bool loaded[AR_MEMBERS];
};

struct global {
    const char *name;
    unsigned object, symbol;
    bool weak;
};

static struct object objects[OBJECTS];
static struct library libraries[LIBRARIES];
static struct global globals[SYMBOLS];
static unsigned object_count, library_count, global_count;
static uint8_t inputs[2 * TK_INPUT], image[2 * TK_INPUT], map[MAP_BYTES];
static uint32_t image_end, bss_start, memory_end, segment_bytes[4];
static bool relocatable;
static uint8_t sites[sizeof image / 32];
static uint32_t relocations;
static const char *where, *detail, *archive_name;

static unsigned global_find(const char *name)
{
    for (unsigned i = 1; i <= global_count; ++i)
        if (same(globals[i].name, name)) return i;
    return 0;
}

static bool linker_symbol(const char *name, uint32_t *value)
{
    if (same(name, "__bss_start") || same(name, "__bss_start__")) *value = bss_start;
    else if (same(name, "__bss_end") || same(name, "_end")) *value = memory_end;
    else if (same(name, "__image_start")) *value = IMAGE_BASE;
    else if (same(name, "__image_size")) *value = image_end - IMAGE_BASE;
    else return false;
    return true;
}

static const char *include_object(struct elf elf, const char *name, const char *from)
{
    where = name;
    archive_name = from;
    if (object_count == OBJECTS) return "too many linked objects";
    unsigned at = object_count++;
    objects[at] = (struct object){.name = name, .archive = from, .elf = elf};
    for (unsigned i = 1; i < elf.symbols; ++i) {
        struct elf_symbol sym = elf_symbol(&elf, i);
        const char *label = elf_symbol_name(&elf, sym);
        if (!elf_export(sym) || !*label) continue;
        bool weak = sym.info >> 4 == B_WEAK;
        unsigned slot = global_find(label);
        if (slot) {
            if (weak) continue;
            if (!globals[slot].weak) {
                detail = label;
                return "duplicate symbol";
            }
        } else {
            if (global_count + 1 == SYMBOLS) return "too many global symbols";
            slot = ++global_count;
        }
        globals[slot] = (struct global){label, at, i, weak};
    }
    return NULL;
}

static bool unresolved(const char *name)
{
    uint32_t value;
    if (global_find(name) || linker_symbol(name, &value)) return false;
    if (same(name, "_start")) return true;
    for (unsigned o = 0; o < object_count; ++o) {
        const struct elf *elf = &objects[o].elf;
        for (unsigned i = 1; i < elf->symbols; ++i) {
            struct elf_symbol s = elf_symbol(elf, i);
            if (!s.section && s.info >> 4 == B_GLOBAL && same(name, elf_symbol_name(elf, s)))
                return true;
        }
    }
    return false;
}

static const char *extract_libraries(void)
{
    bool changed;
    do {
        changed = false;
        for (unsigned l = 0; l < library_count; ++l) {
            struct library *lib = &libraries[l];
            for (unsigned m = 0; m < lib->count; ++m) {
                if (lib->loaded[m]) continue;
                const struct member *member = &lib->members[m];
                where = member->name;
                archive_name = lib->name;
                struct elf elf;
                const char *error = elf_open(member->object, &elf, false);
                if (error) return error;
                if (elf.file.size != member->object.size) return "invalid object member size";
                for (unsigned i = 1; i < elf.symbols; ++i) {
                    struct elf_symbol sym = elf_symbol(&elf, i);
                    const char *name = elf_symbol_name(&elf, sym);
                    if (!elf_export(sym) || !*name || !unresolved(name)) continue;
                    error = include_object(elf, member->name, lib->name);
                    if (error) return error;
                    changed = lib->loaded[m] = true;
                    break;
                }
            }
        }
    } while (changed);
    return NULL;
}

static unsigned section_class(struct elf_section s)
{
    if (s.type == S_NOBITS) return 3;
    if (s.flags & F_EXEC) return 0;
    return (s.flags & F_WRITE) ? 2 : 1;
}

static const char *layout(void)
{
    uint32_t at = IMAGE_BASE + (relocatable ? ARM_RELOC_HEADER : CPM_ARM_HEADER_BYTES);
    bss_start = 0;
    for (unsigned group = 0; group < 4; ++group) {
        if (group == 3) image_end = at;
        for (unsigned o = 0; o < object_count; ++o) {
            struct object *obj = &objects[o];
            where = obj->name;
            archive_name = obj->archive;
            for (unsigned i = 1; i < obj->elf.sections; ++i) {
                struct elf_section s = elf_section(&obj->elf, i);
                if (!(s.flags & F_ALLOC) || section_class(s) != group) continue;
                detail = elf_section_name(&obj->elf, s);
                if ((s.type != S_PROGBITS && s.type != S_NOBITS) ||
                    (s.flags & (F_TLS | 0x200u)) || s.align > 4096 ||
                    ((s.flags & F_EXEC) && (s.type == S_NOBITS || (s.size & 3))))
                    return "unsupported allocated section";
                uint32_t alignment = s.align ? s.align : 1;
                if ((s.flags & F_EXEC) && alignment < 4) alignment = 4;
                at = (at + alignment - 1) & ~(alignment - 1);
                if (!range(STACK_BASE, at, s.size)) return "image and BSS overlap transient stack";
                if (group == 3 && !bss_start && s.size) bss_start = at;
                obj->address[i] = at;
                if (group < 3) {
                    if (!range(sizeof image, at - IMAGE_BASE, s.size)) return "initialized image exceeds working memory";
                    memcpy(image + at - IMAGE_BASE, obj->elf.file.data + s.offset, s.size);
                }
                segment_bytes[group] += s.size;
                at += s.size;
            }
        }
    }
    if (!bss_start) bss_start = image_end;
    memory_end = at;
    detail = NULL;
    return NULL;
}

static const char *symbol_value(const struct object *obj, struct elf_symbol sym, uint32_t *value)
{
    const char *name = elf_symbol_name(&obj->elf, sym);
    if (sym.info >> 4 != B_LOCAL) {
        unsigned slot = global_find(name);
        if (slot) {
            struct global g = globals[slot];
            obj = &objects[g.object];
            sym = elf_symbol(&obj->elf, g.symbol);
        }
    }
    if (!sym.section) {
        if (linker_symbol(name, value) || sym.info >> 4 == B_WEAK || !*name) return NULL;
        return "undefined symbol";
    }
    if (sym.section == SEC_ABS) {
        *value = sym.value;
        return NULL;
    }
    if (sym.section == SEC_COMMON) return "unsupported common symbol";
    struct elf_section s = elf_section(&obj->elf, sym.section);
    if (!obj->address[sym.section] || !range(s.size, sym.value, sym.size))
        return "symbol outside allocated section";
    if ((sym.info & 15) == T_FUNC && (sym.value & 3)) return "unsupported Thumb or unaligned function";
    *value = obj->address[sym.section] + sym.value;
    return NULL;
}

static bool rebased_symbol(struct elf_symbol sym, const char *name)
{
    unsigned slot = sym.info >> 4 == B_LOCAL ? 0 : global_find(name);
    if (slot) sym = elf_symbol(&objects[globals[slot].object].elf, globals[slot].symbol);
    if (sym.section) return sym.section < SEC_ABS;
    uint32_t value;
    return linker_symbol(name, &value) && !same(name, "__image_size");
}

static const char *apply_relocations(void)
{
    for (unsigned o = 0; o < object_count; ++o) {
        struct object *obj = &objects[o];
        where = obj->name;
        archive_name = obj->archive;
        for (unsigned i = 1; i < obj->elf.symbols; ++i) {
            struct elf_symbol s = elf_symbol(&obj->elf, i);
            detail = elf_symbol_name(&obj->elf, s);
            if (s.section == SEC_COMMON) return "unsupported common symbol";
            if (s.section && s.section < obj->elf.sections && obj->address[s.section] &&
                ((starts(detail, "$t") && (detail[2] == 0 || detail[2] == '.')) ||
                 ((s.info & 15) == T_FUNC && (s.value & 3))))
                return "unsupported Thumb or unaligned function";
            if (!s.section && s.info >> 4 == B_GLOBAL) {
                uint32_t value = 0;
                const char *error = symbol_value(obj, s, &value);
                if (error) return error;
            }
        }
        for (unsigned i = 1; i < obj->elf.sections; ++i) {
            struct elf_section r = elf_section(&obj->elf, i);
            if (r.type != S_REL && r.type != S_RELA) continue;
            detail = elf_section_name(&obj->elf, r);
            if (!r.info || r.info >= obj->elf.sections) return "invalid relocation target";
            uint32_t base = obj->address[r.info];
            if (!base) continue;
            if (r.type != S_REL) return "unsupported relocation section";
            struct elf_section target = elf_section(&obj->elf, r.info);
            if (r.size && target.type != S_PROGBITS) return "relocation targets uninitialized storage";
            for (uint32_t k = 0; k < r.size; k += ELF_REL) {
                const uint8_t *record = obj->elf.file.data + r.offset + k;
                uint32_t offset = get32(record), info = get32(record + 4);
                if ((info >> 8) >= obj->elf.symbols || !range(target.size, offset, 4))
                    return "relocation outside target section or symbol table";
                unsigned type = info & 255;
                if (!type) continue;
                struct elf_symbol sym = elf_symbol(&obj->elf, info >> 8);
                detail = elf_symbol_name(&obj->elf, sym);
                uint32_t value = 0;
                const char *error = symbol_value(obj, sym, &value);
                if (error) return error;
                uint32_t place = base + offset;
                uint8_t *site = image + place - IMAGE_BASE;
                uint32_t word = get32(site);
                bool moves = rebased_symbol(sym, detail);
                if (relocatable && type != R_ABS32 && !moves)
                    return "PC-relative reference to a fixed address";
                if (type == R_ABS32) {
                    if (relocatable && moves) {
                        uint32_t offset = place - IMAGE_BASE;
                        uint8_t mask = 1u << (offset / 4 % 8);
                        if ((offset & 3) || (sites[offset / 32] & mask))
                            return "unaligned or duplicate relocation site";
                        sites[offset / 32] |= mask;
                        ++relocations;
                    }
                    put32(site, word + value);
                } else if (type == R_REL32) put32(site, word + value - place);
                else if (type == R_CALL || type == R_JUMP24 || type == R_PC24) {
                    if (!(target.flags & F_EXEC) || (place & 3) ||
                        (word & 0x0e000000u) != 0x0a000000u || (word >> 28) == 15 ||
                        (type == R_CALL && (word >> 24) != 0xeb))
                        return "invalid A32 branch relocation site";
                    int32_t addend = (int32_t)((word & 0x00ffffffu) << 8) / 64;
                    int64_t delta = (int64_t)value + addend - place;
                    if ((delta & 3) || delta < -0x02000000 || delta > 0x01fffffc)
                        return "A32 branch relocation out of range or unaligned";
                    put32(site, (word & 0xff000000u) | (((uint32_t)(delta / 4)) & 0x00ffffffu));
                } else return "unsupported ARM relocation type";
            }
        }
    }
    detail = NULL;
    return NULL;
}

static void map_text(struct writer *w, const char *text)
{
    append(w, text, (uint32_t)slen(text));
}

static void map_hex(struct writer *w, uint32_t value)
{
    for (unsigned i = 8; i; --i) w8(w, "0123456789ABCDEF"[(value >> ((i - 1) * 4)) & 15]);
}

static void make_map(struct writer *w, uint32_t entry)
{
    map_text(w, relocatable ? "LOARM version 2\r\nENTRY " : "LOARM version 1\r\nENTRY ");
    map_hex(w, entry);
    map_text(w, "\r\nIMAGE ");
    map_hex(w, IMAGE_BASE);
    w8(w, ' ');
    map_hex(w, image_end - IMAGE_BASE);
    map_text(w, "\r\nBSS ");
    map_hex(w, bss_start);
    w8(w, ' ');
    map_hex(w, memory_end - bss_start);
    map_text(w, "\r\nSTACK ");
    map_hex(w, STACK_BASE);
    map_text(w, "\r\nSEGMENTS");
    for (unsigned group = 0; group < 4; ++group) {
        w8(w, ' ');
        map_hex(w, segment_bytes[group]);
    }
    map_text(w, "\r\n\r\nADDRESS  SIZE     SECTION OBJECT\r\n");
    for (unsigned o = 0; o < object_count; ++o) {
        const struct object *obj = &objects[o];
        for (unsigned i = 1; i < obj->elf.sections; ++i) {
            if (!obj->address[i]) continue;
            struct elf_section s = elf_section(&obj->elf, i);
            map_hex(w, obj->address[i]);
            w8(w, ' ');
            map_hex(w, s.size);
            w8(w, ' ');
            map_text(w, elf_section_name(&obj->elf, s));
            w8(w, ' ');
            if (obj->archive) {
                map_text(w, obj->archive);
                w8(w, '(');
            }
            map_text(w, obj->name);
            if (obj->archive) w8(w, ')');
            map_text(w, "\r\n");
        }
    }
}

static const char *run(const char *tail)
{
    static char filenames[OBJECTS][13];
    tail = skip_spaces(tail);
    if (starts(tail, "-R ")) {
        relocatable = true;
        tail = skip_spaces(tail + 2);
    }
    struct file_name output;
    if (!parse_name(&tail, &output) || !extension(&output, "ARM") || !take(&tail, '=') || !*tail)
        return "usage: LOARM [-R] OUT.ARM=FILE.O[,FILE.O|LIB.A ...]";
    uint32_t used = 0;
    while (*tail) {
        struct file_name input;
        if (!parse_name(&tail, &input) || (!extension(&input, "O") && !extension(&input, "A")))
            return "expected .O or .A input";
        char name[13];
        file_text(&input, name);
        where = name;
        archive_name = detail = NULL;
        struct bytes file;
        const char *error = read_file(&input, inputs + used, sizeof inputs - used, &file);
        if (error) {
            say(name);
            say(": ");
            where = NULL;
            return error;
        }
        where = NULL;
        used += file.size;
        if (extension(&input, "A")) {
            if (library_count == LIBRARIES) return "too many input libraries";
            struct library *lib = &libraries[library_count++];
            memcpy(lib->name, name, slen(name) + 1);
            where = lib->name;
            error = archive_open(file, lib->members, &lib->count);
        } else {
            if (object_count == OBJECTS) return "too many input objects";
            char *filename = filenames[object_count];
            memcpy(filename, name, slen(name) + 1);
            where = filename;
            struct elf elf;
            error = elf_open(file, &elf, true);
            if (!error) error = include_object(elf, filename, NULL);
        }
        if (error) return error;
        if (take(&tail, ',') && !*tail) return "missing input after comma";
    }
    const char *error = extract_libraries();
    if (!error) error = layout();
    if (!error) error = apply_relocations();
    if (error) return error;

    where = detail = archive_name = NULL;
    unsigned slot = global_find("_start");
    if (!slot) return "missing global _start entry";
    struct global start = globals[slot];
    const struct object *obj = &objects[start.object];
    struct elf_symbol sym = elf_symbol(&obj->elf, start.symbol);
    uint32_t entry = 0;
    error = symbol_value(obj, sym, &entry);
    if (error) return error;
    if (sym.section >= obj->elf.sections || !(elf_section(&obj->elf, sym.section).flags & F_EXEC) ||
        !range(elf_section(&obj->elf, sym.section).size, sym.value, 4) ||
        (entry & 3) || entry < IMAGE_BASE + CPM_ARM_HEADER_BYTES || !range(image_end, entry, 4))
        return "_start is not an aligned A32 instruction in the initialized image";

    put32(image, 0xe59ff004);
    put32(image + 4, CPM_ARM_TAG);
    put32(image + 8, IMAGE_BASE);
    put32(image + 12, entry);
    uint32_t initialized = image_end - IMAGE_BASE;
    put32(image + 16, relocatable ? ARM_RELOC_FORMAT : CPM_ARM_FORMAT);
    put32(image + 20, initialized);
    uint32_t bytes = initialized;
    if (relocatable) {
        if (!range(sizeof image, initialized, relocations * 4))
            return "relocation table exceeds working memory";
        put32(image + 24, bss_start - IMAGE_BASE);
        put32(image + 28, memory_end - bss_start);
        put32(image + 32, relocations);
        for (uint32_t offset = ARM_RELOC_HEADER; offset + 4 <= initialized; offset += 4) {
            if (!(sites[offset / 32] & (1u << (offset / 4 % 8)))) continue;
            put32(image + bytes, offset);
            bytes += 4;
        }
        struct arm_image header;
        if (arm_image_header(image, bytes, &header) ||
            arm_image_relocate(image, &header, IMAGE_BASE))
            return "invalid relocatable image or absolute target";
    }
    struct writer listing = {map, 0, sizeof map, false};
    make_map(&listing, entry);
    if (listing.failed) return "link map exceeds working memory";
    error = write_link(&output, (struct bytes){image, bytes},
                       (struct bytes){map, listing.size});
    if (!error) say("LOARM: executable and map synced\r\n");
    return error;
}

void app_main(void *basepage)
{
    const char *error = run(utility_start(basepage));
    if (!error) return;
    if (archive_name) { say(archive_name); say("("); }
    if (where) say(where);
    if (archive_name) say(")");
    if (where) say(": ");
    if (detail && *detail) { say(detail); say(": "); }
    report("LOARM", error);
}
