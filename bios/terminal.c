/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "terminal.h"
#include <string.h>

enum parser_state {
    GROUND, ESCAPE, ESC_INTERMEDIATE, CSI, ADDRESS_ROW, ADDRESS_COLUMN, STRING, DISCARD_CSI
};
enum charset { ASCII, GRAPHICS, UK, VT52_GRAPHICS };

static bool ansi(const cpm_terminal *t)
{
    return !t->vt52 && (t->mode == CPM_TERM_VT102 || t->mode == CPM_TERM_VT320);
}

static void invalidate(cpm_terminal *t, unsigned y, unsigned first, unsigned end)
{
    if (first < t->dirty_first[y]) t->dirty_first[y] = first;
    if (end > t->dirty_end[y]) t->dirty_end[y] = end;
}

void cpm_terminal_redraw(cpm_terminal *t)
{
    for (unsigned y = 0; y < t->rows; ++y)
        invalidate(t, y, 0, t->columns);
}

static void clear_row(cpm_terminal *t, unsigned row, unsigned first, unsigned end)
{
    for (unsigned x = first; x < end; ++x)
        t->cells[row][x] = (cpm_terminal_cell){' ', 0};
    invalidate(t, row, first, end);
}

static void clear(cpm_terminal *t, unsigned first, unsigned end)
{
    for (unsigned y = first; y < end; ++y) clear_row(t, y, 0, t->columns);
}

static unsigned minimum(unsigned a, unsigned b) { return a < b ? a : b; }
static unsigned minus(unsigned a, unsigned b) { return a > b ? a - b : 0; }

static void scroll(cpm_terminal *t, unsigned top, unsigned bottom, unsigned count, bool down)
{
    unsigned height = bottom - top + 1;
    count = minimum(count, height);
    unsigned lines = height - count;
    if (down) {
        for (unsigned n = lines; n; --n)
            memcpy(t->cells[top + n - 1 + count], t->cells[top + n - 1],
                   t->columns * sizeof(cpm_terminal_cell));
        clear(t, top, top + count);
    } else {
        for (unsigned n = 0; n < lines; ++n)
            memcpy(t->cells[top + n], t->cells[top + n + count],
                   t->columns * sizeof(cpm_terminal_cell));
        clear(t, bottom + 1 - count, bottom + 1);
    }
    for (unsigned y = top; y <= bottom; ++y) invalidate(t, y, 0, t->columns);
}

static void move(cpm_terminal *t, unsigned y, unsigned x)
{
    t->x = minimum(x, t->columns - 1);
    t->y = minimum(y, t->rows - 1);
    t->wrap_pending = false;
}

static void home(cpm_terminal *t) { move(t, t->origin ? t->top : 0, 0); }

static void index_line(cpm_terminal *t, bool reverse)
{
    t->wrap_pending = false;
    if (reverse) {
        if (t->y == t->top) scroll(t, t->top, t->bottom, 1, true);
        else if (t->y) --t->y;
    } else {
        if (t->y == t->bottom) scroll(t, t->top, t->bottom, 1, false);
        else if (t->y + 1 < t->rows) ++t->y;
    }
}

static void save(cpm_terminal *t)
{
    t->saved = (cpm_terminal_saved){t->x, t->y, t->attributes, t->g0, t->g1,
                                    t->shift, t->origin, t->wrap_pending};
}

static void restore(cpm_terminal *t)
{
    move(t, t->saved.y, t->saved.x);
    t->attributes = t->saved.attributes;
    t->g0 = t->saved.g0;
    t->g1 = t->saved.g1;
    t->shift = t->saved.shift;
    t->origin = t->saved.origin;
    t->wrap_pending = t->saved.wrap_pending;
}

void cpm_terminal_discard_replies(cpm_terminal *t)
{
    t->reply_head = t->reply_size = 0;
}

static void reset(cpm_terminal *t)
{
    t->state = GROUND;
    t->count = t->sequence = t->intermediate = t->prefix = t->attributes = 0;
    t->top = 0;
    t->bottom = t->rows - 1;
    t->g0 = t->g1 = ASCII;
    t->shift = t->origin = t->insert = t->newline = t->reverse = false;
    t->application_cursor = t->application_keypad = t->c1 = t->vt52 = false;
    t->wrap = t->mode != CPM_TERM_VT52;
    t->cursor_visible = true;
    t->string_escape = false;
    cpm_terminal_discard_replies(t);
    home(t);
    save(t);
    for (unsigned x = 0; x < t->columns; ++x) t->tabs[x] = x && x % 8 == 0;
    clear(t, 0, t->rows);
}

