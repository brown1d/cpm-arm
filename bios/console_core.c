// SPDX-License-Identifier: GPL-3.0-or-later
#include "console.h"
#include "console_backend.h"

static int (*read_byte)(void *);
static void (*write_byte)(void *, unsigned char);
static void *backend_context;
static int pending = -1;
static int after_cr;

void cpm_console_bind(int (*read)(void *), void (*write)(void *, unsigned char),
                      void *context)
{
    read_byte = read;
    write_byte = write;
    backend_context = context;
    pending = -1;
    after_cr = 0;
}

int cpm_console_status(void)
{
    while (pending < 0) {
        int byte = read_byte(backend_context);
        if (byte < 0)
            return 0;

        int skip = after_cr && byte == '\n';
        after_cr = byte == '\r';
        if (skip)
            continue;

        if (byte == '\n')
            byte = '\r';
        if (byte == 0x7f)
            byte = '\b';
        pending = byte;
    }
    return 1;
}

unsigned char cpm_console_getchar(void)
{
    while (!cpm_console_status()) {
    }
    unsigned char byte = (unsigned char)pending;
    pending = -1;
    return byte;
}

void cpm_console_putchar(unsigned char byte)
{
    write_byte(backend_context, byte);
}
