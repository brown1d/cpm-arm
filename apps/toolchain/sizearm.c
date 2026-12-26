/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "archive.h"
#include "../../cpm/arm_image.h"

static uint8_t input[2 * TK_INPUT], listing[128 * 1024];
static struct member members[AR_MEMBERS];

static void number(const char *label, uint32_t value)
{
    say(label);
    decimal(value);
    say("\r\n");
}

static void address(const char *label, uint32_t value)
{
    say(label);
    print_hex(value, 8);
    say("\r\n");
}

static const char *object_sizes(struct bytes file, bool records)
{
    struct elf obj;
    const char *error = elf_open(file, &obj, records);
    if (error) return error;
    if (!records && obj.file.size != file.size) return "archive member contains trailing data";
    uint32_t count[4] = {0};
    for (unsigned i = 1; i < obj.sections; ++i) {
        struct elf_section sec = elf_section(&obj, i);
        if (!(sec.flags & F_ALLOC)) continue;
        unsigned class = sec.type == S_NOBITS ? 3 : sec.flags & F_EXEC ? 0 :
                         sec.flags & F_WRITE ? 2 : 1;
        if (sec.size > UINT32_MAX - count[class]) return "segment size overflow";
        count[class] += sec.size;
    }
    number("ELF file bytes ", obj.file.size);
    number("Text ", count[0]);
    number("Read-only data ", count[1]);
    number("Writable data ", count[2]);
    number("BSS ", count[3]);
    return NULL;
}

static bool hex_field(const char **p, uint32_t *value)
{
    const char *s = skip_spaces(*p);
    *value = 0;
    for (unsigned i = 0; i < 8; ++i) {
        char ch = upper(*s++);
        if (ch >= '0' && ch <= '9') *value = *value * 16 + ch - '0';
        else if (ch >= 'A' && ch <= 'F') *value = *value * 16 + ch - 'A' + 10;
        else return false;
    }
    *p = s;
    return true;
}

static bool line(const char **p, const char *prefix, uint32_t *first, uint32_t *second)
{
    if (!starts(*p, prefix)) return false;
    *p += slen(prefix);
    if (!hex_field(p, first) || (second && !hex_field(p, second))) return false;
    if (!starts(*p, "\r\n")) return false;
    *p += 2;
    return true;
}

static bool map_sizes(struct bytes file, struct arm_image *img, uint32_t sizes[4])
{
    uint32_t end = 0;
    while (end < file.size && file.data[end] != TEXT_EOF && file.data[end]) ++end;
    if (end == sizeof listing ||
        (!padding(file, end, TEXT_EOF) && !padding(file, end, 0))) return false;
    listing[end] = 0;
    const char *p = (const char *)listing;
    const char *version = img->version == ARM_RELOC_FORMAT ? "LOARM version 2\r\n" : "LOARM version 1\r\n";
    if (!starts(p, version)) return false;
    p += slen(version);
    uint32_t entry, base, initialized, bss, length, stack;
    if (!line(&p, "ENTRY ", &entry, NULL) || !line(&p, "IMAGE ", &base, &initialized) ||
        !line(&p, "BSS ", &bss, &length) || !line(&p, "STACK ", &stack, NULL) ||
        base != img->base || entry != img->entry || initialized != img->initialized ||
        stack != ARM_STACK_BASE || bss < base + initialized || bss > stack || length > stack - bss ||
        (img->version == ARM_RELOC_FORMAT &&
         (bss != base + img->bss_offset || length != img->bss_bytes)))
        return false;
    uint32_t declared[4] = {0};
    bool summary = starts(p, "SEGMENTS ");
    if (summary) {
        p += slen("SEGMENTS ");
        for (unsigned i = 0; i < 4; ++i)
            if (!hex_field(&p, &declared[i])) return false;
        if (!starts(p, "\r\n")) return false;
        p += 2;
    }
    const char *table = "\r\nADDRESS  SIZE     SECTION OBJECT\r\n";
    if (!starts(p, table)) return false;
    p += slen(table);
    uint32_t initialized_rows = 0, bss_rows = 0;
    while (*p) {
        uint32_t where, bytes;
        if (!hex_field(&p, &where) || !hex_field(&p, &bytes) || *p != ' ') return false;
        p = skip_spaces(p);
        unsigned group;
        if (where >= bss && bytes) group = 3;
        else if (starts(p, ".text")) group = 0;
        else if (starts(p, ".rodata")) group = 1;
        else group = 2;
        if (*p != '.') return false;
        while (*p && *p != ' ' && *p != '\r') ++p;
        if (*p++ != ' ' || !*p || *p == '\r') return false;
        while (*p && *p != '\r') ++p;
        if (!starts(p, "\r\n")) return false;
        p += 2;
        if (!bytes) continue;
        uint32_t first = group == 3 ? bss : base + (img->version == ARM_RELOC_FORMAT ? ARM_RELOC_HEADER : CPM_ARM_HEADER_BYTES);
        uint32_t limit = group == 3 ? bss + length : base + initialized;
        uint32_t *used = group == 3 ? &bss_rows : &initialized_rows;
        if (where < first || !range(limit, where, bytes) || !range(limit - first, *used, bytes))
            return false;
        *used += bytes;
        sizes[group] += bytes;
    }
    if (summary) {
        uint32_t remaining = initialized_rows;
        for (unsigned i = 0; i < 3; ++i) {
            if (declared[i] > remaining) return false;
            remaining -= declared[i];
        }
        if (remaining || declared[3] != bss_rows) return false;
        memcpy(sizes, declared, sizeof declared);
    }
    img->bss_offset = bss - base;
    img->bss_bytes = length;
    return true;
}

