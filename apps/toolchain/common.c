/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common.h"

size_t slen(const char *s)
{
    const char *p = s;
    while (*p) ++p;
    return (size_t)(p - s);
}

bool same(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

bool starts(const char *text, const char *prefix)
{
    while (*prefix && *text == *prefix) { ++text; ++prefix; }
    return !*prefix;
}

char upper(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - ('a' - 'A')) : c; }

bool numeric(const char **text, uint32_t *number)
{
    const char *p = skip_spaces(*text);
    unsigned base = 10;
    if (p[0] == '0' && upper(p[1]) == 'X') { base = 16; p += 2; }
    const char *start = p;
    uint32_t value = 0;
    for (;;) {
        char ch = upper(*p);
        unsigned n;
        if (ch >= '0' && ch <= '9') n = (unsigned)(ch - '0');
        else if (ch >= 'A' && ch <= 'F') n = (unsigned)(ch - 'A' + 10);
        else break;
        if (n >= base) break;
        if (value > (UINT32_MAX - n) / base) return false;
        value = value * base + n;
        ++p;
    }
    if (p == start) return false;
    *text = skip_spaces(p);
    *number = value;
    return true;
}

bool take(const char **text, char c)
{
    const char *p = skip_spaces(*text);
    if (*p != c) return false;
    *text = skip_spaces(p + 1);
    return true;
}

bool extension(const struct file_name *name, const char *ext)
{
    for (unsigned i = 0; i < 3; ++i) {
        char c = *ext ? *ext++ : ' ';
        if (name->ext[i] != c) return false;
    }
    return !*ext;
}

void set_extension(struct file_name *name, const char *ext)
{
    for (unsigned i = 0; i < 3; ++i)
        name->ext[i] = *ext ? *ext++ : ' ';
}

void file_text(const struct file_name *name, char text[13])
{
    unsigned n = 0;
    for (unsigned i = 0; i < 8 && name->stem[i] != ' '; ++i) text[n++] = name->stem[i];
    if (name->ext[0] != ' ') text[n++] = '.';
    for (unsigned i = 0; i < 3 && name->ext[i] != ' '; ++i) text[n++] = name->ext[i];
    text[n] = 0;
}

void decimal(uint32_t value)
{
    char digits[10];
    unsigned n = 0;
    do { digits[n++] = (char)('0' + value % 10); value /= 10; } while (value);
    while (n) put_char(digits[--n]);
}

const char *read_file(const struct file_name *name, uint8_t *buffer, uint32_t capacity,
                      struct bytes *file)
{
    const char *error = drive_error(name, false);
    if (error) return error;
    struct fcb input = {.name = *name};
    if (file_call(FILE_OPEN, &input) > 3) return "input file not found";
    unsigned count = file_records(name);
    if (count > capacity / RECORD_SIZE) error = "input exceeds working memory limit";
    for (unsigned i = 0; i < count && !error; ++i)
        if (transfer(FILE_READ, &input, buffer + i * RECORD_SIZE))
            error = "cannot read input record";
    if (file_call(FILE_CLOSE, &input) > 3 && !error) error = "cannot close input";
    if (!error) *file = (struct bytes){buffer, count * RECORD_SIZE};
    return error;
}

struct publication {
    struct file_name target, temporary, backup;
    struct bytes data;
    bool exists, staged, backed_up, published;
};

static const char *check_destination(struct publication *file, bool replace)
{
    const char *error = drive_error(&file->target, true);
    if (error) return error;
    if (file_exists(&file->temporary)) return "temporary file already exists";
    file->exists = file_exists(&file->target);
    if (!file->exists) return NULL;
    if (!replace) return "output file already exists";
    struct fcb original = {.name = file->target};
    if (file_call(FILE_OPEN, &original) > 3) return "cannot open existing output";
    bool read_only = original.name.ext[0] & 0x80;
    if (file_call(FILE_CLOSE, &original) > 3) return "cannot close existing output";
    if (read_only) return "output file is read-only";
    if (file_exists(&file->backup)) return "backup file already exists";
    return NULL;
}

static const char *save_stage(struct publication *file)
{
    struct fcb stage = {.name = file->temporary};
    if (file_call(FILE_MAKE, &stage) > 3) return "destination directory is full";
    file->staged = true;
    const char *error = NULL;
    uint8_t record[RECORD_SIZE];
    for (uint32_t at = 0; at < file->data.size && !error; at += RECORD_SIZE) {
        uint32_t length = file->data.size - at;
        if (length > RECORD_SIZE) length = RECORD_SIZE;
        memset(record, TEXT_EOF, sizeof record);
        memcpy(record, file->data.data + at, length);
        error = write_error(transfer(FILE_WRITE, &stage, record));
    }
    if (file_call(FILE_CLOSE, &stage) > 3 && !error) return "cannot close temporary file";
    return error;
}