bool cpm_terminal_select(cpm_terminal *t, unsigned mode)
{
    if (mode < CPM_TERM_VT102 || mode > CPM_TERM_ADM3A) return false;
    t->mode = mode;
    reset(t);
    return true;
}

bool cpm_terminal_select_color(cpm_terminal *t, unsigned color)
{
    if (color < CPM_TERM_WHITE || color > CPM_TERM_GREEN) return false;
    if (color != t->color) {
        t->color = color;
        cpm_terminal_redraw(t);
    }
    return true;
}

bool cpm_terminal_init(cpm_terminal *t, unsigned mode, unsigned columns, unsigned rows)
{
    if (columns < TERM_MIN_COLUMNS || columns > TERM_MAX_COLUMNS ||
        rows < TERM_MIN_ROWS || rows > TERM_MAX_ROWS ||
        mode < CPM_TERM_VT102 || mode > CPM_TERM_ADM3A) return false;
    memset(t, 0, sizeof *t);
    t->columns = columns;
    t->rows = rows;
    t->color = CPM_TERM_WHITE;
    return cpm_terminal_select(t, mode);
}

static void reply(cpm_terminal *t, const char *bytes, unsigned count)
{
    if (count > TERM_REPLY_CAPACITY - t->reply_size) return;
    for (unsigned n = 0; n < count; ++n) {
        t->reply[(t->reply_head + t->reply_size) % TERM_REPLY_CAPACITY] = bytes[n];
        ++t->reply_size;
    }
}

int cpm_terminal_reply(cpm_terminal *t)
{
    if (!t->reply_size) return -1;
    int byte = t->reply[t->reply_head];
    t->reply_head = (t->reply_head + 1) % TERM_REPLY_CAPACITY;
    --t->reply_size;
    return byte;
}

static void csi_reply(cpm_terminal *t, const char *suffix)
{
    char bytes[16];
    unsigned n = 0;
    if (t->c1) bytes[n++] = (char)0x9b;
    else { bytes[n++] = '\033'; bytes[n++] = '['; }
    while (*suffix && n < sizeof bytes) bytes[n++] = *suffix++;
    if (!*suffix) reply(t, bytes, n);
}

static unsigned decimal(char *p, unsigned value)
{
    if (value >= 10) {
        *p = '0' + value / 10;
        p[1] = '0' + value % 10;
        return 2;
    }
    *p = '0' + value;
    return 1;
}

static char *append_position(char *p, unsigned value)
{
    if (value >= 100) {
        *p++ = '0' + value / 100;
        *p++ = '0' + value / 10 % 10;
        *p++ = '0' + value % 10;
        return p;
    }
    return p + decimal(p, value);
}

static void status(cpm_terminal *t, unsigned code)
{
    if (code == 5) csi_reply(t, "0n");
    if (code == 6) {
        char suffix[12];
        unsigned top = t->origin ? t->top : 0;
        char *p = append_position(suffix, 1 + minus(t->y, top));
        *p++ = ';';
        p = append_position(p, t->x + 1);
        *p++ = 'R';
        *p = 0;
        csi_reply(t, suffix);
    }
}

static uint16_t glyph(cpm_terminal *t, unsigned char byte)
{
    static const uint16_t dec[] = {
        0x25c6, 0x2592, 0x2409, 0x240c, 0x240d, 0x240a, 0x00b0, 0x00b1,
        0x2424, 0x240b, 0x2518, 0x2510, 0x250c, 0x2514, 0x253c, 0x23ba,
        0x23bb, 0x2500, 0x23bc, 0x23bd, 0x251c, 0x2524, 0x2534, 0x252c,
        0x2502, 0x2264, 0x2265, 0x03c0, 0x2260, 0x00a3, 0x00b7
    };
    static const uint16_t old[] = {
        ' ', ' ', ' ', 0x2588, 0x215f, 0xe013, 0xe015, 0xe017,
        0x00b0, 0x00b1, 0x2192, 0x2026, 0x00f7, 0x2193,
        0xe020, 0xe021, 0xe022, 0xe023, 0xe024, 0xe025, 0xe026, 0xe027,
        0x2080, 0x2081, 0x2082, 0x2083, 0x2084, 0x2085, 0x2086,
        0x2087, 0x2088, 0x2089, 0x00b6
    };
    unsigned set = t->shift ? t->g1 : t->g0;
    if (set == GRAPHICS && byte >= 0x60 && byte <= 0x7e) return dec[byte - 0x60];
    if (set == VT52_GRAPHICS && byte >= 0x5e && byte <= 0x7e) return old[byte - 0x5e];
    if (set == UK && byte == '#') return 0x00a3;
    return byte;
}

