/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cpm.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../apps/arm/utility.h"
#include "../cpm/arm_abi.h"
#include "runtime.h"

typedef unsigned (*bdos_entry)(unsigned short, unsigned);
static bdos_entry resident_bdos;
void *cpm_basepage;
int errno;
extern int main(int, char **);
bool cpm_runtime_ready(void) { return resident_bdos != NULL; }

unsigned cpm_bdos(unsigned short function, unsigned parameter)
{
    if (!cpm_runtime_ready()) {
        errno = EIO;
        return UINT32_MAX;
    }
    return resident_bdos(function, parameter);
}

long _bdos(int function, long parameter)
{
    if (function < 0 || function > 0xffff) {
        errno = EINVAL;
        return -1;
    }
    return cpm_bdos((unsigned short)function, (unsigned)parameter);
}

unsigned cpm_bios(unsigned short fn, unsigned p1, unsigned p2)
{
    if (!cpm_runtime_ready()) {
        errno = EIO;
        return UINT32_MAX;
    }
    return bios_call(fn, p1, p2);
}

int cpm_sync(void)
{
    if (cpm_runtime_ready() && !media_sync()) return 0;
    errno = EIO;
    return EOF;
}

void exit(int result)
{
    (void)result;
    cpm_close_streams();
    cpm_sync();
    cpm_bdos(0, 0);
    for (;;) {}
}

void abort(void) { exit(EXIT_FAILURE); }

void cpm_start(void *page)
{
    static char program[] = "CPM";
    static char text[128];
    static char *arguments[32];
    if ((uintptr_t)page != CPM_ARM_BASEPAGE_ADDRESS) {
        errno = EINVAL;
        return;
    }
    bdos_entry entry = *(const bdos_entry *)((const unsigned char *)page + CPM_ARM_BDOS_OFFSET);
    if (!entry) {
        errno = EIO;
        return;
    }
    const char *input = utility_start(page);
    unsigned count = 1;
    unsigned used = 0;
    arguments[0] = program;
    while (*(input = skip_spaces(input)) && count < sizeof arguments / sizeof *arguments - 1) {
        if (used == sizeof text) {
            errno = ERANGE;
            return;
        }
        bool quoted = false;
        arguments[count++] = text + used;
        while (*input && (quoted || (*input != ' ' && *input != '\t'))) {
            if (*input == '"') quoted = !quoted;
            else {
                if (used == sizeof text - 1) {
                    errno = ERANGE;
                    return;
                }
                text[used++] = *input;
            }
            ++input;
        }
        text[used++] = 0;
    }
    arguments[count] = NULL;
    cpm_basepage = page;
    resident_bdos = entry;
    exit(main((int)count, arguments));
}
