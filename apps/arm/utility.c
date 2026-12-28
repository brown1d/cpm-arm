/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "utility.h"
#include "../../cpm/arm_abi.h"

#ifdef __TINYC__
typedef char fcb_layout_check[sizeof(struct fcb) == 36 && offsetof(struct fcb, random) == 33 ? 1 : -1];
#else
_Static_assert(sizeof(struct fcb) == 36 && offsetof(struct fcb, random) == 33, "CP/M FCB");
#endif

static unsigned (*bdos)(unsigned short, unsigned int);
static unsigned char default_drive;
static char command[RECORD_SIZE];
static unsigned char directory[RECORD_SIZE];

const char *utility_start(void *basepage)
{
    const unsigned char *page = basepage;
    typedef unsigned (*bdos_function)(unsigned short, unsigned int);
    bdos = *(const bdos_function *)(page + CPM_ARM_BDOS_OFFSET);
    default_drive = bdos(25, 0) + 1;
    const unsigned char *tail = page + CPM_ARM_TAIL_OFFSET;
    for (unsigned i = 0; i < tail[0] && i + 1 < sizeof command; ++i)
        command[i] = tail[i + 1];
    return command;
}

const char *skip_spaces(const char *text)
{
    while (*text == ' ' || *text == '\t')
        ++text;
    return text;
}

static bool name_char(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '-' || c == '_' || c == '$';
}

bool parse_name(const char **text, struct file_name *name)
{
    const char *p = skip_spaces(*text);
    name->drive = default_drive;
    if (p[0] && p[1] == ':') {
        if (*p < 'A' || *p >= 'A' + CPM_ARM_DRIVE_COUNT)
            return false;
        name->drive = *p - 'A' + 1;
        p += 2;
    }

    unsigned count = 0;
    while (name_char(*p) && count < sizeof name->stem)
        name->stem[count++] = *p++;
    if (!count || name_char(*p))
        return false;
    while (count < sizeof name->stem)
        name->stem[count++] = ' ';

    count = 0;
    if (*p == '.') {
        ++p;
        while (name_char(*p) && count < sizeof name->ext)
            name->ext[count++] = *p++;
        if (!count || name_char(*p))
            return false;
    }
    while (count < sizeof name->ext)
        name->ext[count++] = ' ';
    *text = skip_spaces(p);
    return true;
}

unsigned char get_key(void) { return bdos(6, 0xff); }
bool key_pending(void) { return bdos(6, 0xfe) != 0; }
void put_char(unsigned char c) { bdos(6, c); }

void say(const char *text)
{
    while (*text)
        put_char(*text++);
}

void report(const char *utility, const char *error)
{
    say(utility);
    say(": ");
    say(error);
    say("\r\n");
}

unsigned file_call(unsigned short function, struct fcb *file)
{
    return bdos(function, (uintptr_t)file);
}

unsigned transfer(unsigned short function, struct fcb *file, unsigned char record[RECORD_SIZE])
{
    bdos(26, (uintptr_t)record);
    return file_call(function, file);
}

bool file_exists(const struct file_name *name)
{
    struct fcb file = {.name = *name};
    file.fields[0] = '?';  /* Search every extent of this exact name. */
    bdos(26, (uintptr_t)directory);
    return file_call(FILE_SEARCH, &file) <= 3;
}

unsigned file_records(const struct file_name *name)
{
    struct fcb file = {.name = *name};
    file_call(FILE_SIZE, &file);
    return file.random[0] | (unsigned)file.random[1] << 8 | (unsigned)file.random[2] << 16;
}

unsigned bios_call(unsigned short function, uint32_t p1, uint32_t p2)
{
    struct __attribute__((packed)) {
        uint16_t function;
        uint32_t p1, p2;
    } block = {function, p1, p2};
    return bdos(50, (uintptr_t)&block);
}

enum file_result file_drive_status(const struct file_name *name, bool writing)
{
    unsigned drive = name->drive - 1;
    if (drive >= CPM_ARM_DRIVE_COUNT) return FILE_UNAVAILABLE;
    unsigned status = bios_call(CPM_ARM_BIOS_DRIVE_STATUS, drive, 0);
    if (status != CPM_ARM_DRIVE_WRITABLE && status != CPM_ARM_DRIVE_READ_ONLY)
        return FILE_UNAVAILABLE;
    if (writing && (status == CPM_ARM_DRIVE_READ_ONLY || (bdos(29, 0) & (1u << drive))))
        return FILE_READ_ONLY;
    return FILE_OK;
}

