/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cpm.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../apps/arm/utility.h"
#include "disk_geometry.h"
#include "runtime.h"

enum { SLOT_COUNT = CPM_CONSOLE_STREAMS + CPM_FILE_SLOTS, FILE_RANDOM_READ = 33, FILE_RANDOM_WRITE = 34 };
typedef char record_size_check[
    (unsigned)RECORD_SIZE == CPM_DISK_RECORD_BYTES && (unsigned)CPM_RECORD_BYTES == CPM_DISK_RECORD_BYTES ? 1 : -1];
struct cpm_file {
    struct fcb fcb;
    struct file_name target, backup;
    uint32_t length, pos, cached;
    unsigned char bytes[RECORD_SIZE];
    bool used, writing, binary, console, dirty, valid, eof, replacing;
    int pushed, error;
};

static FILE slots[SLOT_COUNT] = {
    {.used = true, .console = true, .pushed = EOF},
    {.used = true, .console = true, .writing = true, .pushed = EOF},
    {.used = true, .console = true, .writing = true, .pushed = EOF}
};
FILE *stdin = slots, *stdout = slots + 1, *stderr = slots + 2;

/* BDOS 10 returns a counted line after echo and editing. Reserve an extra
   byte for the newline exposed by stdio. */
static struct {
    unsigned char capacity, length, text[256];
} console_line;
static unsigned console_next, console_end;

static bool name_for(const char *path, struct file_name *f)
{
    char name[16];
    unsigned i = 0;
    if (!path) return false;
    for (; i + 1 < sizeof name && path[i]; ++i) {
        char c = path[i];
        name[i] = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
    }
    if (path[i] || !i) return false;
    name[i] = 0;
    const char *text = name;
    return parse_name(&text, f) && !*text;
}

static int failed(FILE *f, int code)
{
    if (f) f->error = code;
    errno = code;
    return EOF;
}

static int file_errno(enum file_result result)
{
    switch (result) {
    case FILE_OK: return 0;
    case FILE_UNAVAILABLE: return ENODEV;
    case FILE_READ_ONLY: return EROFS;
    case FILE_RESERVED: return EINVAL;
    case FILE_TEMP_EXISTS: return EEXIST;
    case FILE_DIRECTORY_FULL: return ENOSPC;
    }
    return EIO;
}

static unsigned random_transfer(FILE *f, unsigned operation, unsigned number)
{
    for (unsigned byte = 0; byte < 3; ++byte) f->fcb.random[byte] = number >> (8 * byte);
    return transfer(operation, &f->fcb, f->bytes);
}

static int store(FILE *f)
{
    if (!f->dirty) return 0;
    unsigned status = random_transfer(f, FILE_RANDOM_WRITE, f->cached);
    if (status) return failed(f, status == 2 || status == 5 ? ENOSPC : EIO);
    f->dirty = false;
    return 0;
}

static int cache(FILE *f, uint32_t record)
{
    if (f->valid && f->cached == record) return 0;
    if (store(f)) return EOF;
    if (record * RECORD_SIZE < f->length) {
        if (random_transfer(f, FILE_RANDOM_READ, record)) return failed(f, EIO);
    } else memset(f->bytes, TEXT_EOF, sizeof f->bytes);
    f->cached = record;
    f->valid = true;
    return 0;
}

FILE *fopen(const char *path, const char *mode)
{
    struct file_name target;
    if (!cpm_runtime_ready()) { errno = EIO; return NULL; }
    if (!mode || (strcmp(mode, "r") && strcmp(mode, "rb") &&
                          strcmp(mode, "w") && strcmp(mode, "wb")) || !name_for(path, &target)) {
        errno = EINVAL;
        return NULL;
    }
    FILE *f = NULL;
    for (unsigned i = CPM_CONSOLE_STREAMS; i < SLOT_COUNT; ++i)
        if (!slots[i].used) { f = &slots[i]; break; }
    if (!f) { errno = EMFILE; return NULL; }
    *f = (FILE){.target = target, .writing = *mode == 'w', .binary = mode[1] == 'b', .pushed = EOF};
    int error = file_errno(file_drive_status(&target, f->writing));
    if (error) { errno = error; return NULL; }
    f->fcb.name = target;
    if (!f->writing) {
        if (file_call(FILE_OPEN, &f->fcb) > 3) { errno = ENOENT; return NULL; }
        f->length = (uint32_t)file_records(&target) * RECORD_SIZE;
    } else {
        f->replacing = file_exists(&target);
        if (f->replacing) {
            struct fcb old = {.name = target};
            if (file_call(FILE_OPEN, &old) > 3) { errno = EIO; return NULL; }
            bool locked = old.name.ext[0] & 0x80;
            if (file_call(FILE_CLOSE, &old) > 3) { errno = EIO; return NULL; }
            if (locked) { errno = EACCES; return NULL; }
            f->backup = target;
            memcpy(f->backup.ext, "BAK", 3);
            if (file_exists(&f->backup)) { errno = EEXIST; return NULL; }
        }
        error = file_errno(stage_file_status(&target, &f->fcb));
        if (error) { errno = error; return NULL; }
    }
    f->used = true;
    return f;
}

