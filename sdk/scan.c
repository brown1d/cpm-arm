/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runtime.h"

struct input {
    FILE *file;
    const unsigned char *text;
    int next;
    bool ready;
};

struct token {
    char local[64], *text;
    size_t used, capacity;
    unsigned remaining;
    bool failed;
};

static int peek(struct input *in)
{
    if (!in->ready) {
        in->next = in->file ? cpm_scan_getc(in->file) : *in->text ? *in->text++ : EOF;
        in->ready = true;
    }
    return in->next;
}

static void skip_space(struct input *in)
{
    while (isspace(peek(in))) in->ready = false;
}

static int token_peek(struct input *in, const struct token *item)
{
    return item->remaining && !item->failed ? peek(in) : EOF;
}

static void take(struct input *in, struct token *item, int c)
{
    if (item->used + 1 == item->capacity) {
        if (item->capacity > SIZE_MAX / 2) {
            errno = ENOMEM;
            item->failed = true;
            return;
        }
        size_t capacity = item->capacity * 2;
        char *larger;
        if (item->text == item->local) {
            larger = malloc(capacity);
            if (larger) memcpy(larger, item->local, item->used);
        } else larger = realloc(item->text, capacity);
        if (!larger) {
            item->failed = true;
            return;
        }
        item->text = larger;
        item->capacity = capacity;
    }
    item->text[item->used++] = c;
    --item->remaining;
    in->ready = false;
}

static bool take_word(struct input *in, struct token *item, const char *word)
{
    while (*word) {
        int c = token_peek(in, item);
        if (tolower(c) != *word++) return false;
        take(in, item, c);
        if (item->failed) return false;
    }
    return true;
}

static unsigned digit_value(int c)
{
    if (isdigit(c)) return c - '0';
    c = tolower(c);
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return 16;
}

static void digits(struct input *in, struct token *item, unsigned radix)
{
    int c;
    while (digit_value(c = token_peek(in, item)) < radix) take(in, item, c);
}

static void optional_sign(struct input *in, struct token *item)
{
    int c = token_peek(in, item);
    if (c == '+' || c == '-') take(in, item, c);
}

static bool integer_token(struct input *in, struct token *item, unsigned base)
{
    optional_sign(in, item);
    if (token_peek(in, item) == '0') {
        take(in, item, '0');
        int c = token_peek(in, item);
        if ((!base || base == 16) && tolower(c) == 'x') {
            take(in, item, c);
            base = 16;
        } else if (!base) base = 8;
    }
    digits(in, item, base ? base : 10);
    return !item->failed;
}

static bool float_token(struct input *in, struct token *item)
{
    optional_sign(in, item);
    int c = token_peek(in, item);
    if (tolower(c) == 'i') {
        if (!take_word(in, item, "inf")) return false;
        return tolower(token_peek(in, item)) != 'i' || take_word(in, item, "inity");
    }
    if (tolower(c) == 'n') {
        if (!take_word(in, item, "nan")) return false;
        if (token_peek(in, item) != '(') return true;
        take(in, item, '(');
        while (isalnum(c = token_peek(in, item)) || c == '_') take(in, item, c);
        return take_word(in, item, ")");
    }

    unsigned radix = 10;
    bool have_digit = false;
    if (c == '0') {
        take(in, item, c);
        have_digit = true;
        c = token_peek(in, item);
        if (tolower(c) == 'x') {
            take(in, item, c);
            radix = 16;
            have_digit = false;
        }
    }
    size_t first_digit = item->used;
    digits(in, item, radix);
    have_digit = have_digit || item->used != first_digit;
    if (token_peek(in, item) == '.') {
        take(in, item, '.');
        first_digit = item->used;
        digits(in, item, radix);
        have_digit = have_digit || item->used != first_digit;
    }
    c = token_peek(in, item);
    if (have_digit && tolower(c) == (radix == 16 ? 'p' : 'e')) {
        take(in, item, c);
        optional_sign(in, item);
        digits(in, item, 10);
    }
    return !item->failed;
}

