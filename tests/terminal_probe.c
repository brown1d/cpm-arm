/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../apps/arm/utility.h"
#include "../cpm/terminal_abi.h"

static void output(const char *s)
{
    while (*s) bios_call(4, (unsigned char)*s++, 0);
}

static bool matches(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static bool cell(unsigned row, unsigned col, unsigned glyph, unsigned attributes)
{
    return bios_call(CPM_TERM_CELL, row, col) == (glyph | (attributes << 16));
}

static bool display(unsigned mode)
{
    if (mode == CPM_TERM_ADM3A) {
        output("\032\033=!\042AB\013\010X");
        return cell(1, 2, 'A', 0) && cell(1, 3, 'B', 0) && cell(0, 3, 'X', 0) &&
               bios_call(CPM_TERM_CURSOR, 0, 0) == 0x10004;
    }
    if (mode == CPM_TERM_VT52) {
        output("\033H\033J\033Y!\042AB\033D\033KX");
        return cell(1, 2, 'A', 0) && cell(1, 3, 'X', 0) &&
               bios_call(CPM_TERM_CURSOR, 0, 0) == 0x10104;
    }
    output("\033[2J\033[2;3H\033[4;7mAB\033[0m\033[2;3H\033[@X");
    if (mode == CPM_TERM_VT320) output("\2332;5H\233X");
    return cell(1, 2, 'X', 0) && cell(1, 3, 'A', CPM_TERM_UNDERLINE | CPM_TERM_REVERSE) &&
           (mode == CPM_TERM_VT320 ? cell(1, 4, ' ', 0) : cell(1, 4, 'B', CPM_TERM_UNDERLINE | CPM_TERM_REVERSE)) &&
           bios_call(CPM_TERM_CURSOR, 0, 0) == (mode == CPM_TERM_VT320 ? 0x10104 : 0x10103);
}

static bool compare_reply(void *page, const char *text, bool cooked)
{
    typedef unsigned (*call)(unsigned short, unsigned);
    call bdos = *(call *)((unsigned char *)page + 0x28);
    while (*text) {
        if (!bios_call(2, 0, 0)) return false;
        unsigned actual = cooked ? bdos(1, 0) : bios_call(3, 0, 0);
        if (actual != (unsigned char)*text++) return false;
    }
    return !bios_call(2, 0, 0);
}

void app_main(void *page)
{
    const char *args = skip_spaces(utility_start(page));
    bool local = matches(args, "LOCAL");
    bool screen = matches(args, "SCREEN");
    unsigned info = bios_call(CPM_TERM_INFO, 0, 0);
    unsigned mode = info >> 16 & 255;
    if ((info >> 24) != 1 || bios_call(CPM_TERM_SET, 1, 0) != CPM_TERM_ERROR ||
        bios_call(CPM_TERM_CELL, 255, 255) != CPM_TERM_ERROR || !display(mode)) {
        report("TERMTEST", "FAIL modeled screen or service bounds");
        return;
    }

    if (screen && mode == CPM_TERM_VT320) {
        unsigned color = bios_call(CPM_TERM_COLOR, CPM_TERM_COLOR_VERSION, 0);
        if (color != CPM_TERM_WHITE || bios_call(CPM_TERM_COLOR, 0, CPM_TERM_AMBER) != CPM_TERM_ERROR ||
            bios_call(CPM_TERM_COLOR, CPM_TERM_COLOR_VERSION, 255) != CPM_TERM_ERROR) {
            report("TERMTEST", "FAIL color service bounds");
            return;
        }
        output("\033[2J\033[H\033[7m \033[0m M\033[1mM\033[0;4m \033[0;8mM\033[0m");
        const char *const markers[] = {"SCREEN READY", "SCREEN AMBER", "SCREEN GREEN"};
        for (unsigned index = 0; index < 3; ++index) {
            unsigned selected = CPM_TERM_WHITE + index;
            if (bios_call(CPM_TERM_COLOR, CPM_TERM_COLOR_VERSION, selected) != selected ||
                !cell(0, 0, ' ', CPM_TERM_REVERSE) || !cell(0, 2, 'M', 0) ||
                !cell(0, 3, 'M', CPM_TERM_BOLD) || !cell(0, 4, ' ', CPM_TERM_UNDERLINE) ||
                !cell(0, 5, 'M', CPM_TERM_HIDDEN)) {
                report("TERMTEST", "FAIL color switch changed cells");
                return;
            }
            output("\033[5;1H");
            output(markers[index]);
            output("\033[K\033[2;1H");
            (void)bios_call(3, 0, 0);
        }
        return;
    }
    if (mode == CPM_TERM_VT320) output("\033 G\233c");
    else if (mode != CPM_TERM_ADM3A) output(mode == CPM_TERM_VT52 ? "\033Z" : "\033[c");

    if (local) {
        const char *reply = mode == CPM_TERM_VT52 ? "\033/K" : mode == CPM_TERM_VT102 ? "\033[?6c" :
                            mode == CPM_TERM_VT320 ? "\233?63;14c" : "";
        // A BDOS/CCP output path must leave the queued terminal reply untouched.
        typedef unsigned (*call)(unsigned short, unsigned);
        call bdos = *(call *)((unsigned char *)page + 0x28);
        bdos(2, '.');
        if (!compare_reply(page, reply, true)) {
            report("TERMTEST", "FAIL terminal reply");
            return;
        }
        output("\r\nLOCAL KEYS\r\n");
        const char *expected = mode == CPM_TERM_VT52 ? "\033A" :
                               mode == CPM_TERM_VT102 ? "\033[A" :
                               mode == CPM_TERM_VT320 ? "\233A" : "\013";
        while (*expected)
            if (bios_call(3, 0, 0) != (unsigned char)*expected++) {
                report("TERMTEST", "FAIL cursor key");
                return;
            }

        if (mode == CPM_TERM_VT52 || mode == CPM_TERM_VT102 || mode == CPM_TERM_VT320) {
            output("\033=LOCAL KEYPAD\r\n");
            expected = mode == CPM_TERM_VT52 ? "\033?q" :
                       mode == CPM_TERM_VT102 ? "\033Oq" : "\217q";
            while (*expected)
                if (bios_call(3, 0, 0) != (unsigned char)*expected++) {
                    report("TERMTEST", "FAIL keypad key");
                    return;
                }
            output("\033>");
        }
    } else if (bios_call(2, 0, 0)) {
        report("TERMTEST", "FAIL local reply on UART session");
        return;
    }
    output("\r\nTERMTEST PASS\r\n");
}
