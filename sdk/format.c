/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "runtime.h"
struct output {
    FILE *file;
    char *buffer;
    size_t limit, used;
    bool failed;
};

static void format_error(struct output *out, int error)
{
    out->failed = true;
    errno = error;
}

/* text == NULL emits a repeated byte. Count discarded output without looping
   over it so even large padding is cheap for a truncated buffer. */
void cpm_emit(struct output *out, const char *text, unsigned char fill, size_t count)
{
    if (out->failed || !count) return;
    if (count > (size_t)INT32_MAX - out->used) {
        format_error(out, EOVERFLOW);
        return;
    }
    if (out->file) {
        for (size_t i = 0; i < count; ++i) {
            if (fputc(text ? (unsigned char)text[i] : fill, out->file) == EOF) {
                out->failed = true;
                return;
            }
        }
    } else if (out->limit && out->used < out->limit - 1) {
        size_t room = out->limit - 1 - out->used;
        size_t copied = count < room ? count : room;
        char *destination = out->buffer + out->used;
        if (text) memcpy(destination, text, copied);
        else memset(destination, fill, copied);
    }
    out->used += count;
}

static unsigned field(const char **p, struct output *out)
{
    unsigned n = 0;
    while (**p >= '0' && **p <= '9') {
        unsigned digit = **p - '0';
        if (n > (INT32_MAX - digit) / 10) {
            format_error(out, EOVERFLOW);
            break;
        }
        n = n * 10 + digit;
        ++*p;
    }
    return n;
}

