/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../sdk/include/cpm.h"
#include "../../cpm/terminal_abi.h"
#include "estruct.h"
#define termdef
#include "edef.h"
#include "port.h"

static unsigned personality, lines, columns;
static int saved_byte = -1;
static unsigned screen_row, screen_column;

static int output(int c)
{
    cpm_bios(4, (unsigned char)c, 0); /* BIOS CONOUT */
    if (c == '\r') screen_column = 0;
    else if (c == '\b' && screen_column) --screen_column;
    else if (c >= ' ' && c < 127) ++screen_column;
    return 0;
}

static void emit(const char *bytes)
{
    while (*bytes) cpm_bios(4, (unsigned char)*bytes++, 0);
}

static int ansi(void)
{
    return personality == CPM_TERM_VT102 || personality == CPM_TERM_VT320;
}

static int move(int row, int col)
{
    if (row < 0 || col < 0 || (unsigned)row >= lines || (unsigned)col >= columns) return 0;
    if (ansi()) {
        char sequence[20];
        snprintf(sequence, sizeof sequence, "\033[%d;%dH", row + 1, col + 1);
        emit(sequence);
    } else {
        cpm_bios(4, 27, 0);
        cpm_bios(4, personality == CPM_TERM_VT52 ? 'Y' : '=', 0);
        cpm_bios(4, row + 32, 0);
        cpm_bios(4, col + 32, 0);
    }
    screen_row = row;
    screen_column = col;
    return 0;
}

static int erase_line(void)
{
    if (ansi()) emit("\033[K");
    else if (personality == CPM_TERM_VT52) emit("\033K");
    else {
        unsigned col = screen_column;
        unsigned limit = columns - (screen_row + 1 == lines);
        while (screen_column < limit) output(' ');
        move(screen_row, col);
    }
    return 0;
}

static int erase_page(void)
{
    if (ansi()) emit("\033[2J\033[H");
    else if (personality == CPM_TERM_VT52) emit("\033H\033J");
    else cpm_bios(4, 26, 0);
    screen_row = screen_column = 0;
    return 0;
}

static int reverse(int on)
{
    if (ansi()) emit(on ? "\033[7m" : "\033[0m");
    return 0;
}

static int nop(void) { return 0; }
static int beep(void) { return output(7); }

static int open_terminal(void)
{
    if (ansi()) emit("\033[0m\033[r\033[?1l\033>");
    else if (personality == CPM_TERM_VT52) emit("\033>");
    erase_page();
    return 0;
}

static int close_terminal(void)
{
    if (ansi()) emit("\033[0m\033[r\033[?1l\033>");
    move(lines - 1, 0);
    cpm_bios(CPM_TERM_RAW, CPM_TERM_RAW_VERSION, 0);
    return 0;
}

static int poll(void)
{
    if (saved_byte >= 0) {
        int c = saved_byte;
        saved_byte = -1;
        return c;
    }
    uint32_t c = cpm_bios(CPM_TERM_POLL, 0, 0);
    return c < 256 ? (int)c : -1;
}

static int input(void)
{
    int c;
    do c = poll(); while (c < 0);
    return c;
}

int typahead(void)
{
    if (saved_byte < 0) saved_byte = poll();
    return saved_byte >= 0;
}

static int suffix(void)
{
    const uint32_t start = cpm_bios(CPM_TERM_CLOCK, 0, 0);
    do {
        int c = poll();
        if (c >= 0) return c;
    } while ((uint32_t)(cpm_bios(CPM_TERM_CLOCK, 0, 0) - start) < 100000u);
    return -1;
}

static int control(int c)
{
    return c < 32 ? CTRL | (c + '@') : c;
}

static int arrow(int c)
{
    switch (c) {
    case 'A': return CTRL | 'P';
    case 'B': return CTRL | 'N';
    case 'C': return CTRL | 'F';
    case 'D': return CTRL | 'B';
    case 'H': return META | '<';
    case 'F': return META | '>';
    default:  return 0;
    }
}

static int ansi_key(int first)
{
    unsigned number = 0;
    int parameter = 0;
    for (int i = 0; i < 12; ++i) {
        int c = i == 0 ? first : suffix();
        if (c < 0) return CTRL | 'G';
        if (c >= '0' && c <= '9') {
            if (!parameter) number = number * 10 + (c - '0');
            if (number > 999) return CTRL | 'G';
        } else if (c == ';') {
            parameter = 1;
        } else if (c == '~') {
            switch (number) {
            case 1: case 7: return META | '<';
            case 3: return CTRL | 'D';
            case 4: case 8: return META | '>';
            case 5: return META | 'V';
            case 6: return CTRL | 'V';
            default: return CTRL | 'G';
            }
        } else {
            int key = arrow(c);
            if (key) return key;
            if (c == 27 || c < 32 || c >= 127) saved_byte = c;
            return CTRL | 'G';
        }
    }
    return CTRL | 'G';
}

