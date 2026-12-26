/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "utility.h"

static const char *copy_records(const struct file_name *target, const struct file_name *source)
{
    const char *error = drive_error(target, true);
    if (!error)
        error = drive_error(source, false);
    if (error)
        return error;
    if (file_exists(target))
        return "destination already exists";

    struct fcb input = {.name = *source};
    if (file_call(FILE_OPEN, &input) > 3)
        return "source file not found";
    unsigned records = file_records(source);

    struct fcb stage;
    error = stage_file(target, &stage);
    if (error) {
        file_call(FILE_CLOSE, &input);
        return error;
    }

    unsigned char record[RECORD_SIZE];
    for (unsigned i = 0; i < records && !error; ++i) {
        if (transfer(FILE_READ, &input, record))
            error = "source read failed or contains unwritten records";
        else
            error = write_error(transfer(FILE_WRITE, &stage, record));
    }
    if (file_call(FILE_CLOSE, &input) > 3 && !error)
        error = "cannot close source file";
    return finish_file(&stage, target, NULL, error);
}

void app_main(void *basepage)
{
    const char *text = utility_start(basepage);
    struct file_name target, source;
    if (!parse_name(&text, &target) || *text++ != '=' ||
        !parse_name(&text, &source) || *text) {
        report("PIP", "use PIP [D:]DEST.TYP=[C:]SOURCE.TYP");
        return;
    }
    const char *error = copy_records(&target, &source);
    report("PIP", error ? error : "copied and synced");
}
