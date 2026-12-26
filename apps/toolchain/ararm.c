/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "archive.h"

static uint8_t input[TK_INPUT], additions[TK_INPUT], output[TK_INPUT];
static struct member members[AR_MEMBERS];

static const char *run(const char *tail)
{
    tail = skip_spaces(tail);
    char action = upper(*tail);
    if (!action || (tail[1] != ' ' && tail[1] != '\t'))
        return "usage: ARARM R|T|X|D LIB.A [FILE.O ...]";
    if (action != 'R' && action != 'T' && action != 'X' && action != 'D')
        return "usage: ARARM R|T|X|D LIB.A [FILE.O ...]";
    ++tail;
    struct file_name library;
    if (!parse_name(&tail, &library) || !extension(&library, "A"))
        return "expected archive name ending in .A";
    struct file_name names[AR_MEMBERS];
    unsigned selected = 0;
    while (*tail) {
        take(&tail, ',');
        if (selected == AR_MEMBERS || !parse_name(&tail, &names[selected]) ||
            !extension(&names[selected], "O")) return "expected short .O member name";
        ++selected;
    }
    if ((!selected && (action == 'R' || action == 'D')) || (selected && action == 'T'))
        return "invalid member list for operation";
    unsigned count = 0;
    const char *error = drive_error(&library, action == 'R' || action == 'D');
    if (error) return error;
    if (action != 'R' || file_exists(&library)) {
        struct bytes file;
        error = read_file(&library, input, sizeof input, &file);
        if (!error) error = archive_open(file, members, &count);
        if (error) return error;
    }
    if (action == 'T') {
        for (unsigned m = 0; m < count; ++m) {
            say(members[m].name);
            say("\r\n");
        }
        return NULL;
    }
    if (action == 'X' && !selected) {
        selected = count;
        for (unsigned m = 0; m < count; ++m) {
            char canonical[13];
            for (unsigned j = 0; j <= slen(members[m].name); ++j)
                canonical[j] = upper(members[m].name[j]);
            const char *name = canonical;
            if (!parse_name(&name, &names[m])) return "invalid extraction name";
        }
    }
    uint32_t used = 0;
    bool marked[AR_MEMBERS] = {false};
    for (unsigned i = 0; i < selected; ++i) {
        char name[13];
        file_text(&names[i], name);
        int m = member_find(members, count, name);
        if (action == 'R') {
            struct bytes file;
            struct elf object;
            error = read_file(&names[i], additions + used, sizeof additions - used, &file);
            if (!error) error = elf_open(file, &object, true);
            if (error) return error;
            if (m < 0) {
                if (count == AR_MEMBERS) return "too many archive members";
                m = (int)count++;
            }
            memcpy(members[m].name, name, slen(name) + 1);
            members[m].object = object.file;
            used += file.size;
        } else {
            if (m < 0) return "archive member not found";
            if (marked[m]) return "member named more than once";
            marked[m] = true;
            if (action == 'X') {
                error = drive_error(&names[i], true);
                if (error) return error;
                if (file_exists(&names[i])) return "extraction would overwrite an existing file";
                struct elf object;
                error = elf_open(members[m].object, &object, false);
                if (error) return error;
                if (object.file.size != members[m].object.size) return "invalid object member size";
            }
        }
    }
    if (action == 'X') {
        for (unsigned i = 0; i < selected; ++i) {
            char name[13];
            file_text(&names[i], name);
            int m = member_find(members, count, name);
            error = write_file(&names[i], members[m].object, false);
            if (error) return error;
        }
        return NULL;
    }
    if (action == 'D') {
        unsigned kept = 0;
        for (unsigned m = 0; m < count; ++m)
            if (!marked[m]) members[kept++] = members[m];
        count = kept;
    }
    struct writer result = {output, 0, sizeof output, false};
    error = archive_write(&result, members, count);
    if (!error) error = write_file(&library, (struct bytes){output, result.size}, true);
    if (!error) say("ARARM: archive synced\r\n");
    return error;
}

void app_main(void *basepage)
{
    const char *error = run(utility_start(basepage));
    if (error) report("ARARM", error);
}