int fclose(FILE *f)
{
    if (!f || !f->used || f->console) return failed(NULL, EBADF);
    int status = 0;
    if (f->writing) {
        if (!f->error) store(f);
        const char *error = finish_file(&f->fcb, &f->target, f->replacing ? &f->backup : NULL,
                                        f->error ? "write failed" : NULL);
        if (error) status = failed(f, f->error ? f->error : EIO);
        else if (f->replacing) {
            struct fcb backup = {.name = f->backup};
            if (file_call(FILE_DELETE, &backup) > 3 || cpm_sync()) status = failed(f, EIO);
        }
    } else if (file_call(FILE_CLOSE, &f->fcb) > 3) status = failed(f, EIO);
    f->used = false;
    return status;
}

int cpm_discard_output(FILE *f)
{
    if (!f || !f->used || f->console || !f->writing) return failed(NULL, EBADF);
    struct fcb cleanup = {.name = f->fcb.name};
    unsigned closed = file_call(FILE_CLOSE, &f->fcb);
    unsigned removed = file_call(FILE_DELETE, &cleanup);
    f->used = false;
    int synced = cpm_sync();
    return closed > 3 || removed > 3 || synced ? failed(f, EIO) : 0;
}

void cpm_close_streams(void)
{
    for (unsigned i = CPM_CONSOLE_STREAMS; i < SLOT_COUNT; ++i) if (slots[i].used) fclose(slots + i);
}

int fflush(FILE *f)
{
    int error = 0;
    if (!f) {
        for (unsigned i = CPM_CONSOLE_STREAMS; i < SLOT_COUNT; ++i)
            if (slots[i].used && slots[i].writing && store(slots + i) && !error) error = errno;
    } else if (!f->used) return failed(NULL, EBADF);
    else if (f->writing && !f->console && store(f)) error = errno;
    int synced = cpm_sync();
    if (error) return failed(NULL, error);
    return synced;
}

static int get_byte(FILE *f)
{
    if (f->pos >= f->length) return EOF;
    if (cache(f, f->pos / RECORD_SIZE)) return EOF;
    return f->bytes[f->pos++ % RECORD_SIZE];
}

int fgetc(FILE *f)
{
    if (!f || !f->used || f->writing) return failed(NULL, EBADF);
    if (f->pushed >= 0) {
        int c = f->pushed;
        f->pushed = EOF;
        return c;
    }
    if (f->console) {
        if (!cpm_runtime_ready()) return failed(f, EIO);
        if (console_next < console_end) return console_line.text[console_next++];
        int c = get_key();
        return c == '\r' ? '\n' : c;
    }
    if (f->eof) return EOF;
    int c = get_byte(f);
    if (c == EOF || (!f->binary && c == TEXT_EOF)) {
        if (!f->error) f->eof = true;
        return EOF;
    }
    if (!f->binary && c == '\r') {
        if (f->pos < f->length) {
            int next = get_byte(f);
            if (next == EOF) {
                --f->pos;
                return EOF;
            }
            if (next != '\n') --f->pos;
        }
        c = '\n';
    }
    return c;
}

int cpm_scan_getc(FILE *f)
{
    if (f != slots || f->pushed >= 0 || console_next < console_end)
        return fgetc(f);
    if (!cpm_runtime_ready()) return failed(f, EIO);
    console_line.capacity = sizeof console_line.text - 1;
    cpm_bdos(10, (uintptr_t)&console_line);
    if (console_line.length == console_line.capacity) put_char('\r');
    put_char('\n');
    console_line.text[console_line.length] = '\n';
    console_next = 0;
    console_end = (unsigned)console_line.length + 1;
    return fgetc(f);
}

static int put_byte(FILE *f, unsigned char c)
{
    if (f->console) {
        if (!cpm_runtime_ready()) return failed(f, EIO);
        put_char(c);
        return c;
    }
    if (f->error) return failed(NULL, f->error);
    if (f->pos >= CPM_DISK_IMAGE_BYTES) return failed(f, ENOSPC);
    if (cache(f, f->pos / RECORD_SIZE)) return EOF;
    f->bytes[f->pos++ % RECORD_SIZE] = c;
    if (f->pos > f->length) f->length = f->pos;
    f->dirty = true;
    return c;
}

int fputc(int c, FILE *f)
{
    if (!f || !f->used || !f->writing) return failed(NULL, EBADF);
    unsigned char byte = (unsigned char)c;
    if (!f->binary && byte == '\n' && put_byte(f, '\r') == EOF) return EOF;
    return put_byte(f, byte);
}