static int format(struct output *out, const char *fmt, va_list args)
{
    enum { DEFAULT, SHORT, BYTE, LONG, LONG_LONG, SIZE, LONG_DOUBLE };
    if (!fmt) format_error(out, EINVAL);
    while (!out->failed && *fmt) {
        if (*fmt != '%') {
            const char *literal = fmt;
            while (*fmt && *fmt != '%') ++fmt;
            cpm_emit(out, literal, 0, fmt - literal);
            continue;
        }
        ++fmt;
        if (*fmt == '%') {
            cpm_emit(out, NULL, '%', 1);
            ++fmt;
            continue;
        }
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
        bool width_arg = *fmt == '*';
        if (width_arg) ++fmt;
        else width = field(&fmt, out);
        if (out->failed) break;
        int precision = -1;
        bool precision_arg = false;
        bool dot = *fmt == '.';
        if (dot) {
            ++fmt;
            precision_arg = *fmt == '*';
            if (precision_arg) ++fmt;
            else precision = (int)field(&fmt, out);
        }
        if (out->failed) break;
        unsigned length = DEFAULT;
        if (*fmt == 'l') {
            length = LONG;
            if (*++fmt == 'l') { length = LONG_LONG; ++fmt; }
        } else if (*fmt == 'h') {
            length = SHORT;
            if (*++fmt == 'h') { length = BYTE; ++fmt; }
        } else if (*fmt == 'z') { length = SIZE; ++fmt; }
        else if (*fmt == 'L') { length = LONG_DOUBLE; ++fmt; }
        char spec = *fmt;
        bool floating = spec && strchr("fFeEgGaA", spec);
        if (!spec || (!floating && !strchr("csdiuxXop", spec)) ||
            (floating && length != DEFAULT && length != LONG && length != LONG_DOUBLE) ||
            (!floating && length == LONG_DOUBLE) ||
            (length != DEFAULT && (spec == 'c' || spec == 's' || spec == 'p')) ||
            (spec == 'c' && dot) ||
            ((spec == 'c' || spec == 's') && (zero || alternate || plus || space))) {
            format_error(out, EINVAL);
            break;
        }
        ++fmt;
        if (width_arg) {
            int requested = va_arg(args, int);
            if (requested == INT32_MIN) {
                format_error(out, EOVERFLOW);
                break;
            }
            if (requested < 0) left = true;
            width = requested < 0 ? (unsigned)-requested : (unsigned)requested;
        }
        if (precision_arg) precision = va_arg(args, int);
        if (floating) {
            double value = length == LONG_DOUBLE ? (double)va_arg(args, long double) : va_arg(args, double);
            unsigned flags = (left ? FMT_LEFT : 0) | (zero ? FMT_ZERO : 0) |
                             (alternate ? FMT_ALT : 0) | (plus ? FMT_PLUS : 0) |
                             (space ? FMT_SPACE : 0);
            cpm_format_float(out, value, spec, width, precision, flags);
            continue;
        }
        char number[32], one[1];
        const char *text = number;
        size_t len = 0, zeros = 0;
        const char *prefix = "";
        if (spec == 'c') {
            one[0] = (unsigned char)va_arg(args, int);
            text = one;
            len = 1;
        } else if (spec == 's') {
            text = va_arg(args, const char *);
            if (!text) text = "(null)";
            while ((precision < 0 || len < (unsigned)precision) && text[len]) ++len;
        } else {
            unsigned radix = spec == 'p' || spec == 'x' || spec == 'X' ? 16 : spec == 'o' ? 8 : 10;
            uint64_t value;
            if (spec == 'd' || spec == 'i') {
                int64_t v;
                if (length == LONG_LONG) v = va_arg(args, long long);
                else if (length == LONG) v = va_arg(args, long);
                else if (length == SIZE) v = va_arg(args, ptrdiff_t);
                else {
                    int promoted = va_arg(args, int);
                    v = length == BYTE ? (signed char)promoted :
                        length == SHORT ? (short)promoted : promoted;
                }
                value = v < 0 ? -(uint64_t)v : (uint64_t)v;
                prefix = v < 0 ? "-" : plus ? "+" : space ? " " : "";
            } else {
                if (spec == 'p') value = (uintptr_t)va_arg(args, void *);
                else if (length == LONG_LONG) value = va_arg(args, unsigned long long);
                else if (length == LONG) value = va_arg(args, unsigned long);
                else if (length == SIZE) value = va_arg(args, size_t);
                else if (length == BYTE) value = (unsigned char)va_arg(args, int);
                else if (length == SHORT) value = (unsigned short)va_arg(args, int);
                else value = va_arg(args, unsigned);
                if (spec == 'p' || (alternate && value && radix == 16)) prefix = spec == 'X' ? "0X" : "0x";
            }
            const char *digits = spec == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
            char *at = number + sizeof number;
            if (value || precision != 0 || spec == 'p') {
                do {
                    uint64_t remainder;
                    value = cpm_udivmod(value, radix, &remainder);
                    *--at = digits[remainder];
                } while (value);
            }
            text = at;
            len = number + sizeof number - at;
            if (precision > (int)len) zeros = (unsigned)precision - len;
            if (alternate && radix == 8 && !zeros && (!len || *text != '0')) zeros = 1;
        }
        size_t prefix_length = strlen(prefix);
        size_t total = prefix_length + zeros + len;
        size_t padding = width > total ? width - total : 0;
        if (!left && zero && precision < 0 && spec != 'c' && spec != 's') { zeros += padding; padding = 0; }
        if (!left) cpm_emit(out, NULL, ' ', padding);
        cpm_emit(out, prefix, 0, prefix_length);
        cpm_emit(out, NULL, '0', zeros);
        cpm_emit(out, text, 0, len);
        if (left) cpm_emit(out, NULL, ' ', padding);
    }
    if (!out->file && out->limit)
        out->buffer[out->used < out->limit ? out->used : out->limit - 1] = 0;
    return out->failed ? EOF : (int)out->used;
}

int vsnprintf(char *buffer, size_t n, const char *fmt, va_list list)
{
    if (!buffer && n) { errno = EINVAL; return EOF; }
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
    if (!file) { errno = EBADF; return EOF; }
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
int vprintf(const char *fmt, va_list list)
{
    return vfprintf(stdout, fmt, list);
}

int printf(const char *fmt, ...)
{
    va_list list;
    va_start(list, fmt);
    int result = vprintf(fmt, list);
    va_end(list);
    return result;
}

void perror(const char *prefix)
{
    int error = errno;
    const char *message = strerror(error);
    if (prefix && *prefix) fprintf(stderr, "%s: %s\n", prefix, message);
    else fprintf(stderr, "%s\n", message);
    errno = error;
}
