/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "utility.h"
#include "../../bios/m3_bios.h"

static unsigned char records[CPM_DISK_SPT][CPM_DISK_RECORD_BYTES];

static bool parse_drive(const char **args, unsigned *drive)
{
    const char *text = skip_spaces(*args);
    if (*text < 'A' || *text >= 'A' + CPM_DRIVE_COUNT || text[1] != ':')
        return false;
    *drive = *text - 'A';
    *args = skip_spaces(text + 2);
    return true;
}

static bool confirm(unsigned drive)
{
    char expected[] = "OVERWRITE A:";
    expected[10] += drive;
    say("COPY replaces every record on ");
    put_char('A' + drive);
    say(":\r\nType ");
    say(expected);
    say(" to continue: ");
    char line[sizeof expected];
    if (!read_command(line, sizeof line))
        return false;
    for (unsigned i = 0; i < sizeof expected; ++i) {
        if (line[i] != expected[i])
            return false;
    }
    return true;
}

static bool transfer_track(unsigned drive, unsigned track, bool write)
{
    if (!bios_call(M3_SELDSK, drive, 0) || bios_call(M3_SETTRK, track, 0))
        return false;
    for (unsigned sector = 0; sector < CPM_DISK_SPT; ++sector) {
        if (bios_call(M3_SETSEC, sector, 0) ||
            bios_call(M3_SETDMA, (uintptr_t)records[sector], 0) ||
            bios_call(write ? M3_WRITE : M3_READ, 0, 0))
            return false;
    }
    return true;
}

void app_main(void *basepage)
{
    const char *args = utility_start(basepage);
    unsigned destination, source;
    if (!parse_drive(&args, &destination) || *args++ != '=' ||
        !parse_drive(&args, &source) || *args || !destination || source == destination) {
        report("COPY", "use COPY D:=C: with a distinct destination on B: through E:");
        return;
    }

    const struct file_name target = {.drive = destination + 1};
    const struct file_name input = {.drive = source + 1};
    const char *error = drive_error(&target, true);
    if (!error)
        error = drive_error(&input, false);
    if (!error)
        error = media_sync();
    if (error) {
        report("COPY", error);
        return;
    }
    if (!confirm(destination)) {
        report("COPY", "cancelled");
        return;
    }

    for (unsigned track = 0; track < CPM_DISK_TRACKS; ++track) {
        if (!transfer_track(source, track, false) ||
            !transfer_track(destination, track, true)) {
            error = "record I/O failed; destination may be incomplete";
            break;
        }
    }
    reset_drives(1u << destination);
    const char *sync_error = media_sync();
    if (error)
        report("COPY", error);
    if (sync_error || !error)
        report("COPY", sync_error ? sync_error : "disk copied and synced");
}