int ungetc(int c, FILE *f)
{
    if (!f || !f->used || f->writing || c == EOF || f->pushed != EOF) return EOF;
    f->eof = false;
    return f->pushed = (unsigned char)c;
}

int getc(FILE *f) { return fgetc(f); }
int putc(int c, FILE *f) { return fputc(c, f); }
int getchar(void) { return fgetc(stdin); }
int putchar(int c) { return fputc(c, stdout); }
int puts(const char *s) { return fputs(s, stdout) == EOF ? EOF : putchar('\n'); }

int fputs(const char *s, FILE *f)
{
    while (*s) if (fputc((unsigned char)*s++, f) == EOF) return EOF;
    return 0;
}

char *fgets(char *s, int n, FILE *f)
{
    if (!s || n <= 0) return NULL;
    int len = 0;
    while (len + 1 < n) {
        int c = fgetc(f);
        if (c == EOF) {
            if (!len || ferror(f)) return NULL;
            break;
        }
        s[len++] = c;
        if (c == '\n') break;
    }
    s[len] = 0;
    return s;
}

size_t fread(void *data, size_t size, size_t count, FILE *f)
{
    if (!size || !count) return 0;
    if (!data || count > SIZE_MAX / size) {
        errno = data ? ERANGE : EINVAL;
        return 0;
    }
    unsigned char *dst = data;
    size_t total = size * count;
    size_t n = 0;
    for (; n < total; ++n) {
        int c = fgetc(f);
        if (c == EOF) break;
        dst[n] = c;
    }
    return n / size;
}

size_t fwrite(const void *data, size_t size, size_t count, FILE *f)
{
    if (!size || !count) return 0;
    if (!data || count > SIZE_MAX / size) {
        errno = data ? ERANGE : EINVAL;
        return 0;
    }
    if (!f || !f->used || !f->writing) {
        errno = EBADF;
        return 0;
    }
    const unsigned char *src = data;
    size_t total = size * count;
    size_t n = 0;
    for (; n < total; ++n)
        if (fputc(src[n], f) == EOF) break;
    return n / size;
}

int fseek(FILE *f, long offset, int origin)
{
    if (!f || !f->used) return failed(NULL, EBADF);
    if (f->console || origin < SEEK_SET || origin > SEEK_END)
        return failed(NULL, EINVAL);
    int64_t start = origin == SEEK_CUR ? f->pos : origin == SEEK_END ? f->length : 0;
    int64_t position = start + offset;
    if (position < 0 || position > f->length) return failed(NULL, EINVAL);
    f->pos = position;
    f->pushed = EOF;
    f->eof = false;
    return 0;
}

long ftell(FILE *f)
{
    if (!f || !f->used) return failed(NULL, EBADF);
    if (f->console) return failed(NULL, EINVAL);
    return f->pos;
}
void rewind(FILE *f) { fseek(f, 0, SEEK_SET); clearerr(f); }
int feof(FILE *f) { return f && f->eof; }
int ferror(FILE *f) { return f && f->error; }
void clearerr(FILE *f) { if (f) { f->eof = false; f->error = 0; } }

int remove(const char *path)
{
    struct fcb f;
    if (!cpm_runtime_ready()) return failed(NULL, EIO);
    if (!name_for(path, &f.name)) return failed(NULL, EINVAL);
    int error = file_errno(file_drive_status(&f.name, true));
    if (error) return failed(NULL, error);
    if (file_call(FILE_DELETE, &f) > 3) return failed(NULL, ENOENT);
    return cpm_sync();
}

int rename(const char *from, const char *to)
{
    struct file_name source, target;
    if (!cpm_runtime_ready()) return failed(NULL, EIO);
    if (!name_for(from, &source) || !name_for(to, &target) || source.drive != target.drive)
        return failed(NULL, EINVAL);
    int error = file_errno(file_drive_status(&source, true));
    if (error) return failed(NULL, error);
    if (file_exists(&target)) return failed(NULL, EEXIST);
    if (!rename_file(&source, &target)) return failed(NULL, EIO);
    return cpm_sync();
}

/* Private descriptor bridge used by the compile-only upstream compiler. */
int cpm_open_input(const char *path)
{
    if (!path) return failed(NULL, EINVAL);
    size_t n = strlen(path);
    bool source = n >= 2 && path[n - 2] == '.' &&
                  (path[n - 1] == 'C' || path[n - 1] == 'c' ||
                   path[n - 1] == 'H' || path[n - 1] == 'h');
    FILE *f = fopen(path, source ? "r" : "rb");
    return f ? (int)(f - slots) : -1;
}

FILE *cpm_stream(unsigned handle)
{
    return handle < SLOT_COUNT && slots[handle].used ? slots + handle : NULL;
}
