/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "utility.h"
#include "../../cpm/arm_debug.h"
#include "../../cpm/arm_image.h"
#include "../toolchain/elf.h"

enum { DISPLAY_BYTES = 128 };
static unsigned char image[128 * 1024];
static uint32_t length, entry, cursor, base, file_length;
static unsigned header_length;
static void *application_page;

static bool hex_number(const char **args, uint32_t *value)
{
    const char *text = skip_spaces(*args);
    unsigned count = 0;
    uint32_t number = 0;
    while ((*text >= '0' && *text <= '9') || (*text >= 'A' && *text <= 'F')) {
        if (count++ == 8)
            return false;
        number = (number << 4) | (*text <= '9' ? *text - '0' : *text - 'A' + 10);
        ++text;
    }
    *args = skip_spaces(text);
    *value = number;
    return count != 0;
}

static const char *load_image(const char *args)
{
    struct fcb file = {0};
    if (!parse_name(&args, &file.name) || *args ||
        file.name.ext[0] != 'A' || file.name.ext[1] != 'R' || file.name.ext[2] != 'M')
        return "use E [A:]FILE.ARM";
    const char *error = drive_error(&file.name, false);
    if (error)
        return error;
    if (file_call(FILE_OPEN, &file) > 3)
        return "file not found";

    unsigned count = file_records(&file.name);
    length = 0;
    if (!count || count > sizeof image / RECORD_SIZE)
        error = "image is empty or exceeds 128 KiB";
    for (unsigned i = 0; i < count && !error; ++i)
        if (transfer(FILE_READ, &file, image + i * RECORD_SIZE))
            error = "cannot read image record";
    if (file_call(FILE_CLOSE, &file) > 3 && !error)
        error = "cannot close image";
    if (error)
        return error;

    struct arm_image loaded;
    if (arm_image_header(image, count * RECORD_SIZE, &loaded) ||
        loaded.file_bytes > sizeof image || count != (loaded.file_bytes + RECORD_SIZE - 1) / RECORD_SIZE ||
        arm_image_relocate(image, &loaded, loaded.base))
        return "invalid ARM image";
    entry = loaded.entry;
    base = cursor = loaded.base;
    length = loaded.initialized;
    file_length = loaded.file_bytes;
    header_length = loaded.version == ARM_RELOC_FORMAT ? ARM_RELOC_HEADER : CPM_ARM_HEADER_BYTES;
    return NULL;
}

static const char *display(const char *args)
{
    uint32_t start = cursor;
    uint32_t last = base + length - 1;
    if (*args && !hex_number(&args, &start))
        return "use D [start[,end]]";
    uint32_t end;
    if (*args == ',') {
        ++args;
        if (!hex_number(&args, &end) || *args)
            return "use D [start[,end]]";
    } else {
        if (*args || start < base || start > last)
            return "address outside loaded image";
        end = last - start >= DISPLAY_BYTES ? start + DISPLAY_BYTES - 1 : last;
    }
    if (start < base || end < start || end > last)
        return "range outside loaded image";
    cursor = start;
    while (cursor <= end) {
        size_t count = end - cursor + 1;
        if (count > 16)
            count = 16;
        dump_line(cursor, image + cursor - base, count);
        cursor += count;
    }
    return NULL;
}

static const char *set_byte(const char *args)
{
    uint32_t address, value;
    if (!hex_number(&args, &address) || !hex_number(&args, &value) || *args || value > 255)
        return "use S address byte";
    if (address < base + header_length || address >= base + length)
        return "address outside image payload";
    image[address - base] = value;
    return NULL;
}

static void show_entry(void)
{
    say("ENTRY ");
    print_hex(entry & ~1u, 8);
    say(entry & 1 ? " THUMB" : " ARM");
    say("  BYTES ");
    print_hex(length, 8);
    say("\r\n");
}

