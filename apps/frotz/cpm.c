/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <cpm.h>
#include <stdlib.h>
#include <string.h>
#include "frotz.h"
#include "../../cpm/terminal_abi.h"

static bool ansi, started, plain;
static int cols = 80, rows = 25, row = 1, col = 1, style;
static char status[133], shown_status[133];
static char story_path[15], save_path[15];
static unsigned long story_length;
static unsigned seed = 12345u << 17;

static unsigned be16(const unsigned char *b) { return b[0] * 256u + b[1]; }
static unsigned be32(const unsigned char *b) { return (be16(b) << 16) | be16(b + 2); }

static void cursor(int y, int x)
{
    if (ansi) printf("\033[%d;%dH", y, x);
}

static int ascii(zchar ch)
{
    return ch >= ' ' && ch <= '~' ? ch : ch == ZC_INDENT || ch == ZC_GAP ? ' ' : '?';
}

static void display_status(void)
{
    if (!strcmp(status, shown_status)) return;
    strcpy(shown_status, status);
    if (ansi) {
        fputs("\0337\033[1;1H\033[7m", stdout);
        fputs(status, stdout);
        fputs("\033[0m\0338", stdout);
    } else {
        int end = cols;
        while (end && status[end - 1] == ' ') --end;
        if (end) printf("\n[%.*s]\n", end, status);
    }
}

void os_init_setup(void) {}

void os_process_arguments(int argc, char *argv[])
{
    if ((argc != 2 && argc != 3) || (argc == 3 && strcmp(argv[2], "PLAIN")))
        os_fatal("Use FROTZ STORY.Z3 [PLAIN] on drive E");
    if (cpm_bdos(25, 0) != 'E' - 'A')
        os_fatal("Select drive E first");
    const char *name = argv[1];
    if (!strncmp(name, "E:", 2)) name += 2;
    const char *dot = strchr(name, '.');
    if (!dot || dot == name || dot - name > 8 || strcmp(dot, ".Z3"))
        os_fatal("Use an 8.3 story name ending in .Z3");
    size_t stem = dot - name;
    for (size_t i = 0; i < stem; ++i) {
        char ch = name[i];
        if ((ch < 'A' || ch > 'Z') && (ch < '0' || ch > '9') && ch != '_')
            os_fatal("Invalid story name");
    }
    snprintf(story_path, sizeof story_path, "E:%s", name);
    snprintf(save_path, sizeof save_path, "E:%.*s.SAV", (int)stem, name);
    f_setup.story_file = story_path;
    f_setup.story_name = story_path + 2;
    f_setup.undo_slots = 0;
    f_setup.err_report_mode = ERR_REPORT_FATAL;
    f_setup.save_name = strdup(save_path);
    if (!f_setup.save_name) os_fatal("Out of memory");
    plain = argc == 3;
}

FILE *os_load_story(void)
{
    unsigned char header[64], block[128];
    FILE *file = fopen(story_path, "rb");
    if (!file || fread(header, 1, sizeof header, file) != sizeof header)
        os_fatal("Cannot read story header");
    if (header[0] != V3 || header[1] & CONFIG_BYTE_SWAPPED)
        os_fatal("Only standard version 3 stories are supported");
    unsigned length = 2u * be16(header + 26);
    unsigned high = be16(header + 4), pc = be16(header + 6);
    unsigned dictionary = be16(header + 8), objects = be16(header + 10);
    unsigned globals = be16(header + 12), dynamic = be16(header + 14);
    unsigned abbr = be16(header + 24);
    if (dynamic < 64 || high < dynamic || high >= length ||
        pc < high || pc >= length || dictionary < 64 || dictionary >= length ||
        objects < 64 || objects + 62 > dynamic || globals < 64 ||
        globals + 480 > dynamic || abbr < 64 || abbr + 192 > length)
        os_fatal("Invalid story header offsets");
    if (fseek(file, 0, SEEK_END) || ftell(file) != (long)((length + 127u) & ~127u) ||
        fseek(file, 64, SEEK_SET))
        os_fatal("Story file length does not match the header");
    unsigned sum = 0;
    for (unsigned remaining = length - 64; remaining;) {
        unsigned part = remaining > sizeof block ? sizeof block : remaining;
        if (fread(block, 1, part, file) != part) os_fatal("Short story read");
        for (unsigned i = 0; i < part; ++i) sum += block[i];
        remaining -= part;
    }
    if ((sum & 65535) != be16(header + 28)) os_fatal("Story checksum mismatch");
    rewind(file);
    story_length = length;
    return file;
}

