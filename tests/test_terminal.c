/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../bios/record_disk.h"
#include "../bios/terminal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static cpm_terminal t;
static cpm_terminal_cell gold[TERM_MAX_ROWS][TERM_MAX_COLUMNS];

static void bytes(const char *s)
{
    while (*s) cpm_terminal_feed(&t, (unsigned char)*s++);
}

static void grid_blank(void)
{
    for (unsigned y = 0; y < t.rows; ++y)
        for (unsigned x = 0; x < t.columns; ++x)
            gold[y][x] = (cpm_terminal_cell){' ', 0};
}

static void exact(unsigned row, unsigned column)
{
    if (t.x != column || t.y != row)
        fprintf(stderr, "mode %u %ux%u cursor %u,%u, expected %u,%u\n",
                t.mode, t.columns, t.rows, t.y, t.x, row, column);
    assert(t.x == column && t.y == row);
    for (unsigned y = 0; y < t.rows; ++y) {
        for (unsigned x = 0; x < t.columns; ++x) {
            assert(t.cells[y][x].glyph == gold[y][x].glyph);
            assert(t.cells[y][x].attributes == gold[y][x].attributes);
        }
    }
}

static void response(const char *expected)
{
    while (*expected) assert(cpm_terminal_reply(&t) == (unsigned char)*expected++);
    assert(cpm_terminal_reply(&t) == -1);
}

static void key(enum cpm_terminal_key k, const char *expected)
{
    char text[8];
    assert(cpm_terminal_encode(cpm_terminal_key_flags(&t), k, text) == strlen(expected));
    assert(!strcmp(text, expected));
}

static void cursor(unsigned row, unsigned column)
{
    if (t.mode == CPM_TERM_VT52 || t.mode == CPM_TERM_ADM3A) {
        const char seq[] = {27, t.mode == CPM_TERM_VT52 ? 'Y' : '=',
                            (char)(32 + row), (char)(32 + column), 0};
        bytes(seq);
    } else {
        char seq[24];
        snprintf(seq, sizeof seq, "\033[%u;%uH", row + 1, column + 1);
        bytes(seq);
    }
}

static void ansi_mode(unsigned mode)
{
    bytes("\033[2;3H\033[1;4;7mAB\0337\033[0m\033[3;1Habcde"
          "\033[3;2H\033[2@X\033[3;4H\033[2P");
    gold[1][2] = (cpm_terminal_cell){'A', CPM_TERM_BOLD | CPM_TERM_UNDERLINE | CPM_TERM_REVERSE};
    gold[1][3] = (cpm_terminal_cell){'B', CPM_TERM_BOLD | CPM_TERM_UNDERLINE | CPM_TERM_REVERSE};
    const char *line = "aX de";
    for (unsigned i = 0; line[i]; ++i) gold[2][i].glyph = line[i];
    exact(2, 3);
    bytes("\0338\033)0\016q\017\033[6n\033[5n\033[c");
    gold[1][4] = (cpm_terminal_cell){0x2500, CPM_TERM_BOLD | CPM_TERM_UNDERLINE | CPM_TERM_REVERSE};
    exact(1, 5);
    response(mode == CPM_TERM_VT320 ? "\033[2;6R\033[0n\033[?63;14c" : "\033[2;6R\033[0n\033[?6c");
    key(TERM_UP, "\033[A");
    key(TERM_F1, "\033OP");
    bytes("\033[?1h\033=");
    key(TERM_LEFT, "\033OD");
    key(TERM_KP2, "\033Or");
    if (mode == CPM_TERM_VT320) {
        bytes("\033 G\2332;4H\2336n");
        exact(1, 3);
        response("\2332;4R");
        key(TERM_LEFT, "\217D");
        key(TERM_F6, "\23317~");
        key(TERM_DELETE, "\2333~");
        bytes("\033 F");
        key(TERM_UP, "\033OA");
    } else {
        bytes("\033[?2l\033Z");
        response("\033/Z");
        key(TERM_UP, "\033A");
        bytes("\033<");
        key(TERM_UP, "\033OA");
    }

    bytes("\033c\033[2;4r\033[?6h\033[1;1HT\033[3;1HZ\n");
    grid_blank();
    gold[2][0].glyph = 'Z';
    exact(3, 1);
    bytes("\033[?3h"); // column mode does not resize or clear the fixed grid
    exact(3, 1);
}

