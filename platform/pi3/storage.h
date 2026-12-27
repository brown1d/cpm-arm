// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_PI3_STORAGE_H
#define CPM_PI3_STORAGE_H

#include <SDCard/emmc.h>
#include <fatfs/ff.h>
#include "../../bios/record_disk.h"

class PiStorage {
public:
    PiStorage(CInterruptSystem &interrupts, CTimer &timer);
    void Initialize(bool read_only = false);
    const cpm_terminal_config &ConsoleConfig() const { return console; }
    const char *Diagnostics() const { return diagnostics; }
    cpm_disk_set &Drives() { return drives; }

private:
    CEMMCDevice card;
    FATFS volume{};
    FIL files[CPM_DRIVE_COUNT]{};
    cpm_disk_set drives{};
    cpm_terminal_config console{};
    char diagnostics[768]{};
    void Report(const char *text);

    static cpm_disk_result Open(void *, unsigned, const char *, int, uint64_t *, int *);
    static cpm_disk_result Close(void *, unsigned);
    static cpm_disk_result Read(void *, unsigned, uint32_t, void *);
    static cpm_disk_result Write(void *, unsigned, uint32_t, const void *);
    static cpm_disk_result Flush(void *, unsigned);
};

#endif
