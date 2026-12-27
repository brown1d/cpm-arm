// SPDX-License-Identifier: GPL-3.0-or-later
#include "storage.h"
#include <circle/string.h>
#include <circle/util.h>

namespace {
constexpr char Volume[] = "SD:";

cpm_disk_result Result(FRESULT result)
{
    switch (result) {
    case FR_OK: return CPM_DISK_OK;
    case FR_NO_FILE:
    case FR_NO_PATH: return CPM_DISK_MISSING;
    case FR_WRITE_PROTECTED: return CPM_DISK_READ_ONLY;
    default: return CPM_DISK_IO;
    }
}

cpm_disk_result Sample(cpm_disk_set &drives, unsigned drive, uint32_t &hash)
{
    constexpr unsigned coordinates[] = {0, CPM_DISK_SPT - 1, CPM_DISK_SPT,
                                         CPM_DISK_TRACKS * CPM_DISK_SPT - 1};
    hash = 2166136261u;
    for (unsigned index : coordinates) {
        unsigned char data[CPM_DISK_RECORD_BYTES];
        cpm_disk_result result = cpm_disk_read(&drives, drive, index / CPM_DISK_SPT,
                                                index % CPM_DISK_SPT, data);
        if (result != CPM_DISK_OK)
            return result;
        for (unsigned char byte : data)
            hash = (hash ^ byte) * 16777619u;
    }
    return CPM_DISK_OK;
}
}

PiStorage::PiStorage(CInterruptSystem &interrupts, CTimer &timer)
    : card(&interrupts, &timer)
{
    cpm_terminal_defaults(&console);
}

void PiStorage::Report(const char *text)
{
    size_t used = strlen(diagnostics);
    size_t length = strlen(text);
    if (length < sizeof diagnostics - used)
        memcpy(diagnostics + used, text, length + 1);
}

void PiStorage::Initialize(bool read_only)
{
    if (!card.Initialize()) {
        Report("DISK A: unavailable (SD initialization)\n");
        return;
    }
    FRESULT mounted = f_mount(&volume, Volume, 1);
    if (mounted != FR_OK) {
        CString status;
        status.Format("DISK A: unavailable (FAT32 mount, FatFs %u)\n", (unsigned)mounted);
        Report(status);
        f_mount(nullptr, Volume, 0);
        return;
    }
    if (volume.fs_type != FS_FAT32) {
        Report("DISK A: unavailable (expected FAT32)\n");
        f_mount(nullptr, Volume, 0);
        return;
    }

    FIL config;
    char ini[CPM_INI_MAX + 1];
    UINT length = 0;
    FRESULT result = f_open(&config, "SD:/CPM.INI", FA_READ | FA_OPEN_EXISTING);
    if (result == FR_OK) {
        result = f_read(&config, ini, sizeof ini, &length);
        FRESULT closed = f_close(&config);
        if (result == FR_OK)
            result = closed;
    }
    static const cpm_disk_backend backend = {Open, Close, Read, Write, Flush};
    cpm_disk_result opened = result == FR_OK ?
        cpm_disks_open_config(&drives, &backend, this, ini, length, read_only, &console) : Result(result);
    if (console.warnings & TERM_CFG_MODE)
        Report("CONSOLE invalid terminal; using VT102\n");
    if (console.warnings & TERM_CFG_COLUMNS)
        Report("CONSOLE invalid columns; using 80\n");
    if (console.warnings & TERM_CFG_ROWS)
        Report("CONSOLE invalid rows; using 25\n");
    if (console.warnings & TERM_CFG_UART)
        Report("CONSOLE invalid or duplicate uart setting; using console\n");
    if (console.warnings & TERM_CFG_UNKNOWN)
        Report("CONSOLE unknown or malformed setting\n");
    if (opened != CPM_DISK_OK) {
        CString status;
        status.Format("DISK A: %s (%s)\n", cpm_disk_result_text(opened),
                      result == FR_OK && opened != CPM_DISK_CONFIG ? "image" : "CPM.INI");
        Report(status);
        f_mount(nullptr, Volume, 0);
        return;
    }

    for (unsigned drive = 0; drive < CPM_DRIVE_COUNT; ++drive) {
        CString status;
        uint32_t hash;
        cpm_disk_result sample = Sample(drives, drive, hash);
        if (sample == CPM_DISK_OK)
            status.Format("DISK %c: %s sample=%08x\n", 'A' + drive,
                          drives.read_only_mask & (1u << drive) ? "read-only" : "read/write", hash);
        else
            status.Format("DISK %c: %s\n", 'A' + drive, cpm_disk_result_text(sample));
        Report(status);
    }
}

cpm_disk_result PiStorage::Open(void *context, unsigned drive, const char *path, int read_only,
                               uint64_t *size, int *write_protected)
{
    auto &storage = *static_cast<PiStorage *>(context);
    CString full_path;
    full_path.Format("%s%s", Volume, path);
    FILINFO info;
    FRESULT result = f_stat(full_path, &info);
    if (result != FR_OK)
        return Result(result);
    if (info.fattrib & AM_DIR)
        return CPM_DISK_IO;

    *write_protected = read_only || (info.fattrib & AM_RDO);
    FIL &file = storage.files[drive];
    result = f_open(&file, full_path, FA_READ | (*write_protected ? 0 : FA_WRITE));
    if (!*write_protected && (result == FR_WRITE_PROTECTED || result == FR_DENIED)) {
        *write_protected = 1;
        result = f_open(&file, full_path, FA_READ);
    }
    if (result == FR_OK)
        *size = f_size(&file);
    return Result(result);
}

cpm_disk_result PiStorage::Close(void *context, unsigned drive)
{
    auto &file = static_cast<PiStorage *>(context)->files[drive];
    return Result(f_close(&file));
}

cpm_disk_result PiStorage::Read(void *context, unsigned drive, uint32_t offset, void *buffer)
{
    auto &file = static_cast<PiStorage *>(context)->files[drive];
    if (f_size(&file) != CPM_DISK_IMAGE_BYTES)
        return CPM_DISK_SIZE;
    FRESULT result = f_lseek(&file, offset);
    if (result != FR_OK)
        return Result(result);
    UINT count;
    result = f_read(&file, buffer, CPM_DISK_RECORD_BYTES, &count);
    if (result != FR_OK)
        return Result(result);
    return count == CPM_DISK_RECORD_BYTES ? CPM_DISK_OK : CPM_DISK_SIZE;
}

cpm_disk_result PiStorage::Write(void *context, unsigned drive, uint32_t offset, const void *buffer)
{
    auto &file = static_cast<PiStorage *>(context)->files[drive];
    if (f_size(&file) != CPM_DISK_IMAGE_BYTES)
        return CPM_DISK_SIZE;
    FRESULT result = f_lseek(&file, offset);
    if (result != FR_OK)
        return Result(result);
    UINT count;
    result = f_write(&file, buffer, CPM_DISK_RECORD_BYTES, &count);
    if (result != FR_OK)
        return Result(result);
    return count == CPM_DISK_RECORD_BYTES ? CPM_DISK_OK : CPM_DISK_IO;
}

cpm_disk_result PiStorage::Flush(void *context, unsigned drive)
{
    auto &file = static_cast<PiStorage *>(context)->files[drive];
    return Result(f_sync(&file));
}
