// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_RECORD_DISK_H
#define CPM_RECORD_DISK_H

#include <stddef.h>
#include <stdint.h>
#include "../cpm/arm_abi.h"
#include "disk_geometry.h"
#include "terminal.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { CPM_DRIVE_COUNT = CPM_ARM_DRIVE_COUNT, CPM_DISK_PATH_MAX = 96, CPM_INI_MAX = 1024 };

typedef enum {
    CPM_DISK_OK = 0,
    CPM_DISK_MISSING,
    CPM_DISK_CONFIG,
    CPM_DISK_SIZE,
    CPM_DISK_RANGE,
    CPM_DISK_READ_ONLY,
    CPM_DISK_IO
} cpm_disk_result;

/* Open existing, never create. A successful open must report actual size and
   write protection. Use CPM_DISK_SIZE for a short transfer on truncated media.
   Close releases the slot. Call flush explicitly before claiming persistence. */
typedef struct {
    cpm_disk_result (*open)(void *, unsigned, const char *, int, uint64_t *, int *);
    cpm_disk_result (*close)(void *, unsigned);
    cpm_disk_result (*read)(void *, unsigned, uint32_t, void *);
    cpm_disk_result (*write)(void *, unsigned, uint32_t, const void *);
    cpm_disk_result (*flush)(void *, unsigned);
} cpm_disk_backend;

typedef struct {
    const cpm_disk_backend *backend;
    void *context;
    cpm_disk_result status[CPM_DRIVE_COUNT];
    unsigned open_mask;
    unsigned read_only_mask;
} cpm_disk_set;

/* Use a zero-initialized set. Close it before reopening. An open failure for A
   leaves all drives closed. Optional drive failures are visible in status[]. */
cpm_disk_result cpm_disks_open(cpm_disk_set *, const cpm_disk_backend *, void *,
                              const char *ini, size_t length, int read_only);
cpm_disk_result cpm_disks_open_config(cpm_disk_set *, const cpm_disk_backend *, void *,
                                     const char *, size_t, int, cpm_terminal_config *);
cpm_disk_result cpm_disks_close(cpm_disk_set *);
cpm_disk_result cpm_disk_read(cpm_disk_set *, unsigned drive, unsigned track,
                             unsigned record, void *buffer);
cpm_disk_result cpm_disk_write(cpm_disk_set *, unsigned drive, unsigned track,
                              unsigned record, const void *buffer);
cpm_disk_result cpm_disk_flush(cpm_disk_set *, unsigned drive);
const char *cpm_disk_result_text(cpm_disk_result);

/* Coordinates are zero-based. All record buffers contain CPM_DISK_RECORD_BYTES.
   Serialize callers and give each mounted image a single owner. */
#ifdef __cplusplus
}
#endif
#endif
