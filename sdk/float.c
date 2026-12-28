/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

enum { LIMBS = 86, DECIMAL_DIGITS = 800, HEX_DIGITS = 32 };

struct big {
    uint32_t word[LIMBS];
    unsigned used;
};

static void multiply_add(struct big *n, unsigned factor, unsigned digit)
{
    uint64_t carry = digit;
    for (unsigned i = 0; i < n->used; ++i) {
        carry += (uint64_t)n->word[i] * factor;
        n->word[i] = (uint32_t)carry;
        carry >>= 32;
    }
    if (carry) n->word[n->used++] = (uint32_t)carry;
}

static void shift_left(struct big *n, unsigned bits)
{
    unsigned words = bits / 32, shift = bits % 32;
    if (!n->used) return;
    if (shift) {
        uint32_t carry = 0;
        for (unsigned i = 0; i < n->used; ++i) {
            uint32_t word = n->word[i];
            n->word[i] = (word << shift) | carry;
            carry = word >> (32 - shift);
        }
        if (carry) n->word[n->used++] = carry;
    }
    for (unsigned i = n->used; i; --i) n->word[i + words - 1] = n->word[i - 1];
    for (unsigned i = 0; i < words; ++i) n->word[i] = 0;
    n->used += words;
}

static void halve(struct big *n)
{
    uint32_t carry = 0;
    for (unsigned i = n->used; i; --i) {
        uint32_t word = n->word[i - 1];
        n->word[i - 1] = (word >> 1) | carry;
        carry = word << 31;
    }
    if (n->used && !n->word[n->used - 1]) --n->used;
}

static int bits(const struct big *n)
{
    if (!n->used) return 0;
    int count = (n->used - 1) * 32;
    for (uint32_t word = n->word[n->used - 1]; word; word >>= 1) ++count;
    return count;
}

static int compare(const struct big *a, const struct big *b)
{
    if (a->used != b->used) return a->used > b->used ? 1 : -1;
    for (unsigned i = a->used; i; --i) {
        if (a->word[i - 1] != b->word[i - 1])
            return a->word[i - 1] > b->word[i - 1] ? 1 : -1;
    }
    return 0;
}

static void subtract(struct big *a, const struct big *b)
{
    uint64_t borrow = 0;
    for (unsigned i = 0; i < a->used; ++i) {
        if (i < b->used) borrow += b->word[i];
        uint64_t difference = (uint64_t)a->word[i] - borrow;
        a->word[i] = (uint32_t)difference;
        borrow = difference >> 63;
    }
    while (a->used && !a->word[a->used - 1]) --a->used;
}

static double binary64(uint64_t bits)
{
    union { uint64_t raw; double value; } result;
    result.raw = bits;
    return result.value;
}

struct ieee_format { unsigned fraction_bits, bias; };
static const struct ieee_format binary32_format = {23, 127};
static const struct ieee_format binary64_format = {52, 1023};

static uint64_t infinity(const struct ieee_format *format)
{
    return (uint64_t)(2 * format->bias + 1) << format->fraction_bits;
}

static uint64_t outside_range(bool overflow, const struct ieee_format *format)
{
    errno = ERANGE;
    return overflow ? infinity(format) : 0;
}

/* Convert numerator / denominator * 2^scale, rounding to nearest, ties even.
   The decimal limits fit the numerator, denominator and shifted intermediates
   in LIMBS words. Every binary64 rounding midpoint has fewer than 800
   significant decimal digits, so a discarded tail only needs a sticky bit. */
static uint64_t rounded(struct big *numerator, struct big *denominator,
                        int64_t scale, bool sticky, const struct ieee_format *format)
{
    int order = bits(numerator) - bits(denominator);
    struct big shifted;
    if (order < 0) {
        shifted = *numerator;
        shift_left(&shifted, -order);
        if (compare(&shifted, denominator) < 0) --order;
    } else {
        shifted = *denominator;
        shift_left(&shifted, order);
        if (compare(numerator, &shifted) < 0) --order;
    }

    int64_t exponent = scale + order;
    int bias = format->bias, fraction_bits = format->fraction_bits;
    if (exponent > bias || exponent < -bias - fraction_bits)
        return outside_range(exponent > bias, format);
    int field = exponent >= 1 - bias ? (int)exponent + bias : 1;
    int shift = (int)(scale + bias + fraction_bits - field);
    if (shift >= 0) shift_left(numerator, shift);
    else shift_left(denominator, -shift);

    uint64_t fraction = 0;
    int bit = bits(numerator) - bits(denominator);
    if (bit >= 0) {
        shifted = *denominator;
        shift_left(&shifted, bit);
        for (; bit >= 0; --bit) {
            if (compare(numerator, &shifted) >= 0) {
                subtract(numerator, &shifted);
                fraction |= (uint64_t)1 << bit;
            }
            halve(&shifted);
        }
    }
    bool inexact = numerator->used || sticky;
    shift_left(numerator, 1);
    int halfway = compare(numerator, denominator);
    if (halfway > 0 || (halfway == 0 && (sticky || (fraction & 1)))) ++fraction;

    // The implicit leading bit supplies the lowest bit of the exponent.
    uint64_t result = ((uint64_t)(field - 1) << fraction_bits) + fraction;
    if (result == infinity(format) ||
        (result < ((uint64_t)1 << fraction_bits) && inexact)) errno = ERANGE;
    return result;
}

