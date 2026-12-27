/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "../cpm/terminal_abi.h"
#include "../apps/microemacs/port.h"
#include "estruct.h"

extern TERM term;
int eolexist, revexist;

static unsigned info, now;
static const unsigned char *keys;
static char wire[1024];
static size_t length;
static int owned;

void mlwrite(const char *format, ...) { (void)format; }
int me_name(const char *input, char *output) { (void)input; (void)output; return 0; }

unsigned cpm_bios(unsigned short command, unsigned p1, unsigned p2)
{
    switch (command) {
    case CPM_TERM_INFO: return info;
    case CPM_TERM_RAW:
        assert(p1 == CPM_TERM_RAW_VERSION);
        owned = p2;
        return 0;
    case CPM_TERM_POLL: return *keys ? *keys++ : CPM_TERM_ERROR;
    case CPM_TERM_CLOCK: now += 40000; return now;
    case 4:
        assert(length + 1 < sizeof wire);
        wire[length++] = p1;
        wire[length] = 0;
        return 0;
    default: assert(0); return 0;
    }
}

static void configure(unsigned mode, unsigned cols, unsigned rows)
{
    char *argv[] = {"EMACS", NULL};
    int argc = 1;
    info = (1u << 24) | (mode << 16) | (cols << 8) | rows;
    assert(me_setup(&argc, argv) && owned);
    assert(term.t_nrow == (int)rows - 1 && term.t_ncol == (int)cols);
    length = 0;
}

static void check(unsigned mode, const char *sequence, int command, const char *cursor)
{
    configure(mode, 80, 24);
    keys = (const unsigned char *)sequence;
    assert(me_key() == command);
    assert(!*keys);
    term.t_move(2, 4);
    assert(!strcmp(wire, cursor));
    term.t_close();
    assert(!owned);
}

int main(void)
{
    check(CPM_TERM_VT102, "\033[A", CTRL | 'P', "\033[3;5H");
    check(CPM_TERM_VT320, "\2331;5D", CTRL | 'B', "\033[3;5H");
    check(CPM_TERM_VT52, "\033C", CTRL | 'F', "\033Y\"$");
    check(CPM_TERM_ADM3A, "\012", CTRL | 'N', "\033=\"$");
    configure(CPM_TERM_VT102, 132, 40);
    keys = (const unsigned char *)"\033[";
    now = ~0u - 60000;
    assert(me_key() == (CTRL | 'G'));
    keys = (const unsigned char *)"Z\033f\033x";
    assert(me_key() == 'Z');
    assert(me_key() == (META | 'F'));
    assert(me_key() == (META | 'X'));
    term.t_close();
    puts("PASS MicroEMACS keys, clock wrap and four terminal encodings");
    return 0;
}