static void edit_chars(cpm_terminal *t, unsigned n, bool insert)
{
    n = minimum(n, t->columns - t->x);
    cpm_terminal_cell *row = t->cells[t->y];
    unsigned count = t->columns - t->x - n;
    if (insert) {
        for (unsigned i = count; i; --i)
            row[t->x + n + i - 1] = row[t->x + i - 1];
        clear_row(t, t->y, t->x, t->x + n);
    } else {
        for (unsigned i = 0; i < count; ++i)
            row[t->x + i] = row[t->x + n + i];
        clear_row(t, t->y, t->columns - n, t->columns);
    }
    invalidate(t, t->y, t->x, t->columns);
}

static void put(cpm_terminal *t, unsigned char ch)
{
    if (t->wrap_pending) {
        t->x = 0;
        index_line(t, false);
    }
    if (t->insert) edit_chars(t, 1, true);
    t->cells[t->y][t->x] = (cpm_terminal_cell){glyph(t, ch), t->attributes};
    invalidate(t, t->y, t->x, t->x + 1);
    if (t->x + 1 < t->columns) ++t->x;
    else if (t->mode == CPM_TERM_ADM3A) {
        t->x = 0;
        index_line(t, false);
    } else t->wrap_pending = t->wrap;
}

static void erase_display(cpm_terminal *t, unsigned how)
{
    if (!how) {
        clear_row(t, t->y, t->x, t->columns);
        clear(t, t->y + 1, t->rows);
    } else if (how == 1) {
        clear(t, 0, t->y);
        clear_row(t, t->y, 0, t->x + 1);
    } else if (how == 2) clear(t, 0, t->rows);
}

static void modes(cpm_terminal *t, bool set)
{
    for (unsigned i = 0; i < t->count; ++i) {
        unsigned option = t->params[i];
        if (t->prefix == '?') {
            switch (option) {
            case 1: t->application_cursor = set; break;
            case 2:
                if (!set) { t->vt52 = true; t->c1 = false; }
                break;
            case 5: t->reverse = set; cpm_terminal_redraw(t); break;
            case 6: t->origin = set; home(t); break;
            case 7: t->wrap = set; t->wrap_pending = false; break;
            case 25:
                if (t->mode == CPM_TERM_VT320) t->cursor_visible = set;
                break;
            }
        } else if (!t->prefix) {
            if (option == 4) t->insert = set;
            if (option == 20) t->newline = set;
        }
    }
}

static void rendition(cpm_terminal *t)
{
    for (unsigned i = 0; i < t->count; ++i) {
        switch (t->params[i]) {
        case 0: t->attributes = 0; break;
        case 1: t->attributes |= CPM_TERM_BOLD; break;
        case 4: t->attributes |= CPM_TERM_UNDERLINE; break;
        case 5: t->attributes |= CPM_TERM_BLINK; break;
        case 7: t->attributes |= CPM_TERM_REVERSE; break;
        case 8: t->attributes |= CPM_TERM_HIDDEN; break;
        case 22: t->attributes &= ~CPM_TERM_BOLD; break;
        case 24: t->attributes &= ~CPM_TERM_UNDERLINE; break;
        case 25: t->attributes &= ~CPM_TERM_BLINK; break;
        case 27: t->attributes &= ~CPM_TERM_REVERSE; break;
        case 28: t->attributes &= ~CPM_TERM_HIDDEN; break;
        }
    }
}