static unsigned digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 16;
}

static bool matches(const char *text, const char *word)
{
    while (*word) {
        if ((*text | 32) != *word) return false;
        ++text;
        ++word;
    }
    return true;
}

static const char *nan_end(const char *text)
{
    if (*text != '(') return text;
    const char *p = text + 1;
    while (digit(*p) < 10 || (*p >= 'a' && *p <= 'z') ||
           (*p >= 'A' && *p <= 'Z') || *p == '_') ++p;
    return *p == ')' ? p + 1 : text;
}

static int64_t read_exponent(const char **text)
{
    const char *p = *text + 1;
    bool negative = *p == '-';
    if (negative || *p == '+') ++p;
    if (digit(*p) >= 10) return 0;
    int64_t value = 0;
    while (digit(*p) < 10) {
        // A larger value cannot be offset by digits in an AArch32 object.
        if (value < ((int64_t)1 << 40)) value = value * 10 + digit(*p);
        ++p;
    }
    *text = p;
    return negative ? -value : value;
}

static uint64_t parse_float(const char *text, char **end, const struct ieee_format *format)
{
    const char *start = text;
    while (*text == ' ' || (*text >= '\t' && *text <= '\r')) ++text;
    unsigned sign_bit = format->fraction_bits + (format->bias == 127 ? 8 : 11);
    uint64_t sign = *text == '-' ? (uint64_t)1 << sign_bit : 0;
    if (*text == '+' || *text == '-') ++text;
    if (matches(text, "inf")) {
        text += 3;
        if (matches(text, "inity")) text += 5;
        if (end) *end = (char *)text;
        return sign | infinity(format);
    }
    if (matches(text, "nan")) {
        if (end) *end = (char *)nan_end(text + 3);
        return sign | infinity(format) | ((uint64_t)1 << (format->fraction_bits - 1));
    }

    bool hex = text[0] == '0' && (text[1] == 'x' || text[1] == 'X') &&
               (digit(text[2]) < 16 || (text[2] == '.' && digit(text[3]) < 16));
    if (hex) text += 2;
    unsigned radix = hex ? 16 : 10;
    unsigned limit = hex ? HEX_DIGITS : DECIMAL_DIGITS;
    struct big numerator = {{0}, 0}, denominator = {{1}, 1};
    bool dot = false, have_digit = false, sticky = false;
    unsigned stored = 0;
    int64_t scale = 0;
    for (;; ++text) {
        if (*text == '.' && !dot) {
            dot = true;
            continue;
        }
        unsigned value = digit(*text);
        if (value >= radix) break;
        have_digit = true;
        if (dot) --scale;
        if (stored < limit) {
            if (stored || value) {
                multiply_add(&numerator, radix, value);
                ++stored;
            }
        } else {
            ++scale;
            sticky = sticky || value;
        }
    }
    if (!have_digit) {
        if (end) *end = (char *)start;
        return 0;
    }
    if (hex) scale *= 4;
    if ((*text | 32) == (hex ? 'p' : 'e')) scale += read_exponent(&text);
    if (end) *end = (char *)text;
    if (!stored) return sign;

    if (!hex) {
        int64_t decimal_order = scale + stored - 1;
        if (decimal_order > 308 || decimal_order < -324)
            return sign | outside_range(decimal_order > 308, format);
        for (int64_t i = 0; i < scale; ++i) multiply_add(&numerator, 5, 0);
        for (int64_t i = 0; i > scale; --i) multiply_add(&denominator, 5, 0);
    }
    return sign | rounded(&numerator, &denominator, scale, sticky, format);
}

float strtof(const char *text, char **end)
{
    union { uint32_t bits; float value; } result;
    result.bits = (uint32_t)parse_float(text, end, &binary32_format);
    return result.value;
}

double strtod(const char *text, char **end)
{
    return binary64(parse_float(text, end, &binary64_format));
}

long double strtold(const char *text, char **end)
{
    return strtod(text, end);
}

double atof(const char *text)
{
    return strtod(text, NULL);
}
