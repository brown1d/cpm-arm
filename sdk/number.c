/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <errno.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>

uint64_t cpm_udivmod(uint64_t n, uint64_t d, uint64_t *remainder)
{
    uint64_t q = 0;
    uint64_t r = 0;
    if (d) {
        for (unsigned i = 64; i; --i) {
            bool carry = r >> 63;
            r = r << 1 | (n >> (i - 1) & 1);
            if (carry || r >= d) {
                r -= d;
                q |= (uint64_t)1 << (i - 1);
            }
        }
    }
    *remainder = d ? r : n;
    return q;
}

uint64_t cpm_sdivmod(int64_t n, int64_t d, uint64_t *remainder)
{
    uint64_t a = n < 0 ? -(uint64_t)n : (uint64_t)n;
    uint64_t b = d < 0 ? -(uint64_t)d : (uint64_t)d;
    uint64_t q = cpm_udivmod(a, b, remainder);
    if (n < 0) *remainder = -*remainder;
    return (n < 0) != (d < 0) ? -q : q;
}

static uint64_t parse(const char *s, char **end, int base, uint64_t limit, bool *negative)
{
    const char *first = s;
    while (*s == ' ' || (*s >= '\t' && *s <= '\r')) ++s;
    *negative = *s == '-';
    if (*s == '-' || *s == '+') ++s;
    if (base < 0 || base == 1 || base > 36) { errno = EINVAL; if (end) *end = (char *)first; return 0; }
    if ((!base || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
        base = 16;
    }
    if (!base) base = *s == '0' ? 8 : 10;
    uint64_t remainder;
    uint64_t maximum = cpm_udivmod(limit, (unsigned)base, &remainder);
    uint64_t value = 0;
    const char *start = s;
    for (;;) {
        unsigned digit;
        if (*s >= '0' && *s <= '9') digit = *s - '0';
        else if (*s >= 'A' && *s <= 'Z') digit = *s - 'A' + 10;
        else if (*s >= 'a' && *s <= 'z') digit = *s - 'a' + 10;
        else break;
        if (digit >= (unsigned)base) break;
        if (value > maximum || (value == maximum && digit > remainder)) {
            value = limit;
            errno = ERANGE;
        } else value = value * (unsigned)base + digit;
        ++s;
    }
    if (end) *end = (char *)(s == start ? first : s);
    return value;
}

long long strtoll(const char *s, char **end, int base)
{
    bool neg;
    const uint64_t bound = (uint64_t)1 << 63;
    uint64_t value = parse(s, end, base, bound, &neg);
    if (!neg && value >= bound) { errno = ERANGE; return (long long)(bound - 1); }
    return (long long)(neg ? -value : value);
}

unsigned long long strtoull(const char *s, char **end, int base)
{
    bool neg;
    uint64_t value = parse(s, end, base, ~(uint64_t)0, &neg);
    return neg ? -value : value;
}
unsigned long strtoul(const char *s, char **end, int base)
{
    bool neg;
    uint64_t value = parse(s, end, base, UINT32_MAX, &neg);
    return neg ? -(unsigned long)value : (unsigned long)value;
}
long strtol(const char *s, char **end, int base)
{
    bool neg;
    uint64_t value = parse(s, end, base, (uint64_t)INT32_MAX + 1, &neg);
    if (!neg && value > INT32_MAX) { errno = ERANGE; return INT32_MAX; }
    return neg ? (long)-(uint32_t)value : (long)value;
}
int atoi(const char *s) { return (int)strtol(s, NULL, 10); }
int abs(int n) { return n < 0 ? -n : n; }

static void swap(unsigned char *a, unsigned char *b, size_t bytes)
{
    while (bytes--) {
        unsigned char value = *a;
        *a++ = *b;
        *b++ = value;
    }
}

static void sift(unsigned char *array, size_t root, size_t end, size_t width,
                 int (*compare)(const void *, const void *))
{
    while (root < end / 2) {
        size_t child = root * 2 + 1;
        if (child + 1 < end && compare(array + child * width, array + (child + 1) * width) < 0)
            ++child;
        if (compare(array + root * width, array + child * width) >= 0) break;
        swap(array + root * width, array + child * width, width);
        root = child;
    }
}

void qsort(void *data, size_t count, size_t width, int (*compare)(const void *, const void *))
{
    unsigned char *array = data;
    if (!width || !count || count > SIZE_MAX / width) return;
    for (size_t root = count / 2; root; --root) sift(array, root - 1, count, width, compare);
    while (--count) {
        swap(array, array + count * width, width);
        sift(array, 0, count, width, compare);
    }
}
