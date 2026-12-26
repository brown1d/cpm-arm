/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "utility.h"
#include "../../cpm/arm_abi.h"

enum { IMAGE_BASE = 0x00400100, DISPLAY_BYTES = 128 };
static unsigned char image[128 * 1024];
static uint32_t length, entry, cursor;

static uint32_t word(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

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

    uint32_t size = word(image + 20);
    uint32_t address = word(image + 12);
    uint32_t aligned = address & ~1u;
    unsigned width = address & 1 ? 2 : 4;
    if (word(image + 4) != CPM_ARM_TAG || word(image + 8) != IMAGE_BASE ||
        word(image + 16) != CPM_ARM_FORMAT || size < CPM_ARM_HEADER_BYTES ||
        size > sizeof image || count != (size + RECORD_SIZE - 1) / RECORD_SIZE ||
        aligned % width || aligned < IMAGE_BASE + CPM_ARM_HEADER_BYTES ||
        aligned > IMAGE_BASE + size - width)
        return "invalid ARM image";
    entry = address;
    cursor = IMAGE_BASE;
    length = size;
    return NULL;
}

static const char *display(const char *args)
{
    uint32_t start = cursor;
    uint32_t last = IMAGE_BASE + length - 1;
    if (*args && !hex_number(&args, &start))
        return "use D [start[,end]]";
    uint32_t end;
    if (*args == ',') {
        ++args;
        if (!hex_number(&args, &end) || *args)
            return "use D [start[,end]]";
    } else {
        if (*args || start < IMAGE_BASE || start > last)
            return "address outside loaded image";
        end = last - start >= DISPLAY_BYTES ? start + DISPLAY_BYTES - 1 : last;
    }
    if (start < IMAGE_BASE || end < start || end > last)
        return "range outside loaded image";
    cursor = start;
    while (cursor <= end) {
        size_t count = end - cursor + 1;
        if (count > 16)
            count = 16;
        dump_line(cursor, image + cursor - IMAGE_BASE, count);
        cursor += count;
    }
    return NULL;
}

static const char *set_byte(const char *args)
{
    uint32_t address, value;
    if (!hex_number(&args, &address) || !hex_number(&args, &value) || *args || value > 255)
        return "use S address byte";
    if (address < IMAGE_BASE + CPM_ARM_HEADER_BYTES || address >= IMAGE_BASE + length)
        return "address outside image payload";
    image[address - IMAGE_BASE] = value;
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

void app_main(void *basepage)
{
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
        } else if (op == 'D' || op == 'S' || (op == 'X' && !*text)) {
            if (!length)
                error = "load an ARM file with E first";
            else if (op == 'D')
                error = display(text);
            else if (op == 'S')
                error = set_byte(text);
            else
                show_entry();
        } else {
            say("E FILE.ARM  D [start[,end]]  S address byte  X  Q\r\n");
        }
        if (error)
            report("DDT", error);
    }
}
