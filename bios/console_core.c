// SPDX-License-Identifier: GPL-3.0-or-later
#include "console.h"
#include "console_backend.h"
#include "../cpm/terminal_abi.h"

static int (*read_byte)(void *);
static void (*write_byte)(void *, unsigned char);
static void *backend_context;
static uint32_t (*control_fn)(void *, unsigned, uint32_t, uint32_t);
static int (*reply_byte)(void *, int);
static int last_reply;
static int pending = -1;
static int after_cr;
static int raw_active;

void cpm_console_bind(int (*read)(void *), void (*write)(void *, unsigned char),
                      void *context)
{
    read_byte = read;
    write_byte = write;
    backend_context = context;
    control_fn = 0;
    reply_byte = 0;
    after_cr = 0;
    raw_active = 0;
    cpm_console_clear_input();
}

void cpm_console_clear_input(void)
{
    pending = -1;
    last_reply = 0;
}

void cpm_console_bind_control(uint32_t (*control)(void *, unsigned, uint32_t, uint32_t))
{
    control_fn = control;
}

uint32_t cpm_console_control(unsigned command, uint32_t p1, uint32_t p2)
{
    if (command == CPM_TERM_RAW) {
        if (p1 != CPM_TERM_RAW_VERSION || p2 > 1 || !read_byte || !control_fn)
            return CPM_TERM_ERROR;
        if (p2) {
            if (control_fn(backend_context, command, p1, p2) != 0)
                return CPM_TERM_ERROR;
            raw_active = 1;
            after_cr = 0;
            cpm_console_clear_input();
        } else cpm_console_end_raw();
        return 0;
    }
    if (command == CPM_TERM_POLL) {
        if (!raw_active || p1 || p2) return CPM_TERM_ERROR;
        return (uint32_t)read_byte(backend_context);
    }
    return control_fn ? control_fn(backend_context, command, p1, p2) :
                        command == CPM_TERM_INFO ? 0 : CPM_TERM_ERROR;
}

int cpm_console_raw_active(void) { return raw_active; }

void cpm_console_end_raw(void)
{
    if (!raw_active) return;
    raw_active = 0;
    after_cr = 0;
    cpm_console_clear_input();
    control_fn(backend_context, CPM_TERM_RAW, CPM_TERM_RAW_VERSION, 0);
}

void cpm_console_bind_reply(int (*reply)(void *, int))
{
    reply_byte = reply;
}

int cpm_console_last_was_reply(void) { return last_reply; }
void cpm_console_note_physical(void) { last_reply = 0; }

int cpm_console_physical_status(void)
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

int cpm_console_status(void)
{
    return (reply_byte && reply_byte(backend_context, 0) >= 0) || cpm_console_physical_status();
}

static unsigned char take_physical(void)
{
    unsigned char byte = (unsigned char)pending;
    pending = -1;
    last_reply = 0;
    return byte;
}

unsigned char cpm_console_physical_getchar(void)
{
    while (!cpm_console_physical_status()) {}
    return take_physical();
}

unsigned char cpm_console_getchar(void)
{
    for (;;) {
        int reply = reply_byte ? reply_byte(backend_context, 1) : -1;
        if (reply >= 0) {
            last_reply = 1;
            return (unsigned char)reply;
        }
        if (cpm_console_physical_status()) return take_physical();
    }
}

void cpm_console_putchar(unsigned char byte)
{
    write_byte(backend_context, byte);
}
