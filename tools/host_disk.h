// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_HOST_DISK_H
#define CPM_HOST_DISK_H

#include "../bios/record_disk.h"

typedef struct {
    int root;
    int files[CPM_DRIVE_COUNT];
} cpm_host_files;

/* Mount a directory staged with CPM.INI and DISKS. Symlinks are rejected. */
cpm_disk_result cpm_host_mount(cpm_disk_set *, cpm_host_files *, const char *, int);
cpm_disk_result cpm_host_unmount(cpm_disk_set *, cpm_host_files *);

#endif