const char *drive_error(const struct file_name *name, bool writing)
{
    enum file_result status = file_drive_status(name, writing);
    if (status == FILE_UNAVAILABLE) return "drive unavailable";
    if (status == FILE_READ_ONLY) return "destination drive is read-only";
    return NULL;
}

const char *media_sync(void)
{
    return bios_call(21, 0, 0) ? "media sync failed" : NULL;
}

void reset_drives(unsigned mask)
{
    bdos(37, mask);
}

bool read_command(char *text, size_t capacity)
{
    size_t used = 0;
    size_t excess = 0;
    for (;;) {
        unsigned char c = get_key();
        if (c == 3)
            return false;
        if (c == '\r') {
            text[excess ? 0 : used] = 0;
            say("\r\n");
            return true;
        }
        if (c == '\b' && (used || excess)) {
            if (excess)
                --excess;
            else
                --used;
            say("\b \b");
        } else if (c >= ' ' && c <= '~') {
            put_char(c);
            if (used + 1 < capacity)
                text[used++] = c >= 'a' && c <= 'z' ? c - ('a' - 'A') : c;
            else
                ++excess;
        }
    }
}

void print_hex(uint32_t value, unsigned digits)
{
    while (digits) {
        --digits;
        put_char("0123456789ABCDEF"[(value >> (4 * digits)) & 15]);
    }
}

void dump_line(uint32_t address, const unsigned char *bytes, size_t count)
{
    print_hex(address, 8);
    say(": ");
    for (size_t i = 0; i < 16; ++i) {
        if (i < count) {
            print_hex(bytes[i], 2);
            put_char(' ');
        } else {
            say("   ");
        }
    }
    put_char('|');
    for (size_t i = 0; i < count; ++i) {
        unsigned char c = bytes[i];
        put_char(c >= ' ' && c <= '~' ? c : '.');
    }
    say("|\r\n");
}

bool rename_file(const struct file_name *from, const struct file_name *to)
{
    struct fcb request = {.name = *from};
    const unsigned char *new_name = (const unsigned char *)to;
    /* BDOS 23 takes the new 12-byte name at FCB offset 16. */
    for (size_t i = 0; i < sizeof *to; ++i)
        request.fields[4 + i] = new_name[i];
    return file_call(FILE_RENAME, &request) <= 3;
}

enum file_result stage_file_status(const struct file_name *target, struct fcb *stage)
{
    *stage = (struct fcb){.name = *target};
    if (target->ext[0] == '$' && target->ext[1] == '$' && target->ext[2] == '$')
        return FILE_RESERVED;
    for (size_t i = 0; i < sizeof stage->name.ext; ++i)
        stage->name.ext[i] = '$';
    if (file_exists(&stage->name))
        return FILE_TEMP_EXISTS;
    return file_call(FILE_MAKE, stage) <= 3 ? FILE_OK : FILE_DIRECTORY_FULL;
}

const char *stage_file(const struct file_name *target, struct fcb *stage)
{
    enum file_result status = stage_file_status(target, stage);
    if (status == FILE_RESERVED) return "the .$$$ extension is reserved for temporary files";
    if (status == FILE_TEMP_EXISTS) return "temporary file already exists";
    if (status == FILE_DIRECTORY_FULL) return "destination directory is full";
    return NULL;
}

const char *write_error(unsigned status)
{
    if (!status)
        return NULL;
    return status == 2 ? "destination disk is full" : "cannot extend destination file";
}

const char *finish_file(struct fcb *stage, const struct file_name *target,
                        const struct file_name *backup, const char *error)
{
    struct fcb cleanup = {.name = stage->name};
    if (file_call(FILE_CLOSE, stage) > 3 && !error)
        error = "cannot close temporary file";
    if (!error)
        error = media_sync();

    bool backed_up = false;
    if (!error && backup) {
        backed_up = rename_file(target, backup);
        if (!backed_up)
            error = "cannot rename original to .BAK";
    }
    if (!error && rename_file(&cleanup.name, target))
        return media_sync();

    if (backed_up && !rename_file(backup, target))
        error = "cannot restore original name; original is in .BAK";
    if (file_call(FILE_DELETE, &cleanup) > 3)
        say("Temporary file cleanup failed.\r\n");
    if (media_sync())
        say("Media sync failed during cleanup.\r\n");
    return error ? error : "cannot rename temporary file";
}

/* GCC can lower structure copies in freestanding C to these routines. */
void *memcpy(void *destination, const void *source, size_t count)
{
    unsigned char *out = destination;
    const unsigned char *in = source;
    while (count--)
        *out++ = *in++;
    return destination;
}

void *memset(void *destination, int value, size_t count)
{
    unsigned char *out = destination;
    while (count--)
        *out++ = value;
    return destination;
}