int os_storyfile_seek(FILE *f, long offset, int whence)
{
    long base = whence == SEEK_SET ? 0 : whence == SEEK_END ? (long)story_length : ftell(f);
    if (base < 0 || offset < -base || offset > (long)story_length - base) return -1;
    return fseek(f, base + offset, SEEK_SET);
}

int os_storyfile_tell(FILE *f) { return ftell(f); }

void os_init_screen(void)
{
    unsigned info = cpm_bios(CPM_TERM_INFO, 0, 0);
    if ((info >> 24) == CPM_TERM_ABI_VERSION) {
        rows = info & 255;
        cols = (info >> 8) & 255;
        unsigned mode = (info >> 16) & 255;
        ansi = !plain && (mode == CPM_TERM_VT102 || mode == CPM_TERM_VT320);
    }
    z_header.config &= ~CONFIG_NOSTATUSLINE;
    z_header.config |= CONFIG_SPLITSCREEN;
    z_header.screen_rows = rows;
    z_header.screen_cols = cols;
    z_header.screen_width = cols;
    z_header.screen_height = rows;
    z_header.font_width = 1;
    z_header.font_height = 1;
    z_header.default_foreground = WHITE_COLOUR;
    z_header.default_background = BLACK_COLOUR;
    z_header.interpreter_number = INTERP_DEC_20;
    z_header.interpreter_version = 'F';
    memset(status, ' ', cols);
    memset(shown_status, ' ', cols);
    started = true;
    if (ansi) printf("\033[0m\033[2J\033[2;%dr\033[2;1H", rows);
}

void os_reset_screen(void)
{
    if (!started) return;
    if (ansi) printf("\033[0m\033[r\033[%d;1H", rows);
    putchar('\n');
    started = false;
}

void os_quit(int result) { os_reset_screen(); exit(result); }

void os_warn(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    putchar('\n');
}

void os_fatal(const char *fmt, ...)
{
    os_reset_screen();
    fputs("FROTZ: ", stderr);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    putchar('\n');
    os_quit(EXIT_FAILURE);
}

void os_set_cursor(int y, int x)
{
    if (y < 1 || y > rows || x < 1 || x > cols) return;
    if (row == 1 && y != 1) display_status();
    if (!ansi && row > 1 && y > row) putchar('\n');
    row = y;
    col = x;
    if (y != 1) cursor(y, x);
}

void os_display_char(zchar ch)
{
    for (int width = os_char_width(ch); width > 0; --width) {
        if (row == 1) {
            if (col <= cols) status[col] = ascii(ch);
        } else {
            putchar(ascii(ch));
        }
        ++col;
    }
}

void os_display_string(const zchar *s)
{
    for (; *s; ++s) {
        if (*s == ZC_NEW_STYLE) os_set_text_style(*++s);
        else if (*s == ZC_NEW_FONT) os_set_font(*++s);
        else os_display_char(*s);
    }
}

void os_erase_area(int top, int left, int bottom, int right, int win)
{
    (void)win;
    if (top == 1) memset(status, ' ', cols);
    if (!ansi) return;
    if (top == 1 && left == 1 && bottom == rows && right == cols) {
        fputs("\033[2J", stdout);
        return;
    }
    for (int y = top < 2 ? 2 : top; y <= bottom && y <= rows; ++y) {
        cursor(y, left);
        if (right == cols) fputs("\033[K", stdout);
        else for (int x = left; x <= right; ++x) putchar(' ');
    }
    if (row > 1) cursor(row, col);
}

