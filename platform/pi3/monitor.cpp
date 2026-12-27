/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "monitor.h"
#include "network.h"
#include "storage.h"
#include "../../bios/console.h"
#include "../../bios/console_backend.h"
#include "../../bios/m3_bios.h"
#include "../../cpm/session.h"
#include "../../cpm/clock.h"
#include "../../cpm/monitor_abi.h"
#include "../../cpm/z80_guest.h"
#include <circle/devicenameservice.h>
#include <circle/string.h>
#include <circle/sched/scheduler.h>
#include <circle/util.h>

extern "C" {
volatile unsigned cpm_monitor_pending, cpm_monitor_tick;
uint32_t cpm_monitor_frame[17];
int cpm_debug_is_active(void);
int cpm_native_running(void);
}

namespace {
bool paused, break_enabled = true;
PiStorage *storage;
PiNetwork *network;

void Print(const char *text)
{
    while (*text) cpm_console_putchar(*text++);
}

bool Number(const char *&s, unsigned &n, unsigned radix)
{
    n = 0;
    while (*s == ' ') ++s;
    const char *start = s;
    while (*s && *s != ' ') {
        char c = *s++;
        unsigned digit = c >= '0' && c <= '9' ? c - '0' : (c | 32) - 'a' + 10;
        if (digit >= radix || n > (UINT32_MAX - digit) / radix) return false;
        n = n * radix + digit;
    }
    return start != s;
}

void Memory(const char *s)
{
    unsigned address, length;
    if (!Number(s, address, 16) || !Number(s, length, 16) || *s ||
        !length || length > 256 || !cpm_bios_in_tpa(address, length)) {
        Print("MEM requires TPA hex address and length 1..100 hex\r\n");
        return;
    }
    const auto *buffer = reinterpret_cast<const unsigned char *>(address);
    CString text;
    for (unsigned i = 0; i < length; ++i) {
        if (!(i & 15)) { text.Format("%08x  ", address + i); Print(text); }
        text.Format("%02x ", buffer[i]);
        Print(text);
        if ((i & 15) == 15 || i + 1 == length) Print("\r\n");
    }
}

void Disks()
{
    CString text;
    const auto &drives = storage->Drives();
    for (unsigned i = 0; i < CPM_DRIVE_COUNT; ++i) {
        unsigned bit = 1u << i;
        text.Format("%c: %s %s\r\n", 'A' + i,
                    drives.open_mask & bit ? storage->DiskPath(i) : "(unmounted)",
                    drives.open_mask & bit ? drives.read_only_mask & bit ? "RO" : "RW" : "");
        Print(text);
    }
}

void Volumes()
{
    Print("SD: system volume\r\n");
    const char *labels[] = {"USB:", "USB2:", "USB3:"};
    for (unsigned i = 0; i < 3; ++i) {
        if (CDeviceNameService::Get()->GetDevice("umsd", i + 1, TRUE)) {
            Print(labels[i]);
            Print(storage->UsbReady(i) ? " FAT32 mounted\r\n" : " device present\r\n");
        }
    }
}

void Images(const char *path)
{
    if (strncasecmp(path, "SD:/", 4) && strncasecmp(path, "USB:/", 5) &&
        strncasecmp(path, "USB2:/", 6) && strncasecmp(path, "USB3:/", 6)) {
        Print("Use IMAGES SD:/DISKS or a mounted USB: path\r\n");
        return;
    }
    unsigned slot = !strncasecmp(path, "USB:/", 5) ? 0 :
                    !strncasecmp(path, "USB2:/", 6) ? 1 :
                    !strncasecmp(path, "USB3:/", 6) ? 2 : 3;
    if (slot < 3 && (paused ? !storage->UsbReady(slot) : !storage->MountUSB(slot))) {
        Print("USB FAT32 volume unavailable\r\n");
        return;
    }
    DIR dir;
    if (f_opendir(&dir, path) != FR_OK) { Print("Cannot list directory\r\n"); return; }
    FILINFO info;
    while (f_readdir(&dir, &info) == FR_OK && *info.fname) {
        if (!(info.fattrib & AM_DIR) && info.fsize == CPM_DISK_IMAGE_BYTES) {
            Print(info.fname);
            Print("\r\n");
        }
    }
    f_closedir(&dir);
}

int Drive(const char *text)
{
    unsigned letter = *text | 32;
    return letter >= 'b' && letter <= 'd' && text[1] == ':' ? letter - 'a' : -1;
}

void Loop()
{
    bool changed = false;
    Print(paused ? "\r\nCP/M resident monitor (paused)\r\n" : "\r\nCP/M resident monitor (CCP)\r\n");
    for (;;) {
        char command[256];
        unsigned length = 0;
        bool overflow = false;
        Print("MON> ");
        for (;;) {
            auto c = cpm_console_getchar();
            if (c == '\r' || c == 3) { if (c == 3) length = 0; break; }
            if (c == 8 && length) { --length; Print("\b \b"); }
            else if (c >= 32 && c < 127) {
                if (length + 1 < sizeof command) { command[length++] = c; cpm_console_putchar(c); }
                else overflow = true;
            }
        }
        Print("\r\n");
        if (overflow) { Print("Command too long\r\n"); continue; }
        while (length && command[length - 1] == ' ') --length;
        command[length] = 0;
        const char *line = command;
        while (*line == ' ') ++line;
        if (!*line) continue;
        if (!strcasecmp(line, "HELP")) {
            Print("Monitor commands\r\n"
                  "HELP                  Show commands\r\n"
                  "STATUS                Show stop state\r\n"
                  "REGS                  Show registers\r\n"
                  "MEM 00400100 20       Read TPA (hex)\r\n"
                  "DISKS                 List CP/M drives\r\n"
                  "VOLUMES               List FAT volumes\r\n"
                  "IMAGES SD:/DISKS      List disk images\r\n"
                  "ATTACH C: USB:/USER.DSK\r\n"
                  "SWAP B: SD:/DISKS/OTHER.DSK\r\n"
                  "DETACH B:\r\n"
                  "EJECT USB:\r\n"
                  "TIME                  Show UTC clock\r\n"
                  "SYNC                  Flush disks\r\n"
                  "BREAK ON              Enable chord\r\n"
                  "BREAK OFF             Disable chord\r\n"
                  "CONT                  Continue\r\n"
                  "BOOT                  Return to CCP\r\n"
                  "NET STATUS            Show network\r\n"
                  "NET CONFIG            Show settings\r\n"
                  "AUX STATUS            Show routing\r\n");
        } else if (!strcasecmp(line, "STATUS") || !strcasecmp(line, "REGS")) {
            if (paused && cpm_z80_active()) Print("Z80 paused at a service boundary\r\n");
            else if (!paused) Print("CCP idle boundary; no interrupted register frame\r\n");
            else {
                CString text;
                for (unsigned i = 0; i < 16; ++i) {
                    text.Format("R%u=%08x%s", i, cpm_monitor_frame[i], (i % 4 == 3) ? "\r\n" : " ");
                    Print(text);
                }
                text.Format("CPSR=%08x %s\r\n", cpm_monitor_frame[16],
                            cpm_monitor_frame[16] & 32 ? "Thumb" : "ARM");
                Print(text);
            }
        } else if (!strcasecmp(line, "BREAK ON") || !strcasecmp(line, "BREAK OFF")) {
            break_enabled = !strcasecmp(line, "BREAK ON");
            Print(break_enabled ? "Break enabled\r\n" : "Break disabled\r\n");
        } else if (!strncasecmp(line, "MEM ", 4)) Memory(line + 4);
        else if (!strcasecmp(line, "TIME")) {
            uint8_t date[4];
            unsigned seconds = cpm_clock_get(date);
            unsigned day = date[0] | (date[1] << 8);
            if (day) {
                CString text;
                text.Format("CP/M day %u %02x:%02x:%02x UTC\r\n", day, date[2], date[3], seconds);
                Print(text);
            } else Print("Clock unset\r\n");
        }
        else if (!strcasecmp(line, "DISKS")) Disks();
        else if (!strcasecmp(line, "VOLUMES")) Volumes();
        else if (!strncasecmp(line, "IMAGES ", 7)) Images(line + 7);
        else if (!strcasecmp(line, "SYNC")) Print(bios_flush() ? "Sync failed\r\n" : "Media synced\r\n");
        else if (!strcasecmp(line, "CONT") || !strcasecmp(line, "BOOT")) {
            if (changed || !strcasecmp(line, "BOOT")) {
                if (bios_flush()) { Print("Sync failed\r\n"); continue; }
                paused = false;
                bdos(13, 0); // Invalidate directory and allocation state before CCP restart.
                bdos(14, 0);
                bdos(0, 0);
            }
            return;
        } else if (paused && strcasecmp(line, "NET STATUS") && strcasecmp(line, "AUX STATUS")) {
            Print("Use BOOT before changing settings or media\r\n");
        } else if (!strncasecmp(line, "ATTACH ", 7) || !strncasecmp(line, "SWAP ", 5)) {
            const char *arg = line + (line[0] == 'a' || line[0] == 'A' ? 7 : 5);
            int drive = Drive(arg);
            if (drive >= 0 && arg[2] == ' ' && storage->Attach(drive, arg + 3)) {
                changed = true;
                Print("Image attached\r\n");
            } else Print("Attach failed; check volume, geometry, identity and drive B-D\r\n");
        } else if (!strncasecmp(line, "DETACH ", 7)) {
            int drive = Drive(line + 7);
            if (drive >= 0 && !line[9] && storage->Detach(drive)) {
                changed = true;
                Print("Image detached\r\n");
            } else Print("Detach failed\r\n");
        } else if (!strncasecmp(line, "EJECT ", 6)) {
            const char *arg = line + 6;
            unsigned slot = !strcasecmp(arg, "USB:") ? 0 : !strcasecmp(arg, "USB2:") ? 1 :
                            !strcasecmp(arg, "USB3:") ? 2 : 3;
            if (storage->Eject(slot)) {
                changed = true;
                Print("Safe to remove USB media\r\n");
            } else Print("Eject failed\r\n");
        } else if (!network->Command(line)) Print("Unknown monitor command\r\n");
    }
}
}