static const char *scanset(const char *fmt, unsigned char set[256])
{
    bool invert = *fmt == '^';
    if (invert) ++fmt;
    if (*fmt == ']') set[(unsigned char)*fmt++] = 1;
    while (*fmt && *fmt != ']') {
        unsigned first = (unsigned char)*fmt++;
        set[first] = 1;
        if (*fmt == '-' && fmt[1] && fmt[1] != ']' && first < (unsigned char)fmt[1]) {
            unsigned last = (unsigned char)fmt[1];
            while (first < last) set[++first] = 1;
            fmt += 2;
        }
    }
    if (*fmt != ']') return NULL;
    if (invert) for (unsigned i = 0; i < 256; ++i) set[i] = !set[i];
    return fmt + 1;
}

static int text_conversion(struct input *in, char spec, unsigned width,
                           const unsigned char set[256], char *destination)
{
    unsigned count = 0;
    while (count < width) {
        int c = peek(in);
        if (c == EOF || (spec == 's' && isspace(c)) || (spec == '[' && !set[c])) break;
        if (destination) destination[count] = c;
        ++count;
        in->ready = false;
    }
    if (!count || (spec == 'c' && count != width)) return peek(in) == EOF ? EOF : 0;
    if (destination && spec != 'c') destination[count] = '\0';
    return 1;
}

