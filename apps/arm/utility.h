/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_ARM_UTILITY_H
#define CPM_ARM_UTILITY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    FILE_OPEN = 15, FILE_CLOSE = 16, FILE_SEARCH = 17, FILE_DELETE = 19, FILE_READ = 20,
    FILE_WRITE = 21, FILE_MAKE = 22, FILE_RENAME = 23, FILE_SIZE = 35,
    RECORD_SIZE = 128, TEXT_EOF = 26
};

struct file_name {
    uint8_t drive;
    char stem[8], ext[3];
};

struct fcb {
    struct file_name name;
    uint8_t fields[21];
    uint8_t random[3];
};

enum file_result {
    FILE_OK, FILE_UNAVAILABLE, FILE_READ_ONLY, FILE_RESERVED,
    FILE_TEMP_EXISTS, FILE_DIRECTORY_FULL
};

const char *utility_start(void *basepage);
bool parse_name(const char **text, struct file_name *name);
const char *skip_spaces(const char *text);
unsigned char get_key(void);
bool key_pending(void);
void put_char(unsigned char c);
void say(const char *text);
void report(const char *utility, const char *error);
unsigned file_call(unsigned short function, struct fcb *file);
unsigned transfer(unsigned short function, struct fcb *file, unsigned char record[RECORD_SIZE]);
bool file_exists(const struct file_name *name);
unsigned file_records(const struct file_name *name);
enum file_result file_drive_status(const struct file_name *name, bool writing);
const char *drive_error(const struct file_name *name, bool writing);
const char *media_sync(void);
unsigned bios_call(unsigned short function, uint32_t p1, uint32_t p2);
void reset_drives(unsigned mask);
bool read_command(char *text, size_t capacity);
void print_hex(uint32_t value, unsigned digits);
void dump_line(uint32_t address, const unsigned char *bytes, size_t count);
bool rename_file(const struct file_name *from, const struct file_name *to);
enum file_result stage_file_status(const struct file_name *target, struct fcb *stage);
const char *stage_file(const struct file_name *target, struct fcb *stage);
const char *write_error(unsigned status);
const char *finish_file(struct fcb *stage, const struct file_name *target,
                        const struct file_name *backup, const char *error);

#endif
