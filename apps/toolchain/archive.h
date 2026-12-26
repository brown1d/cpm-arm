/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_TOOLCHAIN_ARCHIVE_H
#define CPM_TOOLCHAIN_ARCHIVE_H
#include "elf.h"

enum { AR_MEMBERS = 128 };
struct member {
    char name[13];
    struct bytes object;
};

const char *archive_open(struct bytes, struct member *, unsigned *);
const char *archive_write(struct writer *, const struct member *, unsigned);
int member_find(const struct member *, unsigned, const char *);

#endif
