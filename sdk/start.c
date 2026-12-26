/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cpm.h>
#include <stdio.h>
#include <stdlib.h>
#include "../apps/arm/utility.h"

void *cpm_basepage;
int errno;
extern int main(int, char **);
void cpm_close_streams(void);

unsigned cpm_bdos(unsigned short function, unsigned parameter)
{
    typedef unsigned (*entry)(unsigned short, unsigned);
    return (*(entry *)((unsigned char *)cpm_basepage + 0x28))(function, parameter);
}

long _bdos(int function, long parameter) { return cpm_bdos(function, parameter); }

unsigned cpm_bios(unsigned short fn, unsigned p1, unsigned p2)
{
    return bios_call(fn, p1, p2);
}

int cpm_sync(void) { return media_sync() ? EOF : 0; }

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
    static char text[128];
    static char *arguments[32];
    cpm_basepage = page;
    const char *input = utility_start(page);
    unsigned count = 1;
    unsigned used = 0;
    arguments[0] = "CPM";
    while (*(input = skip_spaces(input)) && count < sizeof arguments / sizeof *arguments - 1) {
        bool quoted = false;
        arguments[count++] = text + used;
        while (*input && (quoted || (*input != ' ' && *input != '\t'))) {
            if (*input == '"') quoted = !quoted;
            else text[used++] = *input;
            ++input;
        }
        text[used++] = 0;
    }
    arguments[count] = NULL;
    exit(main((int)count, arguments));
}
