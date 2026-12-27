// SPDX-License-Identifier: GPL-3.0-or-later
#include "storage.h"
#include <circle/string.h>
#include <circle/devicenameservice.h>
#include <circle/device.h>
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

    this->read_only = read_only;
    FILINFO primary;
    const char *config_path = f_stat("SD:/CPM.INI", &primary) == FR_NO_FILE
                            ? "SD:/CPM.BAK" : "SD:/CPM.INI";
    bool loaded = ReadConfig(config_path);
    static const cpm_disk_backend backend = {Open, Close, Read, Write, Flush};
    cpm_disk_result opened = loaded ?
        cpm_disks_open_config(&drives, &backend, this, ini, ini_length, read_only, &console)
        : CPM_DISK_MISSING;
    if (console.warnings & TERM_CFG_MODE)
        Report("CONSOLE invalid terminal; using VT102\n");
    if (console.warnings & TERM_CFG_COLUMNS)
        Report("CONSOLE invalid columns; using 80\n");
    if (console.warnings & TERM_CFG_ROWS)
        Report("CONSOLE invalid rows; using 25\n");
    if (console.warnings & TERM_CFG_UART)
        Report("CONSOLE invalid or duplicate uart setting; using console\n");
    if (console.warnings & TERM_CFG_COLOR)
        Report("CONSOLE invalid or duplicate color; using WHITE\n");
    if (console.warnings & TERM_CFG_UNKNOWN)
        Report("CONSOLE unknown or malformed setting\n");
    if (opened != CPM_DISK_OK) {
        CString status;
        status.Format("DISK A: %s (%s)\n", cpm_disk_result_text(opened),
                      loaded && opened != CPM_DISK_CONFIG ? "image" : "CPM.INI");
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
    if (result == FR_OK) {
        *size = f_size(&file);
        if (*size == CPM_DISK_IMAGE_BYTES) strcpy(storage.paths[drive], full_path);
    }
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

bool PiStorage::ReadConfig(const char *path)
{
    FIL file;
    if (f_open(&file, path, FA_READ) != FR_OK) return false;
    UINT bytes = 0;
    FRESULT result = f_read(&file, ini, sizeof ini, &bytes);
    FRESULT closed = f_close(&file);
    if (result != FR_OK || closed != FR_OK || bytes > CPM_INI_MAX) return false;
    ini[bytes] = 0;
    ini_length = bytes;
    return true;
}

bool PiStorage::SaveNetwork(const char *settings, size_t length)
{
    char output[CPM_INI_MAX + 1];
    size_t used = 0;
    bool skip = false;
    for (size_t start = 0; start < ini_length;) {
        size_t end = start;
        while (end < ini_length && ini[end] != '\n') ++end;
        size_t first = start, last = end;
        while (first < last && (ini[first] == ' ' || ini[first] == '\t')) ++first;
        while (first < last && (ini[last - 1] == ' ' || ini[last - 1] == '\t' || ini[last - 1] == '\r')) --last;
        if (first < last && ini[first] == '[') {
            size_t n = last - first;
            skip = (n == 9 && !memcmp(ini + first, "[network]", n)) ||
                   (n == 5 && !memcmp(ini + first, "[aux]", n));
        }
        if (end < ini_length) ++end;
        if (!skip) {
            memcpy(output + used, ini + start, end - start);
            used += end - start;
        }
        start = end;
    }
    if (length + used + 1 > CPM_INI_MAX) return false;
    output[used++] = '\n';
    memcpy(output + used, settings, length);
    used += length;
    output[used] = 0;

    static const char New[] = "SD:/CPM.NEW", Ini[] = "SD:/CPM.INI", Backup[] = "SD:/CPM.BAK";
    FIL file;
    if (f_open(&file, New, FA_CREATE_NEW | FA_WRITE) != FR_OK) return false;
    UINT actual = 0;
    auto result = f_write(&file, output, used, &actual);
    if (result == FR_OK && actual == used) result = f_sync(&file);
    auto closed = f_close(&file);
    if (result != FR_OK || closed != FR_OK || actual != used) { f_unlink(New); return false; }
    FILINFO info;
    auto old = f_stat(Ini, &info);
    if (old == FR_OK) {
        auto remove = f_unlink(Backup);
        if ((remove != FR_OK && remove != FR_NO_FILE) || f_rename(Ini, Backup) != FR_OK) {
            f_unlink(New);
            return false;
        }
    } else if (old != FR_NO_FILE) { f_unlink(New); return false; }
    if (f_rename(New, Ini) != FR_OK) {
        if (old == FR_OK) f_rename(Backup, Ini);
        f_unlink(New);
        return false;
    }
    memcpy(ini, output, used + 1);
    ini_length = used;
    return true;
}

namespace {
const char *const UsbVolume[] = {"USB:", "USB2:", "USB3:"};
}

void PiStorage::Removed(CDevice *, void *context)
{
    *static_cast<CDevice **>(context) = nullptr;
}

void PiStorage::ForgetUSB(unsigned slot)
{
    for (unsigned drive = 1; drive < 4; ++drive) {
        if (drive_volume[drive] == static_cast<int>(slot + 1)) {
            drives.open_mask &= ~(1u << drive);
            drives.read_only_mask &= ~(1u << drive);
            drives.status[drive] = CPM_DISK_MISSING;
            drive_volume[drive] = 0;
            paths[drive][0] = 0;
            files[drive] = FIL{};
        }
    }
    f_mount(nullptr, UsbVolume[slot], 0);
    usb_mounted[slot] = false;
}

void PiStorage::ServiceUSB()
{
    for (unsigned slot = 0; slot < 3; ++slot) {
        if (!usb_device[slot] && (usb_mounted[slot] || usb_ejected[slot])) {
            if (usb_mounted[slot]) ForgetUSB(slot);
            usb_ejected[slot] = false;
        }
    }
}

bool PiStorage::OpenImage(FIL &file, const char *path, bool &protect)
{
    FILINFO info;
    if (f_stat(path, &info) != FR_OK || (info.fattrib & AM_DIR) ||
        info.fsize != CPM_DISK_IMAGE_BYTES) return false;
    protect = read_only || (info.fattrib & AM_RDO);
    auto result = f_open(&file, path, FA_READ | (protect ? 0 : FA_WRITE));
    if (!protect && (result == FR_DENIED || result == FR_WRITE_PROTECTED)) {
        protect = true;
        result = f_open(&file, path, FA_READ);
    }
    return result == FR_OK;
}

bool PiStorage::MountUSB(unsigned slot)
{
    if (slot >= 3 || usb_ejected[slot]) return false;
    if (usb_mounted[slot]) return true;
    auto *device = CDeviceNameService::Get()->GetDevice("umsd", slot + 1, TRUE);
    if (!device) return false;
    if (usb_device[slot] != device) {
        usb_device[slot] = device;
        device->RegisterRemovedHandler(Removed, &usb_device[slot]);
    }
    if (f_mount(&usb_fat[slot], UsbVolume[slot], 1) != FR_OK ||
        usb_fat[slot].fs_type != FS_FAT32) {
        f_mount(nullptr, UsbVolume[slot], 0);
        return false;
    }
    usb_mounted[slot] = true;
    return true;
}

bool PiStorage::Attach(unsigned drive, const char *path)
{
    if (drive == 0 || drive >= 4 || strlen(path) >= sizeof paths[drive]) return false;
    const char *slash = strchr(path, ':');
    if (!slash || slash[1] != '/' || (strchr(slash + 2, ':') || strchr(slash + 2, '\\')) || strstr(slash + 2, "..")) return false;
    for (const char *p = slash + 1; *p; ++p)
        if (p[0] == '/' && (p[1] == '/' || (p[1] == '.' && p[2] == '/'))) return false;
    unsigned volume = 0;
    if (strncasecmp(path, "SD:/", 4)) {
        while (volume < 3 && strncasecmp(path, UsbVolume[volume], strlen(UsbVolume[volume]))) ++volume;
        if (!MountUSB(volume)) return false;
        ++volume;
    }
    for (unsigned other = 0; other < CPM_DRIVE_COUNT; ++other)
        if (*paths[other] && !strcasecmp(path, paths[other])) return false;

    FIL candidate{};
    bool protect;
    if (!OpenImage(candidate, path, protect)) return false;
    for (unsigned other = 0; other < CPM_DRIVE_COUNT; ++other) {
        if ((drives.open_mask & (1u << other)) && candidate.obj.fs == files[other].obj.fs &&
            candidate.obj.sclust == files[other].obj.sclust) {
            f_close(&candidate);
            return false;
        }
    }
    if (!Detach(drive)) { f_close(&candidate); return false; }
    files[drive] = candidate;
    drive_volume[drive] = volume;
    strcpy(paths[drive], path);
    drives.open_mask |= 1u << drive;
    if (protect) drives.read_only_mask |= 1u << drive;
    drives.status[drive] = CPM_DISK_OK;
    return true;
}

bool PiStorage::Detach(unsigned drive)
{
    if (drive == 0 || drive >= 4) return false;
    if (!(drives.open_mask & (1u << drive))) return true;
    if (Flush(this, drive) != CPM_DISK_OK || Close(this, drive) != CPM_DISK_OK) return false;
    drives.open_mask &= ~(1u << drive);
    drives.read_only_mask &= ~(1u << drive);
    drives.status[drive] = CPM_DISK_MISSING;
    drive_volume[drive] = 0;
    paths[drive][0] = 0;
    return true;
}

bool PiStorage::Eject(unsigned slot)
{
    if (slot >= 3 || !usb_mounted[slot]) return false;
    for (unsigned drive = 1; drive < 4; ++drive)
        if (drive_volume[drive] == static_cast<int>(slot + 1) && Flush(this, drive) != CPM_DISK_OK) return false;
    for (unsigned drive = 1; drive < 4; ++drive)
        if (drive_volume[drive] == static_cast<int>(slot + 1) && !Detach(drive)) return false;
    ForgetUSB(slot);
    usb_ejected[slot] = true;
    return true;
}