int me_key(void)
{
    int c = input();
    if (personality == CPM_TERM_ADM3A) {
        switch (c) {
        case 8:  return CTRL | 'B';
        case 10: return CTRL | 'N';
        case 11: return CTRL | 'P';
        case 12: return CTRL | 'F';
        default: break;
        }
    }
    if (personality == CPM_TERM_VT320 && (c == 0x9b || c == 0x8f))
        return ansi_key(suffix());
    if (c != 27) return c >= 128 ? CTRL | 'G' : control(c);

    /* Escape alone remains an Emacs Meta prefix. Terminal sequences have
       a bounded wait once their introducer has arrived. */
    int next = suffix();
    if (next < 0) {
        next = input();
    } else if (ansi() && (next == '[' || next == 'O')) {
        return ansi_key(suffix());
    } else if (personality == CPM_TERM_VT52 && next >= 'A' && next <= 'D') {
        return arrow(next);
    }
    if (next == 27 || next >= 128) return CTRL | 'G';
    if (next >= 'a' && next <= 'z') next -= 'a' - 'A';
    return META | control(next);
}

TERM term = {
    .t_open = open_terminal, .t_close = close_terminal,
    .t_getchar = input, .t_putchar = output, .t_flush = nop,
    .t_move = move, .t_eeol = erase_line, .t_eeop = erase_page,
    .t_beep = beep, .t_rev = reverse
};

static unsigned mode(const char *name)
{
    if (!strcmp(name, "VT102")) return CPM_TERM_VT102;
    if (!strcmp(name, "VT320")) return CPM_TERM_VT320;
    if (!strcmp(name, "VT52")) return CPM_TERM_VT52;
    if (!strcmp(name, "ADM3A") || !strcmp(name, "ADM-3A")) return CPM_TERM_ADM3A;
    return 0;
}

static unsigned dimension(const char *s)
{
    char *end;
    if (*s < '0' || *s > '9' || strlen(s) > 3) return 0;
    unsigned long n = strtoul(s, &end, 10);
    return *end ? 0 : (unsigned)n;
}

int me_setup(int *argc, char **argv)
{
    static char filenames[32][15];
    uint32_t info = cpm_bios(CPM_TERM_INFO, 0, 0);
    unsigned usual_mode = (info >> 16) & 255u;
    unsigned usual_cols = (info >> 8) & 255u, usual_rows = info & 255u;
    int local = (info >> 24) == CPM_TERM_ABI_VERSION &&
                usual_mode >= CPM_TERM_VT102 && usual_mode <= CPM_TERM_ADM3A &&
                usual_cols >= 40 && usual_cols <= 132 && usual_rows >= 12 && usual_rows <= 40;
    personality = local ? usual_mode : CPM_TERM_VT102;
    columns = local ? usual_cols : 80;
    lines = local ? usual_rows : 24;

    int explicit_mode = 0, keep = 1;
    for (int i = 1; i < *argc; ++i) {
        const char *arg = argv[i];
        if (!strcmp(arg, "-T") && i + 1 < *argc) {
            personality = mode(argv[++i]);
            explicit_mode = 1;
        } else if (!strcmp(arg, "-COLS") && i + 1 < *argc) columns = dimension(argv[++i]);
        else if (!strcmp(arg, "-ROWS") && i + 1 < *argc) lines = dimension(argv[++i]);
        else if (!strcmp(arg, "-V") || !strcmp(arg, "-E")) argv[keep++] = argv[i];
        else if (arg[0] != '-' && keep < 32 && me_name(arg, filenames[keep])) {
            argv[keep] = filenames[keep];
            ++keep;
        }
        else goto invalid;
    }
    if (!personality || columns < 40 || columns > 132 || lines < 12 || lines > 40)
        goto invalid;
    if (explicit_mode && !ansi() && columns > 95) {
        puts("EMACS: use at most 95 columns on an external VT52 or ADM-3A.");
        return 0;
    }
    if (cpm_bios(CPM_TERM_RAW, CPM_TERM_RAW_VERSION, 1) != 0) {
        puts("EMACS: re-stage with a kernel that supports raw terminal input.");
        return 0;
    }
    term.t_nrow = lines - 1;
    term.t_ncol = columns;
    term.t_margin = 8;
    term.t_scrsiz = columns / 2;
    eolexist = TRUE;
    revexist = ansi();
    *argc = keep;
    argv[keep] = NULL;
    return 1;
invalid:
    puts("Use EMACS [-T VT52|VT102|VT320|ADM3A] [-COLS 40..132] [-ROWS 12..40] [FILE]");
    return 0;
}

int spawn(int f, int n)
{
    (void)f;
    (void)n;
    mlwrite("Shell commands are unavailable on CP/M");
    return FALSE;
}

int spawncli(int f, int n) { return spawn(f, n); }
