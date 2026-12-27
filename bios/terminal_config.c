/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "terminal.h"

static bool equals(const char *p, size_t n, const char *word)
{
    while (n && *word) {
        char c = *p++;
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (c != *word++) return false;
        --n;
    }
    return !n && !*word;
}

void cpm_terminal_defaults(cpm_terminal_config *config)
{
    *config = (cpm_terminal_config){
        .mode = CPM_TERM_VT102, .columns = TERM_DEFAULT_COLUMNS,
        .rows = TERM_DEFAULT_ROWS, .color = CPM_TERM_WHITE
    };
}

unsigned cpm_terminal_mode(const char *text, size_t size)
{
    if (equals(text, size, "VT102")) return CPM_TERM_VT102;
    if (equals(text, size, "VT52")) return CPM_TERM_VT52;
    if (equals(text, size, "VT320")) return CPM_TERM_VT320;
    if (equals(text, size, "ADM3A") || equals(text, size, "ADM-3A")) return CPM_TERM_ADM3A;
    return 0;
}

static unsigned color_id(const char *text, size_t size)
{
    if (equals(text, size, "WHITE")) return CPM_TERM_WHITE;
    if (equals(text, size, "AMBER")) return CPM_TERM_AMBER;
    if (equals(text, size, "GREEN")) return CPM_TERM_GREEN;
    return 0;
}

static bool space(char c) { return c == ' ' || c == '\t' || c == '\r'; }

static unsigned dimension(const char *p, const char *end, unsigned low, unsigned high)
{
    unsigned n = 0;
    while (p < end) {
        if (*p < '0' || *p > '9') return 0;
        n = 10 * n + (*p++ - '0');
        if (n > high) return 0;
    }
    return n >= low ? n : 0;
}

void cpm_terminal_config_line(cpm_terminal_config *c, const char *start, const char *end,
                              unsigned *seen)
{
    const char *key_end = start;
    while (key_end < end && *key_end != '=') ++key_end;
    const char *value = key_end;
    if (value < end) ++value;
    while (value < end && space(*value)) ++value;
    while (key_end > start && space(key_end[-1])) --key_end;

    unsigned field;
    unsigned fallback;
    unsigned setting;
    uint8_t *target;
    size_t length = key_end - start;
    if (equals(start, length, "TERMINAL")) {
        field = TERM_CFG_MODE;
        fallback = CPM_TERM_VT102;
        target = &c->mode;
        setting = cpm_terminal_mode(value, end - value);
    } else if (equals(start, length, "COLUMNS")) {
        field = TERM_CFG_COLUMNS;
        fallback = TERM_DEFAULT_COLUMNS;
        target = &c->columns;
        setting = dimension(value, end, TERM_MIN_COLUMNS, TERM_MAX_COLUMNS);
    } else if (equals(start, length, "ROWS")) {
        field = TERM_CFG_ROWS;
        fallback = TERM_DEFAULT_ROWS;
        target = &c->rows;
        setting = dimension(value, end, TERM_MIN_ROWS, TERM_MAX_ROWS);
    } else if (equals(start, length, "COLOR")) {
        field = TERM_CFG_COLOR;
        fallback = CPM_TERM_WHITE;
        target = &c->color;
        setting = color_id(value, end - value);
    } else if (equals(start, length, "UART")) {
        field = TERM_CFG_UART;
        fallback = 0;
        target = &c->uart_transfer;
        setting = equals(value, end - value, "TRANSFER");
        if (!setting && !(*seen & field) && equals(value, end - value, "CONSOLE")) {
            *seen |= field;
            return;
        }
    } else {
        c->warnings |= TERM_CFG_UNKNOWN;
        return;
    }
    if (!setting || (*seen & field)) {
        c->warnings |= field;
        *target = fallback;
    } else {
        *target = setting;
    }
    *seen |= field;
}