static void execute_csi(cpm_terminal *t, unsigned char ch)
{
    unsigned p = t->params[0], q = t->params[1];
    unsigned n = p ? p : 1;
    unsigned top = t->y >= t->top && t->y <= t->bottom ? t->top : 0;
    unsigned bottom = t->y >= t->top && t->y <= t->bottom ? t->bottom : t->rows - 1;
    if (t->intermediate) {
        if (t->mode == CPM_TERM_VT320 && !t->prefix && t->intermediate == '"' && ch == 'p' &&
            (p == 62 || p == 63) && q <= 2)
            t->c1 = q != 1;
        return;
    }
    if (ch == 'h' || ch == 'l') { modes(t, ch == 'h'); return; }
    if (t->prefix) return;

    switch (ch) {
    case 'A': move(t, top + minus(t->y - top, n), t->x); break;
    case 'B': move(t, minimum(t->y + n, bottom), t->x); break;
    case 'C': move(t, t->y, t->x + n); break;
    case 'D': move(t, t->y, minus(t->x, n)); break;
    case 'H': case 'f':
        move(t, t->origin ? minimum(t->top + n - 1, t->bottom) : n - 1, q ? q - 1 : 0);
        break;
    case 'J': erase_display(t, p); break;
    case 'K':
        if (!p) clear_row(t, t->y, t->x, t->columns);
        else if (p == 1) clear_row(t, t->y, 0, t->x + 1);
        else if (p == 2) clear_row(t, t->y, 0, t->columns);
        break;
    case 'L': case 'M':
        if (t->y >= t->top && t->y <= t->bottom) scroll(t, t->y, t->bottom, n, ch == 'L');
        break;
    case '@': case 'P': edit_chars(t, n, ch == '@'); break;
    case 'X':
        if (t->mode == CPM_TERM_VT320) clear_row(t, t->y, t->x, minimum(t->x + n, t->columns));
        break;
    case 'c':
        if (!p) csi_reply(t, t->mode == CPM_TERM_VT320 ? "?63;14c" : "?6c");
        break;
    case 'g':
        if (!p) t->tabs[t->x] = false;
        else if (p == 3) memset(t->tabs, 0, sizeof t->tabs);
        break;
    case 'm': rendition(t); break;
    case 'n': status(t, p); break;
    case 'r': {
        unsigned last = q ? q : t->rows;
        if (n < last && last <= t->rows) { t->top = n - 1; t->bottom = last - 1; home(t); }
        break;
    }
    }
}

static void begin_csi(cpm_terminal *t)
{
    t->state = CSI;
    t->count = 1;
    t->prefix = t->intermediate = 0;
    memset(t->params, 0, sizeof t->params);
}

static void csi_byte(cpm_terminal *t, unsigned char ch)
{
    if (ch >= 0x40 && ch <= 0x7e) {
        if (t->state == CSI) execute_csi(t, ch);
        t->state = GROUND;
        return;
    }
    if (t->state == DISCARD_CSI) return;
    if (ch >= '0' && ch <= '9' && !t->intermediate) {
        uint16_t *p = &t->params[t->count - 1];
        *p = minimum(*p * 10 + ch - '0', 999);
    } else if (ch == ';' && !t->intermediate && t->count < TERM_MAX_PARAMS) ++t->count;
    else if (ch == '?' && t->sequence == 2 && !t->prefix) t->prefix = ch;
    else if (ch >= 0x20 && ch <= 0x2f && !t->intermediate) t->intermediate = ch;
    else t->state = DISCARD_CSI;
}

static void escape_byte(cpm_terminal *t, unsigned char ch)
{
    t->state = GROUND;
    if (t->mode == CPM_TERM_ADM3A) {
        if (ch == '=') t->state = ADDRESS_ROW;
    } else if (!ansi(t)) {
        switch (ch) {
        case 'A': move(t, minus(t->y, 1), t->x); break;
        case 'B': move(t, t->y + 1, t->x); break;
        case 'C': move(t, t->y, t->x + 1); break;
        case 'D': move(t, t->y, minus(t->x, 1)); break;
        case 'F': t->g0 = t->mode == CPM_TERM_VT52 ? VT52_GRAPHICS : GRAPHICS; break;
        case 'G': t->g0 = ASCII; break;
        case 'H': home(t); break;
        case 'I': index_line(t, true); break;
        case 'J': erase_display(t, 0); break;
        case 'K': clear_row(t, t->y, t->x, t->columns); break;
        case 'Y': t->state = ADDRESS_ROW; break;
        case 'Z': reply(t, t->mode == CPM_TERM_VT52 ? "\033/K" : "\033/Z", 3); break;
        case '=': t->application_keypad = true; break;
        case '>': t->application_keypad = false; break;
        case '<': t->vt52 = false; break;
        }
    } else {
        switch (ch) {
        case '[': begin_csi(t); break;
        case '(': case ')': case ' ': case '#':
            t->intermediate = ch; t->state = ESC_INTERMEDIATE; break;
        case ']': case 'P': case '^': case '_':
            t->state = STRING; t->string_escape = false; break;
        case '7': save(t); break;
        case '8': restore(t); break;
        case 'D': index_line(t, false); break;
        case 'E': t->x = 0; index_line(t, false); break;
        case 'H': t->tabs[t->x] = true; break;
        case 'M': index_line(t, true); break;
        case '=': t->application_keypad = true; break;
        case '>': t->application_keypad = false; break;
        case 'Z': csi_reply(t, t->mode == CPM_TERM_VT320 ? "?63;14c" : "?6c"); break;
        case 'c': reset(t); break;
        }
    }
}

