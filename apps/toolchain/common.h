/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_TOOLCHAIN_COMMON_H
#define CPM_TOOLCHAIN_COMMON_H

#include "../arm/utility.h"

enum { TK_NAME = 64, TK_INPUT = 2 * 1024 * 1024 };
struct bytes { const uint8_t *data; uint32_t size; };
struct writer { uint8_t *data; uint32_t size, capacity; bool failed; };

void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);
size_t slen(const char *);
bool same(const char *, const char *);
bool starts(const char *, const char *);
char upper(char);
bool numeric(const char **, uint32_t *);
bool take(const char **, char);
bool extension(const struct file_name *, const char *);
void set_extension(struct file_name *, const char *);
void file_text(const struct file_name *, char text[13]);
void decimal(uint32_t);
const char *read_file(const struct file_name *, uint8_t *, uint32_t, struct bytes *);
const char *write_file(const struct file_name *, struct bytes, bool replace);
const char *write_link(const struct file_name *, struct bytes, struct bytes);
bool range(uint32_t size, uint32_t start, uint32_t length);
bool power_of_two(uint32_t);
uint16_t get16(const uint8_t *);
uint32_t get32(const uint8_t *);
void put16(uint8_t *, uint16_t);
void put32(uint8_t *, uint32_t);
uint8_t *reserve(struct writer *, uint32_t);
void append(struct writer *, const void *, uint32_t);
void w8(struct writer *, uint8_t);
void w16(struct writer *, uint16_t);
void w32(struct writer *, uint32_t);
void align_writer(struct writer *, uint32_t);
bool padding(struct bytes, uint32_t, uint8_t);
#endif
