/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern uint64_t cpm_udivmod(uint64_t, uint64_t, uint64_t *);
struct output {
    FILE *file;
    char *buffer;
    size_t limit, used;
    bool failed;
};

static void emit(struct output *out, int ch)
{
    if (out->file) {
        if (!out->failed && fputc(ch, out->file) == EOF) out->failed = true;
    } else if (out->limit && out->used < out->limit - 1) out->buffer[out->used] = ch;
    ++out->used;
}

static unsigned field(const char **p)
{
    unsigned n = 0;
    while (**p >= '0' && **p <= '9') {
        if (n < 4096) n = n * 10 + **p - '0';
        ++*p;
    }
    return n > 4096 ? 4096 : n;
}

static int format(struct output *out, const char *fmt, va_list args)
{
    while (*fmt) {
        if (*fmt != '%') { emit(out, (unsigned char)*fmt++); continue; }
        ++fmt;
        bool left = false, zero = false, alternate = false, plus = false, space = false;
        for (;;) {
            if (*fmt == '-') left = true;
            else if (*fmt == '0') zero = true;
            else if (*fmt == '#') alternate = true;
            else if (*fmt == '+') plus = true;
            else if (*fmt == ' ') space = true;
            else break;
            ++fmt;
        }
        unsigned width = 0;
        if (*fmt == '*') {
            int requested = va_arg(args, int);
            ++fmt;
            if (requested < 0) left = true;
            width = requested < 0 ? -(unsigned)requested : (unsigned)requested;
            if (width > 4096) width = 4096;
        } else width = field(&fmt);
        int precision = -1;
        if (*fmt == '.') {
            ++fmt;
            if (*fmt == '*') { precision = va_arg(args, int); ++fmt; }
            else precision = (int)field(&fmt);
            if (precision > 4096) precision = 4096;
        }
        unsigned longness = 0;
        while (*fmt == 'l' && longness < 2) { ++longness; ++fmt; }
        if (*fmt == 'z') { ++fmt; longness = 1; }
        if (*fmt == 'h') { ++fmt; if (*fmt == 'h') ++fmt; }
        char spec = *fmt;
        if (!spec) { out->failed = true; break; }
        ++fmt;
        char number[32], one[1];
        const char *text = number;
        unsigned len = 0, zeros = 0;
        const char *prefix = "";
        if (spec == 'c' || spec == '%') {
            one[0] = spec == 'c' ? va_arg(args, int) : '%';
            text = one;
            len = 1;
        } else if (spec == 's') {
            text = va_arg(args, const char *);
            if (!text) text = "(null)";
            while (text[len] && (precision < 0 || len < (unsigned)precision)) ++len;
        } else if (strchr("diuxXop", spec)) {
            unsigned radix = spec == 'p' || spec == 'x' || spec == 'X' ? 16 : spec == 'o' ? 8 : 10;
            uint64_t value;
            if (spec == 'd' || spec == 'i') {
                int64_t v;
                if (longness == 2) v = va_arg(args, long long);
                else if (longness == 1) v = va_arg(args, long);
                else v = va_arg(args, int);
                value = v < 0 ? -(uint64_t)v : (uint64_t)v;
                prefix = v < 0 ? "-" : plus ? "+" : space ? " " : "";
            } else {
                if (spec == 'p') value = (uintptr_t)va_arg(args, void *);
                else if (longness == 2) value = va_arg(args, unsigned long long);
                else if (longness == 1) value = va_arg(args, unsigned long);
                else value = va_arg(args, unsigned);
                if (spec == 'p' || (alternate && value && radix == 16)) prefix = spec == 'X' ? "0X" : "0x";
                if (alternate && value && radix == 8) prefix = "0";
            }
            const char *digits = spec == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
            char *at = number + sizeof number;
            if (value || precision != 0) {
                do {
                    uint64_t remainder;
                    value = cpm_udivmod(value, radix, &remainder);
                    *--at = digits[remainder];
                } while (value);
            }
            text = at;
            len = number + sizeof number - at;
            if (precision > (int)len) zeros = (unsigned)precision - len;
        } else {
            out->failed = true;
            break;
        }
        unsigned total = (unsigned)strlen(prefix) + zeros + len;
        unsigned padding = width > total ? width - total : 0;
        if (!left && zero && precision < 0 && text != one && spec != 's') { zeros += padding; padding = 0; }
        if (!left) for (unsigned i = 0; i < padding; ++i) emit(out, ' ');
        while (*prefix) emit(out, *prefix++);
        while (zeros--) emit(out, '0');
        for (unsigned i = 0; i < len; ++i) emit(out, (unsigned char)text[i]);
        if (left) while (padding--) emit(out, ' ');
    }
    if (!out->file && out->limit)
        out->buffer[out->used < out->limit ? out->used : out->limit - 1] = 0;
    return out->failed ? EOF : (int)out->used;
}

int vsnprintf(char *buffer, size_t n, const char *fmt, va_list list)
{
    struct output out = {.buffer = buffer, .limit = n};
    return format(&out, fmt, list);
}
int snprintf(char *buffer, size_t n, const char *fmt, ...)
{
    va_list list;
    va_start(list, fmt);
    int result = vsnprintf(buffer, n, fmt, list);
    va_end(list);
    return result;
}
int sprintf(char *buffer, const char *fmt, ...)
{
    va_list list;
    va_start(list, fmt);
    int result = vsnprintf(buffer, SIZE_MAX, fmt, list);
    va_end(list);
    return result;
}
int vfprintf(FILE *file, const char *fmt, va_list list)
{
    if (!file) return EOF;
    struct output out = {.file = file};
    return format(&out, fmt, list);
}
int fprintf(FILE *file, const char *fmt, ...)
{
    va_list list;
    va_start(list, fmt);
    int result = vfprintf(file, fmt, list);
    va_end(list);
    return result;
}
int printf(const char *fmt, ...)
{
    va_list list;
    va_start(list, fmt);
    int result = vfprintf(stdout, fmt, list);
    va_end(list);
    return result;
}
