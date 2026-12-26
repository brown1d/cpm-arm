/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "utility.h"

static const char *dump_file(const struct file_name *name)
{
    const char *error = drive_error(name, false);
    if (error)
        return error;
    struct fcb file = {.name = *name};
    if (file_call(FILE_OPEN, &file) > 3)
        return "file not found";

    unsigned char record[RECORD_SIZE];
    unsigned records = file_records(name);
    for (unsigned n = 0; n < records; ++n) {
        if (key_pending()) {
            get_key();
            error = "display stopped";
            break;
        }
        if (transfer(FILE_READ, &file, record)) {
            error = "cannot read record";
            break;
        }
        for (unsigned offset = 0; offset < RECORD_SIZE; offset += 16)
            dump_line(n * RECORD_SIZE + offset, record + offset, 16);
    }
    if (file_call(FILE_CLOSE, &file) > 3 && !error)
        error = "cannot close file";
    return error;
}

void app_main(void *basepage)
{
    const char *args = utility_start(basepage);
    struct file_name file;
    if (!parse_name(&args, &file) || *args) {
        report("DUMP", "use DUMP [A:]FILE.TYP");
        return;
    }
    const char *error = dump_file(&file);
    if (error)
        report("DUMP", error);
}