static int scan(struct input *in, const char *fmt, va_list args)
{
    enum { DEFAULT, BYTE, SHORT, LONG, LONG_LONG, SIZE, LONG_DOUBLE };
    int assigned = 0;
    bool converted = false;
    int result = 0;
    if (!fmt) { errno = EINVAL; return EOF; }
    while (*fmt) {
        if (isspace((unsigned char)*fmt)) {
            skip_space(in);
            ++fmt;
            continue;
        }
        if (*fmt != '%' || fmt[1] == '%') {
            if (*fmt == '%') ++fmt;
            int c = peek(in);
            if (c != (unsigned char)*fmt++) {
                result = c == EOF ? EOF : 0;
                break;
            }
            in->ready = false;
            continue;
        }
        ++fmt;
        bool suppress = *fmt == '*';
        if (suppress) ++fmt;
        unsigned width = 0;
        bool has_width = isdigit((unsigned char)*fmt);
        while (isdigit((unsigned char)*fmt)) {
            unsigned d = *fmt++ - '0';
            if (width > (INT32_MAX - d) / 10) {
                errno = EOVERFLOW;
                result = EOF;
                goto finished;
            }
            width = width * 10 + d;
        }
        unsigned length = DEFAULT;
        if (*fmt == 'h') {
            length = SHORT;
            if (*++fmt == 'h') { length = BYTE; ++fmt; }
        } else if (*fmt == 'l') {
            length = LONG;
            if (*++fmt == 'l') { length = LONG_LONG; ++fmt; }
        } else if (*fmt == 'z') { length = SIZE; ++fmt; }
        else if (*fmt == 'L') { length = LONG_DOUBLE; ++fmt; }
        char spec = *fmt;
        bool text = spec && strchr("cs[", spec);
        bool floating = spec && strchr("fFeEgGaA", spec);
        bool integer = spec && strchr("diuoxXp", spec);
        if ((!text && !floating && !integer) || (has_width && !width) ||
            ((text || spec == 'p') && length != DEFAULT) ||
            (floating && length != DEFAULT && length != LONG && length != LONG_DOUBLE) ||
            (integer && length == LONG_DOUBLE)) {
            errno = EINVAL;
            result = EOF;
            break;
        }
        ++fmt;
        unsigned char set[256] = {0};
        if (spec == '[') {
            fmt = scanset(fmt, set);
            if (!fmt) { errno = EINVAL; result = EOF; break; }
        }
        if (!has_width) width = spec == 'c' ? 1 : INT32_MAX;
        if (spec != 'c' && spec != '[') skip_space(in);
        if (peek(in) == EOF) { result = EOF; break; }
        if (text) {
            char *destination = suppress ? NULL : va_arg(args, char *);
            result = text_conversion(in, spec, width, set, destination);
            if (result <= 0) break;
        } else {
            struct token item;
            item.text = item.local;
            item.used = 0;
            item.capacity = sizeof item.local;
            item.remaining = width;
            item.failed = false;
            unsigned base = spec == 'i' ? 0 : spec == 'o' ? 8 :
                            spec == 'x' || spec == 'X' || spec == 'p' ? 16 : 10;
            bool complete = floating ? float_token(in, &item) : integer_token(in, &item, base);
            item.text[item.used] = '\0';
            char *end = item.text;
            if (complete && item.used) {
                if (floating) {
                    if (length == DEFAULT) {
                        float value = strtof(item.text, &end);
                        if (!suppress && end != item.text && !*end) *va_arg(args, float *) = value;
                    } else if (length == LONG) {
                        double value = strtod(item.text, &end);
                        if (!suppress && end != item.text && !*end) *va_arg(args, double *) = value;
                    } else {
                        long double value = strtold(item.text, &end);
                        if (!suppress && end != item.text && !*end) *va_arg(args, long double *) = value;
                    }
                } else if (spec == 'd' || spec == 'i') {
                    long long value = strtoll(item.text, &end, base);
                    if (!suppress && end != item.text && !*end) {
                        if (length == BYTE) *va_arg(args, signed char *) = value;
                        else if (length == SHORT) *va_arg(args, short *) = value;
                        else if (length == LONG) *va_arg(args, long *) = value;
                        else if (length == LONG_LONG) *va_arg(args, long long *) = value;
                        else if (length == SIZE) *va_arg(args, ptrdiff_t *) = value;
                        else *va_arg(args, int *) = value;
                    }
                } else {
                    unsigned long long value = strtoull(item.text, &end, base);
                    if (!suppress && end != item.text && !*end) {
                        if (spec == 'p') *va_arg(args, void **) = (void *)(uintptr_t)value;
                        else if (length == BYTE) *va_arg(args, unsigned char *) = value;
                        else if (length == SHORT) *va_arg(args, unsigned short *) = value;
                        else if (length == LONG) *va_arg(args, unsigned long *) = value;
                        else if (length == LONG_LONG) *va_arg(args, unsigned long long *) = value;
                        else if (length == SIZE) *va_arg(args, size_t *) = value;
                        else *va_arg(args, unsigned int *) = value;
                    }
                }
            }
            result = item.failed ? EOF : end != item.text && !*end;
            if (item.text != item.local) free(item.text);
            if (result <= 0) break;
        }
        converted = true;
        if (!suppress) ++assigned;
    }
finished:
    if (in->file && in->ready && in->next != EOF) ungetc(in->next, in->file);
    return result == EOF && !converted ? EOF : assigned;
}

int vfscanf(FILE *file, const char *fmt, va_list list)
{
    if (!file) { errno = EBADF; return EOF; }
    struct input in = {.file = file};
    return scan(&in, fmt, list);
}

int vscanf(const char *fmt, va_list list) { return vfscanf(stdin, fmt, list); }

int vsscanf(const char *text, const char *fmt, va_list list)
{
    if (!text) { errno = EINVAL; return EOF; }
    struct input in = {.text = (const unsigned char *)text};
    return scan(&in, fmt, list);
}

int fscanf(FILE *file, const char *fmt, ...)
{
    va_list list;
    va_start(list, fmt);
    int count = vfscanf(file, fmt, list);
    va_end(list);
    return count;
}

int scanf(const char *fmt, ...)
{
    va_list list;
    va_start(list, fmt);
    int count = vscanf(fmt, list);
    va_end(list);
    return count;
}

int sscanf(const char *text, const char *fmt, ...)
{
    va_list list;
    va_start(list, fmt);
    int count = vsscanf(text, fmt, list);
    va_end(list);
    return count;
}