static void legacy_mode(unsigned mode)
{
    cursor(1, 2);
    bytes("AB");
    gold[1][2].glyph = 'A';
    gold[1][3].glyph = 'B';
    exact(1, 4);
    if (mode == CPM_TERM_VT52) {
        bytes("\033D\033K\033Ff\033G\033Z\033=");
        gold[1][3].glyph = 0x00b0;
        exact(1, 4);
        response("\033/K");
        key(TERM_UP, "\033A");
        key(TERM_KP2, "\033?r");
        key(TERM_F1, "\033P");
        bytes("\033H\033J");
    } else {
        bytes("\013\010\014Z\036");
        gold[0][4].glyph = 'Z';
        exact(0, 0);
        key(TERM_DOWN, "\012");
        key(TERM_LEFT, "\010");
        key(TERM_HOME, "\036");
        key(TERM_F1, "");
        response("");
        bytes("\032");
    }
    grid_blank();
    exact(0, 0);
}

static void boundary(unsigned mode, unsigned columns, unsigned rows)
{
    assert(cpm_terminal_select(&t, mode));
    grid_blank();
    cursor(rows - 1, columns - 1);
    bytes("XY");
    if (mode == CPM_TERM_VT52) {
        gold[rows - 1][columns - 1].glyph = 'Y';
        exact(rows - 1, columns - 1);
        bytes("\n");
        gold[rows - 1][columns - 1].glyph = ' ';
        gold[rows - 2][columns - 1].glyph = 'Y';
        exact(rows - 1, columns - 1);
    } else {
        gold[rows - 2][columns - 1].glyph = 'X';
        gold[rows - 1][0].glyph = 'Y';
        exact(rows - 1, 1);
    }
    for (unsigned y = 0; y < rows; ++y) {
        t.dirty_first[y] = columns;
        t.dirty_end[y] = 0;
    }
    cpm_terminal_redraw(&t);
    for (unsigned y = 0; y < rows; ++y)
        assert(t.dirty_first[y] == 0 && t.dirty_end[y] == columns);
    bytes("\007\r\t\b");
    assert(t.bell == 1 && t.x == 7);
    bytes("\033[12");  // switch while parser is waiting for a terminator
    assert(cpm_terminal_select(&t, CPM_TERM_VT102));
    assert(t.columns == columns && t.rows == rows);
    grid_blank();
    bytes("x");
    gold[0][0].glyph = 'x';
    exact(0, 1);
    bytes("\033[");
    for (unsigned i = 0; i < 250; ++i) bytes("9");
    bytes("H\033[1;2;3;4;5;6;7;8;9J\033]ignored\033\\Z");
    gold[0][1].glyph = 'Z';
    exact(0, 2);
    bytes("\033]unterminated\033[1;3H!");
    gold[0][2].glyph = '!';
    exact(0, 3);
    if (columns > 95) {
        assert(cpm_terminal_select(&t, CPM_TERM_ADM3A));
        cursor(0, 95);
        grid_blank();
        exact(0, 95);
    }
}

static cpm_disk_result open_mock(void *ctx, unsigned drive, const char *path, int ro,
                                 uint64_t *size, int *protected)
{
    unsigned *calls = ctx;
    assert(drive < 2 && !strcmp(path, drive ? "/B.DSK" : "/A.DSK"));
    ++*calls;
    *size = CPM_DISK_IMAGE_BYTES;
    *protected = ro;
    return CPM_DISK_OK;
}

