// SPDX-License-Identifier: GPL-3.0-or-later
#include "record_disk.h"
#include <string.h>

static int space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r';
}

static char upper(char ch)
{
    return ch >= 'a' && ch <= 'z' ? (char)(ch - 'a' + 'A') : ch;
}

static int path_char(char ch)
{
    ch = upper(ch);
    return (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
        ch == '_' || ch == '-' || ch == '.';
}

static int valid_path(const char *path, size_t length)
{
    if (length < 2 || length >= CPM_DISK_PATH_MAX || *path != '/')
        return 0;
    size_t start = 1;
    for (size_t i = 1; i <= length; ++i) {
        if (i < length && path[i] != '/') {
            if (!path_char(path[i]))
                return 0;
        } else {
            /* Reject empty components, dot traversal and FAT trailing-dot aliases. */
            if (i == start || path[i - 1] == '.')
                return 0;
            start = i + 1;
        }
    }
    return 1;
}

static int same_path(const char *a, const char *b)
{
    while (*a && upper(*a) == upper(*b)) {
        ++a;
        ++b;
    }
    return !*a && !*b;
}

static cpm_disk_result parse_ini(const char *ini, size_t size,
                                 char paths[CPM_DRIVE_COUNT][CPM_DISK_PATH_MAX],
                                 cpm_terminal_config *console)
{
    cpm_terminal_defaults(console);
    if (!ini || size > CPM_INI_MAX)
        return CPM_DISK_CONFIG;
    const char *cursor = ini;
    const char *limit = ini + size;
    enum { NONE, DRIVES, CONSOLE, OPTIONAL } section = NONE;
    int seen_drives = 0;
    unsigned seen_console = 0;
    while (cursor < limit) {
        const char *start = cursor;
        int nul = 0;
        while (cursor < limit && *cursor != '\n') {
            nul |= !*cursor;
            ++cursor;
        }
        const char *end = cursor;
        if (cursor < limit)
            ++cursor;
        while (start < end && space(*start))
            ++start;
        while (end > start && space(end[-1]))
            --end;
        if (nul) {
            if (section == OPTIONAL) continue;
            if (section != CONSOLE) return CPM_DISK_CONFIG;
            console->warnings |= TERM_CFG_UNKNOWN;
            continue;
        }
        if (start == end || *start == '#' || *start == ';')
            continue;

        size_t length = (size_t)(end - start);
        if (length == sizeof("[console]") - 1 && !memcmp(start, "[console]", length)) {
            section = CONSOLE;
            continue;
        }
        if (length == sizeof("[drives]") - 1 && !memcmp(start, "[drives]", length)) {
            if (seen_drives) return CPM_DISK_CONFIG;
            seen_drives = 1;
            section = DRIVES;
            continue;
        }
        if ((length == 9 && !memcmp(start, "[network]", 9)) ||
            (length == 5 && !memcmp(start, "[aux]", 5))) {
            section = OPTIONAL;
            continue;
        }
        if (section == OPTIONAL) continue;
        if (section == CONSOLE) {
            cpm_terminal_config_line(console, start, end, &seen_console);
            continue;
        }
        if (section != DRIVES) return CPM_DISK_CONFIG;

        int drive = upper(*start++) - 'A';
        while (start < end && space(*start))
            ++start;
        if (drive < 0 || drive >= CPM_DRIVE_COUNT || paths[drive][0] ||
            start == end || *start++ != '=')
            return CPM_DISK_CONFIG;
        while (start < end && space(*start))
            ++start;
        length = (size_t)(end - start);
        if (!valid_path(start, length))
            return CPM_DISK_CONFIG;
        memcpy(paths[drive], start, length);
        for (unsigned other = 0; other < CPM_DRIVE_COUNT; ++other) {
            if ((unsigned)drive != other && same_path(paths[drive], paths[other]))
                return CPM_DISK_CONFIG;
        }
    }
    return seen_drives ? CPM_DISK_OK : CPM_DISK_CONFIG;
}

cpm_disk_result cpm_disks_open_config(cpm_disk_set *set, const cpm_disk_backend *backend,
                                     void *context, const char *ini, size_t length, int read_only,
                                     cpm_terminal_config *console)
{
    if (set->open_mask)
        return CPM_DISK_CONFIG;
    set->backend = backend;
    set->context = context;
    set->read_only_mask = 0;
    char paths[CPM_DRIVE_COUNT][CPM_DISK_PATH_MAX] = {{0}};
    cpm_disk_result config = parse_ini(ini, length, paths, console);
    for (unsigned drive = 0; drive < CPM_DRIVE_COUNT; ++drive)
        set->status[drive] = config == CPM_DISK_OK ? CPM_DISK_MISSING : config;
    if (config != CPM_DISK_OK)
        return config;

    for (unsigned drive = 0; drive < CPM_DRIVE_COUNT; ++drive) {
        if (paths[drive][0]) {
            uint64_t size;
            int protected;
            cpm_disk_result result = backend->open(context, drive, paths[drive], read_only,
                                                   &size, &protected);
            if (result == CPM_DISK_OK && size != CPM_DISK_IMAGE_BYTES) {
                backend->close(context, drive);
                result = CPM_DISK_SIZE;
            }
            set->status[drive] = result;
            if (result == CPM_DISK_OK) {
                set->open_mask |= 1u << drive;
                if (protected || read_only)
                    set->read_only_mask |= 1u << drive;
            }
        }
        if (drive == 0 && set->status[0] != CPM_DISK_OK)
            return set->status[0];
    }
    return CPM_DISK_OK;
}

cpm_disk_result cpm_disks_open(cpm_disk_set *set, const cpm_disk_backend *backend,
                              void *context, const char *ini, size_t length, int read_only)
{
    cpm_terminal_config ignored;
    return cpm_disks_open_config(set, backend, context, ini, length, read_only, &ignored);
}

cpm_disk_result cpm_disks_close(cpm_disk_set *set)
{
    cpm_disk_result result = CPM_DISK_OK;
    for (unsigned drive = 0; drive < CPM_DRIVE_COUNT; ++drive) {
        if (set->open_mask & (1u << drive)) {
            cpm_disk_result closed = set->backend->close(set->context, drive);
            if (result == CPM_DISK_OK)
                result = closed;
        }
        set->status[drive] = CPM_DISK_MISSING;
    }
    set->open_mask = 0;
    set->read_only_mask = 0;
    return result;
}

static cpm_disk_result drive_status(const cpm_disk_set *set, unsigned drive)
{
    if (drive >= CPM_DRIVE_COUNT)
        return CPM_DISK_RANGE;
    if (!(set->open_mask & (1u << drive)))
        return set->status[drive] == CPM_DISK_OK ? CPM_DISK_MISSING : set->status[drive];
    return CPM_DISK_OK;
}

static cpm_disk_result record_offset(const cpm_disk_set *set, unsigned drive, unsigned track,
                                      unsigned record, uint32_t *offset)
{
    if (track >= CPM_DISK_TRACKS || record >= CPM_DISK_SPT)
        return CPM_DISK_RANGE;
    *offset = (uint32_t)(track * CPM_DISK_SPT + record) * CPM_DISK_RECORD_BYTES;
    return drive_status(set, drive);
}

cpm_disk_result cpm_disk_read(cpm_disk_set *set, unsigned drive, unsigned track,
                             unsigned record, void *buffer)
{
    uint32_t offset;
    cpm_disk_result result = record_offset(set, drive, track, record, &offset);
    return result == CPM_DISK_OK ? set->backend->read(set->context, drive, offset, buffer) : result;
}

cpm_disk_result cpm_disk_write(cpm_disk_set *set, unsigned drive, unsigned track,
                              unsigned record, const void *buffer)
{
    uint32_t offset;
    cpm_disk_result result = record_offset(set, drive, track, record, &offset);
    if (result != CPM_DISK_OK)
        return result;
    if (set->read_only_mask & (1u << drive))
        return CPM_DISK_READ_ONLY;
    return set->backend->write(set->context, drive, offset, buffer);
}

cpm_disk_result cpm_disk_flush(cpm_disk_set *set, unsigned drive)
{
    cpm_disk_result result = drive_status(set, drive);
    if (result != CPM_DISK_OK || (set->read_only_mask & (1u << drive)))
        return result;
    return set->backend->flush(set->context, drive);
}

const char *cpm_disk_result_text(cpm_disk_result result)
{
    switch (result) {
    case CPM_DISK_OK: return "ok";
    case CPM_DISK_MISSING: return "missing";
    case CPM_DISK_CONFIG: return "invalid CPM.INI";
    case CPM_DISK_SIZE: return "wrong image size";
    case CPM_DISK_RANGE: return "out of range";
    case CPM_DISK_READ_ONLY: return "read-only";
    case CPM_DISK_IO: return "I/O error";
    }
    return "unknown error";
}
