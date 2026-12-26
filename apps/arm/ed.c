/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "utility.h"

static unsigned char text[32 * 1024];
static size_t length;

static bool printable(unsigned char c)
{
    return c == '\t' || (c >= ' ' && c <= '~');
}

static bool command_line(char *command, size_t capacity)
{
    size_t length = 0;
    size_t excess = 0;
    for (;;) {
        unsigned char c = get_key();
        if (c == 3)
            return false;
        if (c == '\r') {
            say("\r\n");
            command[excess ? 0 : length] = 0;
            return true;
        }
        if (c == '\b' && (length || excess)) {
            if (excess)
                --excess;
            else
                --length;
            say("\b \b");
        } else if (c >= ' ' && c <= '~') {
            put_char(c);
            if (length + 1 < capacity)
                command[length++] = c >= 'a' && c <= 'z' ? c - ('a' - 'A') : c;
            else
                ++excess;
        }
    }
}

static bool insert(void)
{
    size_t line_start = length;
    for (;;) {
        unsigned char c = get_key();
        if (c == 3)
            return false;
        if (c == TEXT_EOF) {
            if (length != line_start)
                say("\r\n");
            return true;
        }
        if (c == '\b' && length > line_start) {
            --length;
            say("\b \b");
        } else if (c == '\r' && length + 2 <= sizeof text) {
            text[length++] = '\r';
            text[length++] = '\n';
            line_start = length;
            say("\r\n");
        } else if (printable(c) && length + 2 < sizeof text) {
            text[length++] = c;
            put_char(c);
        } else if (printable(c) || c == '\r') {
            put_char('\a');
        }
    }
}

static const char *load_text(const struct file_name *name)
{
    struct fcb input = {.name = *name};
    if (file_call(FILE_OPEN, &input) > 3)
        return "cannot open file";

    unsigned char record[RECORD_SIZE];
    const char *error = NULL;
    bool eof = false;
    size_t loaded = 0;
    unsigned records = file_records(name);
    for (unsigned index = 0; index < records && !eof && !error; ++index) {
        if (transfer(FILE_READ, &input, record)) {
            error = "file read failed or contains unwritten records";
            break;
        }
        for (size_t i = 0; i < sizeof record; ++i) {
            unsigned char c = record[i];
            if (c == TEXT_EOF) {
                eof = true;
                break;
            }
            if (!printable(c) && c != '\r' && c != '\n') {
                error = "file is not plain CP/M text";
                break;
            }
            if (loaded == sizeof text) {
                error = "file exceeds the 32 KiB editing buffer";
                break;
            }
            text[loaded++] = c;
        }
    }
    if (file_call(FILE_CLOSE, &input) > 3 && !error)
        error = "cannot close input file";
    if (!error)
        length = loaded;
    return error;
}

static const char *save(const struct file_name *name, bool existing)
{
    const char *error = drive_error(name, true);
    if (error)
        return error;
    if (!existing && file_exists(name))
        return "destination already exists";

    struct file_name backup = *name;
    if (existing) {
        struct fcb original = {.name = *name};
        if (file_call(FILE_OPEN, &original) > 3)
            return "cannot reopen original file";
        file_call(FILE_CLOSE, &original);
        if (original.name.ext[0] & 0x80)
            return "original file is read-only";
        backup.ext[0] = 'B';
        backup.ext[1] = 'A';
        backup.ext[2] = 'K';
        if (file_exists(&backup))
            return "backup .BAK already exists";
    }

    struct fcb stage;
    error = stage_file(name, &stage);
    if (error)
        return error;

    unsigned char record[RECORD_SIZE];
    for (size_t offset = 0; offset <= length && !error; offset += sizeof record) {
        for (size_t i = 0; i < sizeof record; ++i)
            record[i] = offset + i < length ? text[offset + i] : TEXT_EOF;
        error = write_error(transfer(FILE_WRITE, &stage, record));
    }
    return finish_file(&stage, name, existing ? &backup : NULL, error);
}

void app_main(void *basepage)
{
    const char *args = utility_start(basepage);
    struct file_name name;
    if (!parse_name(&args, &name) || *args) {
        report("ED", "use ED [C:]FILE.TXT");
        return;
    }
    const char *error = drive_error(&name, false);
    if (error) {
        report("ED", error);
        return;
    }
    bool existing = file_exists(&name);
    bool loaded = !existing;
    if (existing)
        report("ED", "use #A to load the existing file");
    for (;;) {
        char line[8];
        say("*");
        if (!command_line(line, sizeof line))
            return;
        const char *op = skip_spaces(line);
        if (*op == 'Q' && !*skip_spaces(op + 1))
            return;
        if (op[0] == '#' && op[1] == 'A' && !*skip_spaces(op + 2)) {
            if (!loaded) {
                error = load_text(&name);
                if (error)
                    report("ED", error);
                else
                    loaded = true;
            }
        } else if (op[0] == '#' && op[1] == 'T' && !*skip_spaces(op + 2)) {
            for (size_t i = 0; i < length; ++i)
                put_char(text[i]);
            if (length && text[length - 1] != '\n')
                say("\r\n");
        } else if ((*op == 'I' || *op == 'E') && !*skip_spaces(op + 1)) {
            if (!loaded) {
                report("ED", "load the existing file with #A first");
            } else if (*op == 'I') {
                if (!insert())
                    return;
            } else {
                error = save(&name, existing);
                report("ED", error ? error : "saved and synced");
                if (!error)
                    return;
            }
        } else {
            report("ED", "commands: #A, #T, I, E, Q");
        }
    }
}