static void escape_suffix(cpm_terminal *t, unsigned char ch)
{
    unsigned set = ch == '0' ? GRAPHICS : ch == 'A' ? UK : ASCII;
    if (t->intermediate == '(' && (ch == '0' || ch == 'A' || ch == 'B')) t->g0 = set;
    if (t->intermediate == ')' && (ch == '0' || ch == 'A' || ch == 'B')) t->g1 = set;
    if (t->intermediate == ' ' && t->mode == CPM_TERM_VT320 && (ch == 'F' || ch == 'G'))
        t->c1 = ch == 'G';
    if (t->intermediate == '#' && ch == '8') {
        for (unsigned y = 0; y < t->rows; ++y)
            for (unsigned x = 0; x < t->columns; ++x)
                t->cells[y][x] = (cpm_terminal_cell){'E', 0};
        cpm_terminal_redraw(t);
        home(t);
    }
    t->state = GROUND;
}

static bool c0(cpm_terminal *t, unsigned char ch)
{
    switch (ch) {
    case 7: ++t->bell; break;
    case 8: move(t, t->y, minus(t->x, 1)); break;
    case 9: {
        unsigned x = t->x + 1;
        while (x < t->columns && !t->tabs[x]) ++x;
        move(t, t->y, x);
        break;
    }
    case 10:
        if (t->newline) t->x = 0;
        index_line(t, false);
        break;
    case 11: case 12:
        if (t->mode == CPM_TERM_ADM3A)
            move(t, ch == 11 ? minus(t->y, 1) : t->y, t->x + (ch == 12));
        else if (ansi(t)) index_line(t, false);
        break;
    case 13: move(t, t->y, 0); break;
    case 14: case 15: if (ansi(t)) t->shift = ch == 14; break;
    case 24: case 26:
        t->state = GROUND;
        if (ch == 26 && t->mode == CPM_TERM_ADM3A) { clear(t, 0, t->rows); home(t); }
        break;
    case 27: t->state = ESCAPE; t->sequence = 0; break;
    case 30: if (t->mode == CPM_TERM_ADM3A) home(t); break;
    default: return ch < 32 || ch == 127;
    }
    return true;
}

static void feed(cpm_terminal *t, unsigned char ch)
{
    if (t->state == STRING) {
        if (ch == 7 || ch == 24 || ch == 26 || (t->string_escape && ch == '\\') ||
            (t->mode == CPM_TERM_VT320 && ch == 0x9c)) {
            t->state = GROUND;
        } else if (t->string_escape && ch != 27) {
            // ESC followed by a fresh command recovers from an unterminated string.
            t->sequence = 1;
            escape_byte(t, ch);
        } else if (++t->sequence >= TERM_MAX_SEQUENCE) {
            t->state = GROUND;
        } else {
            t->string_escape = ch == 27;
        }
        return;
    }
    // Fixed grids may extend a legacy direct coordinate through DEL and
    // the high half of the byte range. Controls still cancel or restart it.
    if (ch >= 32 && t->state == ADDRESS_ROW) {
        t->address_row = ch - 32;
        t->state = ADDRESS_COLUMN;
        return;
    }
    if (ch >= 32 && t->state == ADDRESS_COLUMN) {
        if (t->address_row < t->rows && ch - 32 < t->columns)
            move(t, t->address_row, ch - 32);
        t->state = GROUND;
        return;
    }
    if (c0(t, ch)) return;
    if (ansi(t) && t->mode == CPM_TERM_VT320 && ch >= 0x80 && ch < 0xa0) {
        t->sequence = 1;
        t->state = ESCAPE;
        escape_byte(t, ch - 0x40);
        return;
    }
    if (t->state != GROUND && t->sequence >= TERM_MAX_SEQUENCE) {
        t->state = t->state == CSI || t->state == DISCARD_CSI ? DISCARD_CSI : GROUND;
        if (t->state == DISCARD_CSI && ch >= 0x40 && ch <= 0x7e) t->state = GROUND;
        return;
    }
    if (t->state != GROUND) ++t->sequence;
    switch (t->state) {
    case GROUND:
        if (ch < 0x80 || (t->mode == CPM_TERM_VT320 && ansi(t) && ch >= 0xa0)) put(t, ch);
        break;
    case ESCAPE: escape_byte(t, ch); break;
    case ESC_INTERMEDIATE: escape_suffix(t, ch); break;
    case CSI: case DISCARD_CSI: csi_byte(t, ch); break;
    }
}