static bool remove_file(struct file_name name)
{
    struct fcb f = {.name = name};
    return file_call(FILE_DELETE, &f) <= 3;
}

static const char *publish_files(struct publication *files, unsigned count, bool replace)
{
    const char *error = NULL;
    for (unsigned i = 0; i < count && !error; ++i) error = check_destination(&files[i], replace);
    if (error) return error;
    for (unsigned i = 0; i < count && !error; ++i) error = save_stage(&files[i]);
    if (!error) error = media_sync();
    for (unsigned i = 0; i < count && !error; ++i) {
        struct publication *f = &files[i];
        if (f->exists) {
            f->backed_up = rename_file(&f->target, &f->backup);
            if (!f->backed_up) { error = "cannot rename original to backup"; break; }
        }
        f->published = rename_file(&f->temporary, &f->target);
        if (!f->published) error = "cannot publish temporary file";
    }
    if (!error) error = media_sync();
    if (error) {
        bool restored = true;
        for (unsigned i = count; i; --i) {
            struct publication *f = &files[i - 1];
            if (f->published && !remove_file(f->target)) restored = false;
            if (f->backed_up && !rename_file(&f->backup, &f->target)) restored = false;
            if (f->staged && !f->published && !remove_file(f->temporary)) restored = false;
        }
        if (media_sync() || !restored) return "write failed and rollback could not be confirmed; check backups";
        return error;
    }
    bool cleaned = true;
    for (unsigned i = 0; i < count; ++i)
        if (files[i].backed_up && !remove_file(files[i].backup)) cleaned = false;
    if (media_sync() || !cleaned) return "output synced; backup cleanup could not be confirmed";
    return NULL;
}

static struct publication publication(struct file_name target, struct bytes data,
                                      const char *temporary, const char *backup)
{
    struct publication f = {.target = target, .temporary = target, .backup = target, .data = data};
    set_extension(&f.temporary, temporary);
    set_extension(&f.backup, backup);
    return f;
}

const char *write_file(const struct file_name *target, struct bytes data, bool replace)
{
    struct publication f = publication(*target, data, "$$$", "BAK");
    return publish_files(&f, 1, replace);
}

const char *write_link(const struct file_name *target, struct bytes executable, struct bytes listing)
{
    struct file_name map_name = *target;
    set_extension(&map_name, "MAP");
    struct publication files[] = {
        publication(map_name, listing, "M$$", "MBK"),
        publication(*target, executable, "$$$", "BAK")
    };
    return publish_files(files, 2, true);
}

bool range(uint32_t size, uint32_t start, uint32_t length)
{
    return start <= size && length <= size - start;
}

bool power_of_two(uint32_t n) { return n && !(n & (n - 1)); }

uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (unsigned)p[1] << 8); }
uint32_t get32(const uint8_t *p) { return get16(p) | (uint32_t)get16(p + 2) << 16; }
void put16(uint8_t *p, uint16_t n) { p[0] = (uint8_t)n; p[1] = (uint8_t)(n >> 8); }
void put32(uint8_t *p, uint32_t n) { put16(p, (uint16_t)n); put16(p + 2, (uint16_t)(n >> 16)); }

uint8_t *reserve(struct writer *w, uint32_t n)
{
    if (w->failed || !range(w->capacity, w->size, n)) {
        w->failed = true;
        return NULL;
    }
    uint8_t *result = w->data + w->size;
    w->size += n;
    memset(result, 0, n);
    return result;
}

void append(struct writer *w, const void *data, uint32_t n)
{
    uint8_t *p = reserve(w, n);
    if (p && n) memcpy(p, data, n);
}

void w8(struct writer *w, uint8_t n) { append(w, &n, 1); }
void w16(struct writer *w, uint16_t n) { uint8_t *p = reserve(w, 2); if (p) put16(p, n); }
void w32(struct writer *w, uint32_t n) { uint8_t *p = reserve(w, 4); if (p) put32(p, n); }

void align_writer(struct writer *w, uint32_t alignment)
{
    reserve(w, (-w->size) & (alignment - 1));
}

bool padding(struct bytes file, uint32_t end, uint8_t fill)
{
    if (end > file.size || file.size - end >= RECORD_SIZE ||
        (end != file.size && file.size % RECORD_SIZE))
        return false;
    for (; end < file.size; ++end)
        if (file.data[end] != fill) return false;
    return true;
}
