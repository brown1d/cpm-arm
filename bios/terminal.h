/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_TERMINAL_H
#define CPM_TERMINAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../cpm/terminal_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    TERM_DEFAULT_COLUMNS = 80, TERM_DEFAULT_ROWS = 25,
    TERM_MIN_COLUMNS = 40, TERM_MAX_COLUMNS = 132,
    TERM_MIN_ROWS = 12, TERM_MAX_ROWS = 40,
    TERM_REPLY_CAPACITY = 64, TERM_MAX_PARAMS = 8, TERM_MAX_SEQUENCE = 64,
    TERM_CFG_MODE = 1, TERM_CFG_COLUMNS = 2, TERM_CFG_ROWS = 4, TERM_CFG_UNKNOWN = 8,
    TERM_CFG_UART = 16, TERM_CFG_COLOR = 32
};

typedef struct {
    uint8_t mode, columns, rows, warnings, uart_transfer, color;
} cpm_terminal_config;

typedef struct {
    uint16_t glyph;
    uint8_t attributes;
} cpm_terminal_cell;

typedef struct {
    uint8_t x, y, attributes, g0, g1;
    bool shift, origin, wrap_pending;
} cpm_terminal_saved;

typedef struct {
    cpm_terminal_cell cells[TERM_MAX_ROWS][TERM_MAX_COLUMNS];
    uint8_t dirty_first[TERM_MAX_ROWS], dirty_end[TERM_MAX_ROWS];
    bool tabs[TERM_MAX_COLUMNS];
    cpm_terminal_saved saved;
    uint16_t params[TERM_MAX_PARAMS];
    unsigned sequence, count, bell;
    uint8_t mode, columns, rows, color, x, y, top, bottom, attributes;
    uint8_t state, intermediate, prefix, address_row, g0, g1;
    uint8_t reply[TERM_REPLY_CAPACITY], reply_head, reply_size;
    bool shift, wrap, wrap_pending, origin, insert, newline, reverse;
    bool cursor_visible, application_cursor, application_keypad, c1, vt52, string_escape;
} cpm_terminal;

enum cpm_terminal_key {
    TERM_UP, TERM_DOWN, TERM_LEFT, TERM_RIGHT, TERM_HOME, TERM_END,
    TERM_INSERT, TERM_DELETE, TERM_PREVIOUS, TERM_NEXT,
    TERM_F1, TERM_F2, TERM_F3, TERM_F4, TERM_F5, TERM_F6,
    TERM_F7, TERM_F8, TERM_F9, TERM_F10, TERM_F11, TERM_F12,
    TERM_KP0, TERM_KP1, TERM_KP2, TERM_KP3, TERM_KP4, TERM_KP5,
    TERM_KP6, TERM_KP7, TERM_KP8, TERM_KP9, TERM_KP_MINUS,
    TERM_KP_COMMA, TERM_KP_DOT, TERM_KP_ENTER, TERM_KP_PLUS,
    TERM_KP_DIVIDE, TERM_KP_MULTIPLY
};

void cpm_terminal_defaults(cpm_terminal_config *);
unsigned cpm_terminal_mode(const char *, size_t);
void cpm_terminal_config_line(cpm_terminal_config *, const char *, const char *, unsigned *);
bool cpm_terminal_init(cpm_terminal *, unsigned mode, unsigned columns, unsigned rows);
bool cpm_terminal_select(cpm_terminal *, unsigned mode);
bool cpm_terminal_select_color(cpm_terminal *, unsigned color);
void cpm_terminal_feed(cpm_terminal *, unsigned char);
void cpm_terminal_redraw(cpm_terminal *);
int cpm_terminal_reply(cpm_terminal *);
void cpm_terminal_discard_replies(cpm_terminal *);
unsigned cpm_terminal_key_flags(const cpm_terminal *);
size_t cpm_terminal_encode(unsigned flags, enum cpm_terminal_key, char bytes[8]);

#ifdef __cplusplus
}
#endif
#endif