void os_scroll_area(int top, int left, int bottom, int right, int units)
{
    if (units <= 0) return;
    if (ansi) {
        if (left == 1 && right == cols && top > 1 && bottom <= rows) {
            printf("\033[%d;%dr\033[%d;1H", top, bottom, bottom);
            while (units--) putchar('\n');
            printf("\033[2;%dr", rows);
            if (row > 1) cursor(row, col);
        }
    } else {
        while (units--) putchar('\n');
    }
}

void os_set_text_style(int value) { style = value; }
int os_get_text_style(void) { return style; }
void os_set_font(int x) { (void)x; }

static int read_key(void)
{
    for (;;) {
        int c = getchar();
        if (c == 3) os_quit(0);
        if (c == '\n') return ZC_RETURN;
        if (c == 8 || c == 127) return ZC_BACKSPACE;
        if (c >= ' ' && c <= '~') return c;
    }
}

zchar os_read_key(int timeout, int show_cursor)
{
    (void)timeout;
    (void)show_cursor;
    display_status();
    return read_key();
}

zchar os_read_line(int max, zchar *buf, int timeout, int width, int continued)
{
    (void)timeout;
    (void)continued;
    display_status();
    int len = 0;
    while (buf[len]) ++len;
    for (;;) {
        int c = read_key();
        seed = (seed * 1103515245u + 12345u + (unsigned)c);
        if (c == ZC_RETURN) {
            if (!ansi) putchar('\n');
            buf[len] = 0;
            return c;
        }
        if (c == ZC_BACKSPACE) {
            if (len) {
                fputs("\b \b", stdout);
                --len;
            }
        } else if (len < max && len < width) {
            buf[len++] = c;
            putchar(c);
        }
    }
}

void os_more_prompt(void)
{
    fputs("[MORE]", stdout);
    read_key();
    fputs("\b\b\b\b\b\b      \b\b\b\b\b\b", stdout);
}

char *os_read_file_name(const char *name, int type)
{
    (void)name;
    if (type != FILE_SAVE && type != FILE_RESTORE) return NULL;
    if (type == FILE_SAVE) {
        FILE *old = fopen(save_path, "rb");
        if (old) {
            fclose(old);
            printf("Replace %s (Y/N)? ", save_path);
            int next, answer = read_key();
            if (answer != ZC_RETURN) do next = read_key(); while (next != ZC_RETURN);
            putchar('\n');
            if (answer != 'Y' && answer != 'y') return NULL;
        }
    }
    return save_path;
}

bool cpm_valid_save(FILE *f)
{
    unsigned char bytes[13];
    if (fseek(f, 0, SEEK_END)) return false;
    long size = ftell(f);
    if (size < 12 || fseek(f, 0, SEEK_SET) || fread(bytes, 1, 12, f) != 12 ||
        memcmp(bytes, "FORM", 4) || memcmp(bytes + 8, "IFZS", 4)) return false;
    unsigned body = be32(bytes + 4);
    if (body < 4 || (body & 1) || body > (unsigned)size - 8 ||
        ((body + 135u) & ~127u) != (unsigned)size) return false;
    unsigned remain = body - 4, seen = 0;
    while (remain) {
        if (remain < 8 || fread(bytes, 1, 8, f) != 8) return false;
        unsigned len = be32(bytes + 4);
        if (len > remain - 8 || (len & 1) > remain - 8 - len) return false;
        long next = ftell(f) + len + (len & 1);
        if (!memcmp(bytes, "IFhd", 4)) {
            if (seen || remain != body - 4 || len != 13 ||
                fread(bytes, 1, 13, f) != 13 ||
                be16(bytes) != z_header.release || memcmp(bytes + 2, z_header.serial, 6) ||
                be16(bytes + 8) != z_header.checksum ||
                (be32(bytes + 9) & 0xffffffu) >= story_length) return false;
            seen |= 1;
        } else if (!memcmp(bytes, "CMem", 4) || !memcmp(bytes, "UMem", 4)) {
            if (seen & 2) return false;
            seen |= 2;
        } else if (!memcmp(bytes, "Stks", 4)) {
            if (seen & 4 || len < 8 || len > 16u * STACK_SIZE) return false;
            seen |= 4;
        }
        remain -= 8 + len + (len & 1);
        if (fseek(f, next, SEEK_SET)) return false;
    }
    return seen == 7 && fseek(f, 0, SEEK_SET) == 0;
}

