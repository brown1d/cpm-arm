// SPDX-License-Identifier: GPL-3.0-or-later
#include "console_echo.h"
#include "../bios/console.h"

static void write_text(const char *text)
{
    while (*text)
        cpm_console_putchar((unsigned char)*text++);
}

void cpm_echo_step(unsigned *column)
{
    unsigned char byte = cpm_console_getchar();
    switch (byte) {
    case '\r':
        write_text("\r\n");
        *column = 0;
        break;
    case '\b':
        if (*column) {
            write_text("\b \b");
            --*column;
        }
        break;
    case 3:
        write_text("^C\r\n");
        *column = 0;
        break;
    default:
        if (byte >= ' ' && byte <= '~' && *column < 63) {
            cpm_console_putchar(byte);
            ++*column;
        }
        break;
    }
}
