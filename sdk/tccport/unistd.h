/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_CC_UNISTD_H
#define CPM_CC_UNISTD_H
#include <stddef.h>
typedef int ssize_t;
typedef long off_t;
ssize_t read(int, void *, size_t);
off_t lseek(int, off_t, int);
int close(int);
char *getcwd(char *, size_t);
#endif
