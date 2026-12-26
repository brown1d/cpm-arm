/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "archive.h"

enum { AR_HEADER = 60 };
static const char magic[] = "!<arch>\n";

static uint32_t big32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void put_big32(uint8_t *p, uint32_t v)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (24 - 8 * i));
}

static bool field_size(const uint8_t *p, uint32_t *size)
{
    uint32_t value = 0;
    unsigned i = 0;
    while (i < 10 && p[i] >= '0' && p[i] <= '9') {
        unsigned digit = p[i++] - '0';
        if (value > (UINT32_MAX - digit) / 10) return false;
        value = value * 10 + digit;
    }
    if (!i) return false;
    while (i < 10) if (p[i++] != ' ') return false;
    *size = value;
    return true;
}

int member_find(const struct member *members, unsigned count, const char *name)
{
    for (unsigned i = 0; i < count; ++i) {
        const char *a = name, *b = members[i].name;
        while (*a && upper(*a) == upper(*b)) { ++a; ++b; }
        if (upper(*a) == upper(*b)) return (int)i;
    }
    return -1;
}

static bool index_valid(struct bytes index, const uint32_t *offsets, unsigned members)
{
    if (index.size < 4) return false;
    uint32_t count = big32(index.data);
    if (count > (index.size - 4) / 4) return false;
    uint32_t name = 4 + count * 4;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t offset = big32(index.data + 4 + i * 4);
        unsigned m = 0;
        while (m < members && offsets[m] != offset) ++m;
        if (m == members || name == index.size || !index.data[name]) return false;
        while (name < index.size && index.data[name]) ++name;
        if (name == index.size) return false;
        ++name;
    }
    while (name < index.size) if (index.data[name++]) return false;
    return true;
}

const char *archive_open(struct bytes file, struct member *members, unsigned *count)
{
    *count = 0;
    if (file.size < sizeof magic - 1) return "invalid archive signature";
    for (unsigned i = 0; i < sizeof magic - 1; ++i)
        if (file.data[i] != magic[i]) return "invalid archive signature";
    uint32_t at = sizeof magic - 1;
    uint32_t offsets[AR_MEMBERS];
    struct bytes index = {0};
    while (at < file.size) {
        if ((file.data[at] == TEXT_EOF && padding(file, at, TEXT_EOF)) ||
            (!file.data[at] && padding(file, at, 0))) break;
        if (!range(file.size, at, AR_HEADER)) return "truncated archive header";
        const uint8_t *header = file.data + at;
        uint32_t size;
        if (header[58] != '`' || header[59] != '\n' || !field_size(header + 48, &size))
            return "invalid archive member header";
        uint32_t data = at + AR_HEADER;
        if (!range(file.size, data, size)) return "truncated archive member";
        uint32_t end = data + size;
        if (size & 1) {
            if (end == file.size || file.data[end++] != '\n') return "invalid archive alignment";
        }
        struct bytes object = {file.data + data, size};
        if (header[0] == '/' && header[1] == ' ') {
            if (index.data || *count) return "misplaced archive index";
            index = object;
        } else {
            unsigned n = 0;
            while (n < 16 && header[n] != '/' && header[n] != ' ') ++n;
            if (!n || n > 12 || header[1] == ':' || *count == AR_MEMBERS) return "unsupported archive member name or count";
            char name[13] = {0};
            memcpy(name, header, n);
            char canonical[13];
            for (unsigned j = 0; j <= n; ++j) canonical[j] = upper(name[j]);
            const char *tail = canonical;
            struct file_name f;
            if (slen(canonical) != n || !parse_name(&tail, &f) || *tail || !extension(&f, "O"))
                return "archive requires short .O member names";
            if (header[n] == '/') ++n;
            while (n < 16) if (header[n++] != ' ') return "invalid archive member name";
            if (member_find(members, *count, name) >= 0) return "duplicate archive member";
            unsigned slot = (*count)++;
            memcpy(members[slot].name, name, sizeof name);
            members[slot].object = object;
            offsets[slot] = at;
        }
        at = end;
    }
    if (index.data && !index_valid(index, offsets, *count)) return "invalid archive symbol index";
    return NULL;
}

static void header(struct writer *w, const char *name, uint32_t size)
{
    uint8_t *p = reserve(w, AR_HEADER);
    if (!p) return;
    memset(p, ' ', AR_HEADER);
    unsigned n = (unsigned)slen(name);
    memcpy(p, name, n);
    if (name[0] != '/') p[n] = '/';
    p[16] = p[28] = p[34] = '0';
    memcpy(p + 40, "644", 3);
    char digits[10];
    unsigned count = 0;
    do { digits[count++] = (char)('0' + size % 10); size /= 10; } while (size);
    for (unsigned i = 0; i < count; ++i) p[48 + i] = (uint8_t)digits[count - 1 - i];
    p[58] = '`';
    p[59] = '\n';
}

const char *archive_write(struct writer *w, const struct member *members, unsigned count)
{
    struct elf objects[AR_MEMBERS];
    uint32_t symbols = 0;
    uint32_t names = 0;
    for (unsigned m = 0; m < count; ++m) {
        const char *error = elf_open(members[m].object, &objects[m], false);
        if (error) return error;
        if (objects[m].file.size != members[m].object.size) return "invalid object member size";
        for (unsigned i = 1; i < objects[m].symbols; ++i) {
            struct elf_symbol sym = elf_symbol(&objects[m], i);
            const char *name = elf_symbol_name(&objects[m], sym);
            if (!name) return "invalid archive symbol";
            if (!elf_export(sym) || !*name) continue;
            uint32_t length = (uint32_t)slen(name) + 1;
            if (!range(w->capacity, names, length) || symbols == w->capacity / 4)
                return "archive index exceeds working memory";
            ++symbols;
            names += length;
        }
    }
    uint32_t index_bytes = 4 + symbols * 4 + names;
    if (index_bytes & 1) ++index_bytes;
    append(w, magic, sizeof magic - 1);
    header(w, "/", index_bytes);
    uint8_t *index = reserve(w, index_bytes);
    if (!index) return "archive index exceeds working memory";
    put_big32(index, symbols);
    uint32_t entry = 4;
    uint32_t string = 4 + symbols * 4;
    for (unsigned m = 0; m < count; ++m) {
        for (unsigned i = 1; i < objects[m].symbols; ++i) {
            struct elf_symbol sym = elf_symbol(&objects[m], i);
            const char *name = elf_symbol_name(&objects[m], sym);
            if (!elf_export(sym) || !*name) continue;
            uint32_t length = (uint32_t)slen(name) + 1;
            put_big32(index + entry, w->size);
            memcpy(index + string, name, length);
            entry += 4;
            string += length;
        }
        struct bytes object = members[m].object;
        header(w, members[m].name, object.size);
        append(w, object.data, object.size);
        if (object.size & 1) w8(w, '\n');
    }
    return w->failed ? "archive exceeds working memory" : NULL;
}