int os_random_seed(void) { return seed >> 17; }
int os_char_width(zchar c) { return c == ZC_INDENT ? 3 : c == ZC_GAP ? 2 : 1; }
int os_string_width(const zchar *s)
{
    int n = 0;
    for (; *s; ++s) {
        if (*s == ZC_NEW_STYLE || *s == ZC_NEW_FONT) ++s;
        else n += os_char_width(*s);
    }
    return n;
}
int os_font_data(int font, int *height, int *width)
{
    *height = *width = 1;
    return font == TEXT_FONT || font == FIXED_WIDTH_FONT;
}
void os_beep(int n) { (void)n; putchar('\a'); }
void os_tick(void) {}
void os_restart_game(int stage) { (void)stage; }
void os_init_sound(void) {}
void os_prepare_sample(int n) { (void)n; }
void os_finish_with_sample(int n) { (void)n; }
void os_start_sample(int n, int volume, int repeats, zword routine)
{ (void)n; (void)volume; (void)repeats; (void)routine; }
void os_stop_sample(int n) { (void)n; }
int os_peek_colour(void) { return BLACK_COLOUR; }
void os_set_colour(int fg, int bg) { (void)fg; (void)bg; }
int os_from_true_colour(zword colour) { (void)colour; return DEFAULT_COLOUR; }
zword os_to_true_colour(int colour) { (void)colour; return 0; }
int os_check_unicode(int font, zchar c) { (void)font; return c >= 32 && c < 127 ? 3 : 0; }
void os_draw_picture(int n, int y, int x) { (void)n; (void)y; (void)x; }
int os_picture_data(int n, int *h, int *w) { (void)n; *h = *w = 0; return 0; }
zword os_read_mouse(void) { return 0; }
bool os_repaint_window(int win, int yold, int ynew, int x, int h, int w)
{ (void)win; (void)yold; (void)ynew; (void)x; (void)h; (void)w; return false; }

zbyte *cpm_story_address(long offset, unsigned count, int writing)
{
    unsigned long limit = story_size ? (unsigned long)story_size : 64;
    if (writing && z_header.dynamic_size) limit = z_header.dynamic_size;
    if (offset < 0 || (unsigned long)offset > limit || count > limit - (unsigned long)offset)
        os_fatal("Story memory address out of bounds");
    return zmp + offset;
}

zword cpm_restore_save(FILE *file, FILE *story)
{
    if (!cpm_valid_save(file)) {
        puts("Invalid save or save from a different story");
        return 0;
    }
    size_t bytes = z_header.dynamic_size;
    unsigned char *backup = malloc(bytes + sizeof stack);
    if (!backup) return 0;
    memcpy(backup, zmp, bytes);
    memcpy(backup + bytes, stack, sizeof stack);
    zword *old_sp = sp, *old_fp = fp;
    zword old_frames = frame_count;
    zbyte *old_pc = pcp;
    extern zword restore_quetzal(FILE *, FILE *);
    zword result = restore_quetzal(file, story);
    if (result != 2) {
        memcpy(zmp, backup, bytes);
        memcpy(stack, backup + bytes, sizeof stack);
        sp = old_sp;
        fp = old_fp;
        frame_count = old_frames;
        pcp = old_pc;
        puts("Could not restore save");
        result = 0;
    }
    free(backup);
    return result;
}