static void color_switch(void)
{
    assert(cpm_terminal_init(&t, CPM_TERM_VT102, 80, 24));
    bytes("\033[2;20r\033[2;3H\033[1;4;7mAB\033[0m\033[c\033[4;");
    static cpm_terminal expected;
    memcpy(&expected, &t, sizeof t);
    for (unsigned color = CPM_TERM_AMBER; color <= CPM_TERM_GREEN; ++color) {
        assert(cpm_terminal_select_color(&t, color));
        expected.color = color;
        for (unsigned row = 0; row < t.rows; ++row) {
            expected.dirty_first[row] = 0;
            expected.dirty_end[row] = t.columns;
        }
        assert(!memcmp(&t, &expected, sizeof t));
    }
    assert(!cpm_terminal_select_color(&t, 0));
    assert(!cpm_terminal_select_color(&t, 255));
    assert(!memcmp(&t, &expected, sizeof t));
    bytes("8HX");
    assert(t.cells[3][7].glyph == 'X');
    response("\033[?6c");
    assert(cpm_terminal_select(&t, CPM_TERM_ADM3A));
    assert(t.color == CPM_TERM_GREEN && t.columns == 80 && t.rows == 24);
}

static void configurations(void)
{
    static const struct {
        const char *ini;
        unsigned mode, columns, rows, warnings, drives, transfer, color;
    } cases[] = {
        {"[drives]\nA=/A.DSK\n", CPM_TERM_VT102, 80, 25, 0, 1, 0, CPM_TERM_WHITE},
        {"[console]\nterminal=adm-3a\ncolumns=100\nrows = 24\ncolor= aMbEr\n[drives]\na=/A.DSK\nB=/B.DSK\n",
         CPM_TERM_ADM3A, 100, 24, 0, 2, 0, CPM_TERM_AMBER},
        {"[drives]\nA=/A.DSK\n[console]\nterminal=BAD\ncolumns=99999999\nrows=24\nunknown=foo\ncolor=purple\n",
         CPM_TERM_VT102, 80, 24, TERM_CFG_MODE | TERM_CFG_COLUMNS | TERM_CFG_UNKNOWN | TERM_CFG_COLOR,
         1, 0, CPM_TERM_WHITE},
        {"[drives]\nA=/A.DSK\n[console]\nterminal=VT52\nrows=24\nrows=25\ncolumns=79\ncolor=WHITE\ncolor=AMBER\n",
         CPM_TERM_VT52, 79, 25, TERM_CFG_ROWS | TERM_CFG_COLOR, 1, 0, CPM_TERM_WHITE},
        {"[drives]\nA=/A.DSK\n[console]\nUART = Transfer\ncolor=green\n", CPM_TERM_VT102, 80, 25, 0, 1, 1, CPM_TERM_GREEN},
        {"[drives]\nA=/A.DSK\n[console]\nuart=transfer\nuart=transfer\n",
         CPM_TERM_VT102, 80, 25, TERM_CFG_UART, 1, 0, CPM_TERM_WHITE},
    };
    cpm_disk_backend backend = {.open = open_mock};
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        cpm_disk_set disks = {0};
        cpm_terminal_config config;
        unsigned calls = 0;
        assert(cpm_disks_open_config(&disks, &backend, &calls, cases[i].ini,
              strlen(cases[i].ini), 0, &config) == CPM_DISK_OK);
        assert(calls == cases[i].drives && disks.open_mask == (1u << calls) - 1);
        assert(config.mode == cases[i].mode && config.columns == cases[i].columns &&
               config.rows == cases[i].rows && config.warnings == cases[i].warnings &&
               config.uart_transfer == cases[i].transfer && config.color == cases[i].color);
    }
}

int main(void)
{
    static const unsigned sizes[][2] = {{80, 25}, {80, 24}, {100, 30}, {40, 12}, {132, 40}};
    for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i) {
        for (unsigned mode = CPM_TERM_VT102; mode <= CPM_TERM_ADM3A; ++mode) {
            assert(cpm_terminal_init(&t, mode, sizes[i][0], sizes[i][1]));
            grid_blank();
            if (mode == CPM_TERM_VT102 || mode == CPM_TERM_VT320) ansi_mode(mode);
            else legacy_mode(mode);
            boundary(mode, sizes[i][0], sizes[i][1]);
        }
    }

    assert(!cpm_terminal_init(&t, CPM_TERM_VT52, 0, 25));
    configurations();
    color_switch();
    puts("PASS terminal grids, attributes, editing, replies, keys and independent configuration");
    return 0;
}
