// SPDX-License-Identifier: GPL-3.0-or-later
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "host_disk.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static cpm_disk_result file_error(void)
{
    return errno == ENOENT || errno == ENOTDIR ? CPM_DISK_MISSING : CPM_DISK_IO;
}

/* Common INI parsing has already rejected empty components and traversal. */
static int open_image(int root, const char *path, int flags)
{
    char name[CPM_DISK_PATH_MAX];
    strcpy(name, path + 1);
    char *component = name;
    int directory = root;
    char *slash;
    while ((slash = strchr(component, '/')) != NULL) {
        *slash = '\0';
        int next = openat(directory, component, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
        int error = errno;
        if (directory != root)
            close(directory);
        if (next < 0) {
            errno = error;
            return -1;
        }
        directory = next;
        component = slash + 1;
    }
    int fd = openat(directory, component, flags | O_NOFOLLOW | O_NONBLOCK);
    int error = errno;
    if (directory != root)
        close(directory);
    errno = error;
    return fd;
}

static cpm_disk_result host_open(void *context, unsigned drive, const char *path,
                                 int read_only, uint64_t *size, int *write_protected)
{
    cpm_host_files *files = context;
    int fd = open_image(files->root, path, O_RDONLY);
    if (fd < 0)
        return file_error();
    struct stat before;
    if (fstat(fd, &before) || !S_ISREG(before.st_mode)) {
        close(fd);
        return CPM_DISK_IO;
    }
    *write_protected = 1;
    if (!read_only && (before.st_mode & (S_IWUSR | S_IWGRP | S_IWOTH))) {
        int writable = open_image(files->root, path, O_RDWR);
        if (writable >= 0) {
            struct stat after;
            if (fstat(writable, &after) || after.st_dev != before.st_dev ||
                after.st_ino != before.st_ino) {
                close(writable);
                close(fd);
                return CPM_DISK_IO;
            }
            before = after;
            close(fd);
            fd = writable;
            *write_protected = 0;
        } else if (errno != EACCES && errno != EPERM && errno != EROFS) {
            cpm_disk_result result = file_error();
            close(fd);
            return result;
        }
    }
    *size = (uint64_t)before.st_size;
    files->files[drive] = fd;
    return CPM_DISK_OK;
}

static cpm_disk_result host_close(void *context, unsigned drive)
{
    cpm_host_files *files = context;
    int fd = files->files[drive];
    files->files[drive] = -1;
    return close(fd) == 0 ? CPM_DISK_OK : CPM_DISK_IO;
}

static cpm_disk_result host_read(void *context, unsigned drive, uint32_t offset, void *buffer)
{
    cpm_host_files *files = context;
    ssize_t count = pread(files->files[drive], buffer, CPM_DISK_RECORD_BYTES, offset);
    if (count < 0)
        return CPM_DISK_IO;
    return count == CPM_DISK_RECORD_BYTES ? CPM_DISK_OK : CPM_DISK_SIZE;
}

static cpm_disk_result host_write(void *context, unsigned drive, uint32_t offset,
                                  const void *buffer)
{
    cpm_host_files *files = context;
    int fd = files->files[drive];
    struct stat info;
    if (fstat(fd, &info))
        return CPM_DISK_IO;
    if (info.st_size != CPM_DISK_IMAGE_BYTES)
        return CPM_DISK_SIZE;
    if (!(info.st_mode & (S_IWUSR | S_IWGRP | S_IWOTH)))
        return CPM_DISK_READ_ONLY;
    return pwrite(fd, buffer, CPM_DISK_RECORD_BYTES, offset) == CPM_DISK_RECORD_BYTES
        ? CPM_DISK_OK : CPM_DISK_IO;
}

static cpm_disk_result host_flush(void *context, unsigned drive)
{
    cpm_host_files *files = context;
    return fsync(files->files[drive]) == 0 ? CPM_DISK_OK : CPM_DISK_IO;
}

static const cpm_disk_backend host_backend = {
    host_open, host_close, host_read, host_write, host_flush
};

cpm_disk_result cpm_host_mount(cpm_disk_set *set, cpm_host_files *files,
                               const char *root, int read_only)
{
    if (set->open_mask)
        return CPM_DISK_CONFIG;
    files->root = open(root, O_RDONLY | O_DIRECTORY);
    if (files->root < 0)
        return file_error();
    int fd = openat(files->root, "CPM.INI", O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    cpm_disk_result result;
    if (fd < 0) {
        result = file_error();
    } else {
        struct stat info;
        FILE *input = NULL;
        if (!fstat(fd, &info) && S_ISREG(info.st_mode))
            input = fdopen(fd, "rb");
        if (!input) {
            close(fd);
            result = CPM_DISK_IO;
        } else {
            char ini[CPM_INI_MAX + 1];
            size_t count = fread(ini, 1, sizeof(ini), input);
            int failed = ferror(input);
            if (fclose(input))
                failed = 1;
            result = failed ? CPM_DISK_IO :
                cpm_disks_open(set, &host_backend, files, ini, count, read_only);
        }
    }
    if (result != CPM_DISK_OK) {
        close(files->root);
        files->root = -1;
    }
    return result;
}

cpm_disk_result cpm_host_unmount(cpm_disk_set *set, cpm_host_files *files)
{
    cpm_disk_result result = cpm_disks_close(set);
    if (files->root >= 0 && close(files->root) && result == CPM_DISK_OK)
        result = CPM_DISK_IO;
    files->root = -1;
    return result;
}