static const char *run(const char *command)
{
    struct file_name name, map;
    if (!parse_name(&command, &name)) return "use SIZEARM FILE.O|FILE.A|FILE.ARM [FILE.MAP]";
    bool executable = extension(&name, "ARM"), archive = extension(&name, "A");
    bool explicit_map = *command != 0;
    if ((!executable && !archive && !extension(&name, "O")) ||
        (explicit_map && (!executable || !parse_name(&command, &map) || *command || !extension(&map, "MAP"))))
        return "use SIZEARM FILE.O|FILE.A|FILE.ARM [FILE.MAP]";
    struct bytes file;
    const char *error = read_file(&name, input, sizeof input, &file);
    if (error) return error;
    if (archive) {
        unsigned count;
        error = archive_open(file, members, &count);
        for (unsigned i = 0; !error && i < count; ++i) {
            say(members[i].name);
            say("\r\n");
            error = object_sizes(members[i].object, false);
        }
        return error;
    }
    if (!executable) return object_sizes(file, true);

    struct arm_image img;
    if (arm_image_header(file.data, file.size, &img) ||
        (!padding(file, img.file_bytes, TEXT_EOF) && !padding(file, img.file_bytes, 0)) ||
        arm_image_relocate(input, &img, img.base))
        return "invalid or truncated ARM image";
    if (!explicit_map) {
        map = name;
        set_extension(&map, "MAP");
    }
    bool mapped = explicit_map || file_exists(&map);
    uint32_t segments[4] = {0};
    if (mapped) {
        struct bytes text;
        error = read_file(&map, listing, sizeof listing, &text);
        if (error) return error;
        if (!map_sizes(text, &img, segments)) return "invalid or mismatched LOARM map";
    }
    number("ARM version ", img.version);
    address("Load ", img.base);
    address(img.entry & 1 ? "Thumb entry " : "A32 entry ", img.entry & ~1u);
    number("Initialized bytes ", img.initialized);
    number("File bytes ", img.file_bytes);
    if (mapped) {
        number("Text ", segments[0]);
        number("Read-only data ", segments[1]);
        number("Writable data ", segments[2]);
    }
    if (mapped || img.version == ARM_RELOC_FORMAT) {
        address("BSS start ", img.base + img.bss_offset);
        number("BSS span ", img.bss_bytes);
        number("TPA free before stack ", ARM_STACK_BASE - img.base - img.bss_offset - img.bss_bytes);
    } else {
        say("BSS unknown without a map\r\n");
        number("TPA free before BSS and stack ", ARM_STACK_BASE - img.base - img.initialized);
    }
    return NULL;
}

void app_main(void *page)
{
    const char *error = run(utility_start(page));
    if (error) report("SIZEARM", error);
}
