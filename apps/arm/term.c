/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "utility.h"
#include "../../cpm/terminal_abi.h"

static const char *const modes[] = {"", "VT102", "VT52", "VT320", "ADM3A"};

static bool same(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static void number(unsigned n)
{
    if (n >= 10) number(n / 10);
    put_char('0' + n % 10);
}

void app_main(void *page)
{
    const char *arg = skip_spaces(utility_start(page));
    unsigned info = bios_call(CPM_TERM_INFO, 0, 0);
    if ((info >> 24) != CPM_TERM_ABI_VERSION) {
        report("TERM", "terminal service unavailable");
        return;
    }

    if (*arg) {
        unsigned mode = CPM_TERM_VT102;
        while (mode <= CPM_TERM_ADM3A && !same(arg, modes[mode])) ++mode;
        if (same(arg, "ADM-3A")) mode = CPM_TERM_ADM3A;
        if (mode > CPM_TERM_ADM3A) {
            report("TERM", "use TERM [VT102|VT52|VT320|ADM3A]");
            return;
        }
        if (bios_call(CPM_TERM_SET, CPM_TERM_ABI_VERSION, mode)) {
            report("TERM", "mode change failed");
            return;
        }
        info = bios_call(CPM_TERM_INFO, 0, 0);
    }

    unsigned mode = (info >> 16) & 255;
    if (mode < CPM_TERM_VT102 || mode > CPM_TERM_ADM3A) {
        report("TERM", "invalid terminal state");
        return;
    }
    say(modes[mode]);
    put_char(' ');
    number((info >> 8) & 255);
    put_char('x');
    number(info & 255);
    say("\r\n");
}
