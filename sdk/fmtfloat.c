/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"

/* An exact binary64 value needs fewer than 800 significant decimal digits. */
struct digits {
    char text[800];
    int length, point;
};

static void trim_zeroes(struct digits *number)
{
    while (number->length > 1 && number->text[number->length - 1] == '0')
        --number->length;
}

static void decimal_digits(struct digits *number, uint64_t mantissa, int exponent)
{
    if (!mantissa) {
        number->text[0] = '0';
        number->length = number->point = 1;
        return;
    }
    int length = 0;
    while (mantissa) {
        uint64_t remainder;
        mantissa = cpm_udivmod(mantissa, 10, &remainder);
        number->text[length++] = (char)remainder;
    }
    unsigned factor = exponent < 0 ? 5 : 2;
    int steps = exponent < 0 ? -exponent : exponent;
    for (int step = 0; step < steps; ++step) {
        unsigned carry = 0;
        for (int i = 0; i < length; ++i) {
            unsigned value = (unsigned)number->text[i] * factor + carry;
            number->text[i] = value % 10;
            carry = value / 10;
        }
        if (carry) number->text[length++] = carry;
    }
    for (int i = 0; i < length / 2; ++i) {
        char digit = number->text[i];
        number->text[i] = '0' + number->text[length - i - 1];
        number->text[length - i - 1] = '0' + digit;
    }
    if (length & 1) number->text[length / 2] += '0';
    number->length = length;
    number->point = length + (exponent < 0 ? exponent : 0);
    trim_zeroes(number);
}

static void round_decimal(struct digits *number, int64_t retained)
{
    if (retained >= number->length) return;
    bool increment = false;
    if (retained >= 0) {
        int cut = (int)retained;
        char next = number->text[cut];
        increment = next > '5' || (next == '5' &&
                    (cut + 1 < number->length || (cut && (number->text[cut - 1] & 1))));
        while (cut && increment && number->text[cut - 1] == '9') {
            number->text[--cut] = '0';
        }
        if (cut) {
            if (increment) ++number->text[cut - 1];
            number->length = cut;
            trim_zeroes(number);
            return;
        }
    }
    number->text[0] = increment ? '1' : '0';
    number->length = 1;
    number->point = increment ? number->point + 1 : 1;
}

static void hex_digits(struct digits *number, uint64_t mantissa, int precision, bool upper)
{
    if (precision >= 0 && precision < 13) {
        int shift = 52 - 4 * precision;
        uint64_t retained = mantissa >> shift;
        uint64_t mask = ((uint64_t)1 << shift) - 1;
        uint64_t discarded = mantissa & mask;
        uint64_t halfway = (uint64_t)1 << (shift - 1);
        if (discarded > halfway || (discarded == halfway && (retained & 1))) ++retained;
        mantissa = retained << shift;
    }
    const char *alphabet = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    for (int i = 0; i < 14; ++i) number->text[i] = alphabet[mantissa >> (52 - i * 4) & 15];
    number->length = 14;
    number->point = 1;
    trim_zeroes(number);
}

static size_t exponent_text(char *text, char marker, int exponent, unsigned minimum)
{
    text[0] = marker;
    text[1] = exponent < 0 ? '-' : '+';
    unsigned value = exponent < 0 ? -exponent : exponent;
    char reverse[5];
    unsigned count = 0;
    do {
        reverse[count++] = '0' + value % 10;
        value /= 10;
    } while (value || count < minimum);
    for (unsigned i = 0; i < count; ++i) text[i + 2] = reverse[count - i - 1];
    return count + 2;
}

static void emit_digits(struct output *out, const struct digits *number, int index, size_t count)
{
    if (index < 0) {
        size_t leading = (unsigned)-index;
        if (leading > count) leading = count;
        cpm_emit(out, NULL, '0', leading);
        count -= leading;
        index += (int)leading;
    }
    if (count && index < number->length) {
        size_t available = number->length - index;
        if (available > count) available = count;
        cpm_emit(out, number->text + index, 0, available);
        count -= available;
    }
    cpm_emit(out, NULL, '0', count);
}

