// SPDX-License-Identifier: GPL-3.0-or-later
#define _POSIX_C_SOURCE 200809L
#include "../tools/host_disk.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void native_record(const char *path, unsigned index, unsigned char *data)
{
    FILE *file = fopen(path, "rb");
    assert(file);
    assert(fseek(file, (long)index * CPM_DISK_RECORD_BYTES, SEEK_SET) == 0);
    assert(fread(data, 1, CPM_DISK_RECORD_BYTES, file) == CPM_DISK_RECORD_BYTES);
    assert(fclose(file) == 0);
}

static void expect_record(cpm_disk_set *set, unsigned index, const unsigned char *wanted)
{
    unsigned char actual[CPM_DISK_RECORD_BYTES];
    assert(cpm_disk_read(set, 0, index / CPM_DISK_SPT, index % CPM_DISK_SPT, actual) ==
           CPM_DISK_OK);
    assert(!memcmp(actual, wanted, sizeof actual));
}

static void write_ini(const char *text)
{
    FILE *file = fopen("CPM.INI", "wb");
    assert(file);
    assert(fputs(text, file) != EOF);
    assert(fclose(file) == 0);
}

int main(int argc, char **argv)
{
    assert(argc == 2 && chdir(argv[1]) == 0);
    cpm_disk_set set = {0};
    cpm_host_files files;
    const char *system = "DISKS/SYSTEM.DSK";
    const unsigned last = CPM_DISK_TRACKS * CPM_DISK_SPT - 1;
    const unsigned targets[] = {0, CPM_DISK_SPT - 1, CPM_DISK_SPT, last};
    const unsigned neighbors[] = {1, CPM_DISK_SPT - 2, CPM_DISK_SPT + 1, last - 1};
    unsigned char original[4][CPM_DISK_RECORD_BYTES];
    unsigned char changed[4][CPM_DISK_RECORD_BYTES];

    assert(cpm_host_mount(&set, &files, ".", 0) == CPM_DISK_OK);
    for (unsigned drive = 1; drive < CPM_DRIVE_COUNT; ++drive)
        assert(cpm_disk_read(&set, drive, 0, 0, original[0]) == CPM_DISK_MISSING);
    for (unsigned i = 0; i < 4; ++i) {
        unsigned index = targets[i];
        native_record(system, index, changed[i]);
        expect_record(&set, index, changed[i]);
        native_record(system, neighbors[i], original[i]);
        memset(changed[i], (int)(0x51 + i), sizeof changed[i]);
        assert(cpm_disk_write(&set, 0, index / CPM_DISK_SPT, index % CPM_DISK_SPT,
                              changed[i]) == CPM_DISK_OK);
    }
    assert(cpm_disk_write(&set, 0, CPM_DISK_TRACKS, 0, changed[0]) == CPM_DISK_RANGE);
    assert(cpm_disk_write(&set, 0, 0, CPM_DISK_SPT, changed[0]) == CPM_DISK_RANGE);
    assert(cpm_disk_read(&set, CPM_DRIVE_COUNT, 0, 0, changed[0]) == CPM_DISK_RANGE);
    assert(cpm_disk_flush(&set, 0) == CPM_DISK_OK);
    assert(cpm_host_unmount(&set, &files) == CPM_DISK_OK);

    assert(cpm_host_mount(&set, &files, ".", 1) == CPM_DISK_OK);
    assert(cpm_disk_write(&set, 0, 0, 0, original[0]) == CPM_DISK_READ_ONLY);
    for (unsigned i = 0; i < 4; ++i) {
        expect_record(&set, targets[i], changed[i]);
        expect_record(&set, neighbors[i], original[i]);
    }
    assert(cpm_host_unmount(&set, &files) == CPM_DISK_OK);

    FILE *short_image = fopen("DISKS/APPS.DSK", "wb");
    assert(short_image && fputc(0, short_image) == 0 && fclose(short_image) == 0);
    assert(chmod(system, 0444) == 0);
    assert(cpm_host_mount(&set, &files, ".", 0) == CPM_DISK_OK);
    assert(cpm_disk_write(&set, 0, 0, 0, original[0]) == CPM_DISK_READ_ONLY);
    expect_record(&set, 0, changed[0]);
    assert(cpm_disk_read(&set, 1, 0, 0, original[0]) == CPM_DISK_SIZE);
    assert(cpm_host_unmount(&set, &files) == CPM_DISK_OK);
    assert(chmod(system, 0644) == 0);

    write_ini("[drives]\nA=/DISKS/SYSTEM.DSK\nB=/disks/system.dsk\n");
    assert(cpm_host_mount(&set, &files, ".", 0) == CPM_DISK_CONFIG);
    write_ini("[drives]\nA=/DISKS/../OTHER.DSK\n");
    assert(cpm_host_mount(&set, &files, ".", 0) == CPM_DISK_CONFIG);
    write_ini("# card root\r\n[drives]\r\n a = /DISKS/SYSTEM.DSK\r\n");
    assert(cpm_host_mount(&set, &files, ".", 0) == CPM_DISK_OK);
    assert(truncate(system, CPM_DISK_IMAGE_BYTES - 1) == 0);
    assert(cpm_disk_read(&set, 0, last / CPM_DISK_SPT, last % CPM_DISK_SPT, original[0]) ==
           CPM_DISK_SIZE);
    assert(cpm_disk_write(&set, 0, last / CPM_DISK_SPT, last % CPM_DISK_SPT, original[0]) ==
           CPM_DISK_SIZE);
    assert(cpm_host_unmount(&set, &files) == CPM_DISK_OK);
    assert(cpm_host_mount(&set, &files, ".", 0) == CPM_DISK_SIZE);

    assert(unlink(system) == 0);
    write_ini("[drives]\nA=/DISKS/SYSTEM.DSK\nB=/DISKS/APPS.DSK\n");
    assert(cpm_host_mount(&set, &files, ".", 0) == CPM_DISK_MISSING);
    assert(set.open_mask == 0 && set.status[0] == CPM_DISK_MISSING);
    puts("PASS host record I/O, protection and drive map");
}