void cpm_terminal_feed(cpm_terminal *t, unsigned char ch)
{
    unsigned x = t->x, y = t->y;
    bool cursor = t->cursor_visible;
    feed(t, ch);
    if (x != t->x || y != t->y || cursor != t->cursor_visible) {
        invalidate(t, y, x, x + 1);
        invalidate(t, t->y, t->x, t->x + 1);
    }
}

enum { KEY_ANSI = 8, KEY_CURSOR = 16, KEY_KEYPAD = 32, KEY_C1 = 64 };

unsigned cpm_terminal_key_flags(const cpm_terminal *t)
{
    return t->mode | (ansi(t) ? KEY_ANSI : 0) | (t->application_cursor ? KEY_CURSOR : 0) |
           (t->application_keypad ? KEY_KEYPAD : 0) | (t->c1 ? KEY_C1 : 0);
}

size_t cpm_terminal_encode(unsigned flags, enum cpm_terminal_key key, char bytes[8])
{
    unsigned n = 0, mode = flags & 7;
    if ((unsigned)key > TERM_KP_MULTIPLY) return 0;
    bool modern = flags & KEY_ANSI;
    bool c1 = flags & KEY_C1;
    bool cursor = flags & KEY_CURSOR;
    bool keypad = flags & KEY_KEYPAD;
    if (key <= TERM_RIGHT) {
        if (mode == CPM_TERM_ADM3A) bytes[n++] = "\013\012\010\014"[key];
        else {
            if (modern && c1) bytes[n++] = cursor ? (char)0x8f : (char)0x9b;
            else {
                bytes[n++] = '\033';
                if (modern) bytes[n++] = cursor ? 'O' : '[';
            }
            bytes[n++] = "ABDC"[key];
        }
    } else if (key >= TERM_KP0) {
        unsigned index = key - TERM_KP0;
        if (!keypad || mode == CPM_TERM_ADM3A || key >= TERM_KP_PLUS)
            bytes[n++] = "0123456789-,.\r+/*"[index];
        else {
            if (modern && c1) bytes[n++] = (char)0x8f;
            else { bytes[n++] = '\033'; bytes[n++] = modern ? 'O' : '?'; }
            bytes[n++] = "pqrstuvwxymlnM"[index];
        }
    } else if (mode == CPM_TERM_ADM3A) {
        if (key == TERM_HOME) bytes[n++] = 0x1e;
        if (key == TERM_DELETE) bytes[n++] = 0x7f;
    } else if ((key >= TERM_F1 && key <= TERM_F4) ||
               (modern && key >= TERM_HOME && key <= TERM_NEXT) ||
               (modern && mode == CPM_TERM_VT320 && key >= TERM_F6)) {
        bool pf = key >= TERM_F1 && key <= TERM_F4;
        if (modern && c1) bytes[n++] = pf ? (char)0x8f : (char)0x9b;
        else {
            bytes[n++] = '\033';
            if (modern) bytes[n++] = pf ? 'O' : '[';
        }
        if (pf) bytes[n++] = 'P' + key - TERM_F1;
        else {
            static const unsigned edits[] = {1, 4, 2, 3, 5, 6};
            static const unsigned functions[] = {17, 18, 19, 20, 21, 23, 24};
            unsigned code = key <= TERM_NEXT ? edits[key - TERM_HOME] : functions[key - TERM_F6];
            n += decimal(bytes + n, code);
            bytes[n++] = '~';
        }
    } else if (key == TERM_DELETE) bytes[n++] = 0x7f;
    bytes[n] = 0;
    return n;
}