static void emit_special(struct output *out, const char *word, char sign,
                         unsigned width, unsigned flags)
{
    unsigned length = 3 + (sign != 0);
    unsigned padding = width > length ? width - length : 0;
    if (!(flags & FMT_LEFT)) cpm_emit(out, NULL, ' ', padding);
    if (sign) cpm_emit(out, NULL, sign, 1);
    cpm_emit(out, word, 0, 3);
    if (flags & FMT_LEFT) cpm_emit(out, NULL, ' ', padding);
}

void cpm_format_float(struct output *out, double value, char spec,
                      unsigned width, int precision, unsigned flags)
{
    union { double value; uint64_t bits; } raw;
    raw.value = value;
    char sign = (raw.bits >> 63) ? '-' : (flags & FMT_PLUS) ? '+' : (flags & FMT_SPACE) ? ' ' : 0;
    bool upper = spec >= 'A' && spec <= 'Z';
    spec |= 32;
    unsigned biased = raw.bits >> 52 & 0x7ff;
    uint64_t mantissa = raw.bits & (((uint64_t)1 << 52) - 1);
    if (biased == 0x7ff) {
        emit_special(out, mantissa ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf"),
                     sign, width, flags);
        return;
    }
    int exponent = biased ? (int)biased - 1023 : mantissa ? -1022 : 0;
    if (biased) mantissa |= (uint64_t)1 << 52;
    struct digits number;
    char suffix[8];
    size_t suffix_length = 0;
    size_t fractional;
    int point;
    bool hex = spec == 'a';
    if (hex) {
        hex_digits(&number, mantissa, precision, upper);
        fractional = precision < 0 ? (size_t)(number.length - 1) : (size_t)precision;
        point = 1;
        suffix_length = exponent_text(suffix, upper ? 'P' : 'p', exponent, 1);
    } else {
        decimal_digits(&number, mantissa, exponent - 52);
        if (precision < 0) precision = 6;
        if (spec == 'g' && precision == 0) precision = 1;
        int64_t retained = precision;
        if (spec == 'f') retained += number.point;
        if (spec == 'e') ++retained;
        round_decimal(&number, retained);
        int power = number.point - 1;
        bool scientific = spec == 'e' || (spec == 'g' && (power < -4 || power >= precision));
        point = scientific ? 1 : number.point;
        if (scientific) suffix_length = exponent_text(suffix, upper ? 'E' : 'e', power, 2);
        if (spec == 'g') {
            int64_t shown = (flags & FMT_ALT) ? precision : number.length;
            fractional = shown > point ? (size_t)(shown - point) : 0;
        } else fractional = precision;
    }
    bool dot = fractional || (flags & FMT_ALT);
    size_t whole = point > 0 ? point : 1;
    size_t length = (sign != 0) + (hex ? 2 : 0) + whole + dot + fractional + suffix_length;
    size_t padding = width > length ? width - length : 0;
    bool zero = (flags & FMT_ZERO) && !(flags & FMT_LEFT);
    if (!(flags & FMT_LEFT) && !zero) cpm_emit(out, NULL, ' ', padding);
    if (sign) cpm_emit(out, NULL, sign, 1);
    if (hex) cpm_emit(out, upper ? "0X" : "0x", 0, 2);
    if (zero) cpm_emit(out, NULL, '0', padding);
    emit_digits(out, &number, point > 0 ? 0 : point - 1, whole);
    if (dot) cpm_emit(out, NULL, '.', 1);
    emit_digits(out, &number, point, fractional);
    cpm_emit(out, suffix, 0, suffix_length);
    if (flags & FMT_LEFT) cpm_emit(out, NULL, ' ', padding);
}
