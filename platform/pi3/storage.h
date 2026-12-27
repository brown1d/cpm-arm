// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_PI3_STORAGE_H
#define CPM_PI3_STORAGE_H

#include <SDCard/emmc.h>
#include <fatfs/ff.h>
#include "../../bios/record_disk.h"

class CDevice;

class PiStorage {
public:
    PiStorage(CInterruptSystem &interrupts, CTimer &timer);
    void Initialize(bool read_only = false);
    const cpm_terminal_config &ConsoleConfig() const { return console; }
    const char *Diagnostics() const { return diagnostics; }
    const char *Config() const { return ini; }
    size_t ConfigLength() const { return ini_length; }
    bool SaveNetwork(const char *settings, size_t length);
    const char *DiskPath(unsigned drive) const { return paths[drive]; }
    bool UsbReady(unsigned slot) const { return slot < 3 && usb_mounted[slot]; }
    void ServiceUSB();
    bool MountUSB(unsigned slot);
    bool Attach(unsigned drive, const char *path);
    bool Detach(unsigned drive);
    bool Eject(unsigned slot);
    cpm_disk_set &Drives() { return drives; }

private:
    CEMMCDevice card;
    FATFS volume{};
    FIL files[CPM_DRIVE_COUNT]{};
    cpm_disk_set drives{};
    cpm_terminal_config console{};
    char diagnostics[768]{};
    char ini[CPM_INI_MAX + 1]{};
    size_t ini_length = 0;
    char paths[CPM_DRIVE_COUNT][CPM_DISK_PATH_MAX + 8]{};
    int drive_volume[CPM_DRIVE_COUNT]{};
    FATFS usb_fat[3]{};
    CDevice *usb_device[3]{};
    bool usb_mounted[3]{}, usb_ejected[3]{};
    bool read_only = false;
    static void Removed(CDevice *, void *);
    void ForgetUSB(unsigned slot);
    bool ReadConfig(const char *path);
    bool OpenImage(FIL &file, const char *path, bool &protect);

    void Report(const char *text);

    static cpm_disk_result Open(void *, unsigned, const char *, int, uint64_t *, int *);
    static cpm_disk_result Close(void *, unsigned);
    static cpm_disk_result Read(void *, unsigned, uint32_t, void *);
    static cpm_disk_result Write(void *, unsigned, uint32_t, const void *);
    static cpm_disk_result Flush(void *, unsigned);
};

#endif