static const char *disassemble(const char *text)
{
    uint32_t address = entry;
    if (*text && (!hex_number(&text, &address) || *text)) return "use L [hex address]";
    bool t = address & 1;
    address &= ~1u;
    unsigned width = t ? 2 : 4;
    if ((address & (width - 1)) || address < base + header_length ||
        address > base + length - width) return "instruction outside image";
    for (unsigned i = 0; i < 8 && address <= base + length - width; ++i) {
        const uint8_t *p = image + address - base;
        uint32_t word = t ? get16(p) : get32(p);
        unsigned bytes = width;
        const char *name = t ? ".hword" : ".word";
        if (t) {
            if ((word & 0xfe00) == 0xb400) name = "push";
            else if ((word & 0xfe00) == 0xbc00) name = "pop";
            else if ((word & 0xff87) == 0x4700) name = "bx";
            else if ((word & 0xff87) == 0x4780) name = "blx";
            else if ((word & 0xf800) == 0x2000) name = "movs";
            else if ((word & 0xf800) == 0x6800) name = "ldr";
            else if ((word & 0xf800) == 0x7800) name = "ldrb";
            else if ((word & 0xf800) == 0xe000) name = "b";
            else if ((word & 0xf800) >= 0xe800 && address <= base + length - 4) {
                unsigned next = get16(p + 2);
                if ((word & 0xf800) == 0xf000 && (next & 0xd000) == 0xd000) name = "bl";
                else if ((word & 0xfbf0) == 0xf100 && !(next & 0x8000)) name = "add.w";
                else if ((word & 0xfbff) == 0xf04f && !(next & 0x8000)) name = "mov.w";
                else if ((word & 0xfff0) == 0xf810 && (next & 0x0800)) name = "ldrb.w";
                else name = ".inst.w";
                word = word << 16 | next;
                bytes = 4;
            }
        } else {
            if ((word & 0x0fff0000) == 0x092d0000) name = "push";
            else if ((word & 0x0fff0000) == 0x08bd0000) name = "pop";
            else if ((word & 0x0ffffff0) == 0x012fff10) name = "bx";
            else if ((word & 0x0ffffff0) == 0x012fff30) name = "blx";
            else if ((word & 0x0f000000) == 0x0b000000) name = "bl";
            else if ((word & 0x0f000000) == 0x0a000000) name = "b";
            else if ((word & 0x0de00000) == 0x01a00000) name = "mov";
            else if ((word & 0x0de00000) == 0x00800000) name = "add";
            else if ((word & 0x0c500000) == 0x04500000) name = "ldrb";
            else if ((word & 0x0c500000) == 0x04100000) name = "ldr";
        }
        print_hex(address, 8);
        say(" ");
        print_hex(word, bytes * 2);
        say(" ");
        say(name);
        say("\r\n");
        address += bytes;
    }
    return NULL;
}

static const char *symbols(const char *args)
{
    static uint8_t buffer[CPM_DEBUG_IMAGE_MAX];
    struct file_name name;
    if (!parse_name(&args, &name) || *args || !extension(&name, "O")) return "use Y FILE.O";
    struct bytes file;
    const char *error = read_file(&name, buffer, sizeof buffer, &file);
    if (error) return error;
    struct elf object;
    error = elf_open(file, &object, true);
    if (error) return error;
    for (unsigned i = 1; i < object.symbols; ++i) {
        struct elf_symbol symbol = elf_symbol(&object, i);
        if (!elf_export(symbol)) continue;
        print_hex(symbol.value, 8);
        say(" ");
        say(elf_symbol_name(&object, symbol));
        say("\r\n");
    }
    return NULL;
}

static const char *debug_start(const char *tail)
{
    struct cpm_debug_request request = {.image = image, .size = file_length};
    size_t n = slen(tail);
    if (n >= sizeof request.tail) return "debug command tail too long";
    memcpy(request.tail, tail, n);
    typedef unsigned (*bdos_entry)(unsigned short, unsigned);
    bdos_entry service = *(bdos_entry *)((unsigned char *)application_page + CPM_ARM_BDOS_OFFSET);
    service(CPM_DEBUG_START, (uintptr_t)&request);
    return "resident debugger unavailable or image invalid";
}

void app_main(void *basepage)
{
    application_page = basepage;
    const char *args = skip_spaces(utility_start(basepage));
    say("DDT-ARM image monitor\r\n");
    if (*args) {
        const char *error = load_image(args);
        if (error)
            report("DDT", error);
        else
            show_entry();
    }

    for (;;) {
        char line[64];
        say("-");
        if (!read_command(line, sizeof line))
            return;
        const char *text = skip_spaces(line);
        if (!*text)
            continue;
        char op = *text++;
        text = skip_spaces(text);
        const char *error = NULL;
        if (op == 'Q' && !*text)
            return;
        if (op == 'E') {
            error = load_image(text);
            if (!error)
                show_entry();
        } else if (op == 'Y') {
            error = symbols(text);
        } else if (op == 'D' || op == 'S' || op == 'L' || op == 'G' || (op == 'X' && !*text)) {
            if (!length)
                error = "load an ARM file with E first";
            else if (op == 'D')
                error = display(text);
            else if (op == 'S')
                error = set_byte(text);
            else if (op == 'L')
                error = disassemble(text);
            else if (op == 'G')
                error = debug_start(text);
            else
                show_entry();
        } else {
            say("E FILE.ARM  D [start[,end]]  S address byte  L [address]  Y FILE.O  G [tail]  X  Q\r\n");
        }
        if (error)
            report("DDT", error);
    }
}