void BindMonitor(PiStorage &sd, PiNetwork &net)
{
    storage = &sd;
    network = &net;
}

extern "C" int cpm_monitor_command(const char *line)
{
    if (!storage || strncmp(line, "MON", 3) || (line[3] && line[3] != ' ')) return 0;
    line += 3;
    while (*line == ' ') ++line;
    if (*line) return 0;
    cpm_monitor_pending = 0;
    Loop();
    return 1;
}


extern "C" int cpm_monitor_can_pause(unsigned address, unsigned cpsr)
{
    return (cpsr & 31) == 31 && cpm_bios_in_tpa(address, 2) &&
           cpm_native_running() && !paused && !cpm_debug_is_active();
}

extern "C" void cpm_monitor_paused()
{
    cpm_monitor_tick = 0;
    if (cpm_monitor_pending == 2 || (cpm_monitor_pending && break_enabled)) {
        cpm_monitor_pending = 0;
        paused = true;
        Loop();
        paused = false;
    } else {
        CScheduler::Get()->Yield();
    }
}

void MonitorKeys(unsigned char mods, const unsigned char keys[6])
{
    static bool held;
    bool down = false;
    if ((mods & 0x11) && (mods & 0x44)) {
        for (unsigned i = 0; i < 6; ++i) down |= keys[i] == 0x48;
    }
    if (down && !held && !cpm_monitor_pending && break_enabled && !paused &&
        (cpm_native_running() || cpm_z80_active())) cpm_monitor_pending = 1;
    held = down;
}


extern "C" void cpm_z80_service()
{
    if (cpm_monitor_pending) cpm_monitor_paused();
    else if (network && network->WantsBackground()) CScheduler::Get()->Yield();
    cpm_console_physical_status(); // Poll USB and cache input for the guest.
}

void MonitorTick()
{
    // This callback runs inside the timer IRQ. The IRQ return gate
    // schedules work only when the interrupted PC is in the TPA.
    if (network && network->WantsBackground() && cpm_native_running())
        cpm_monitor_tick = 1;
}


unsigned MonitorControl(unsigned operation)
{
    if (operation == CPM_MONITOR_INFO) return CPM_MONITOR_VERSION;
    if (operation != CPM_MONITOR_REQUEST || paused || !cpm_native_running() ||
        cpm_debug_is_active()) return CPM_MONITOR_ERROR;
    cpm_monitor_pending = 2;
    return 0;
}
