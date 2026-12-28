/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <errno.h>
#include <cpm.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t raw(double value)
{
    union { double value; uint64_t bits; } number;
    number.value = value;
    return number.bits;
}

static int floating(void)
{
    static const struct {
        const char *input, *tail;
        uint64_t bits;
        int error;
    } cases[] = {
        {"\v-3.125e1tail", "tail", 0xc03f400000000000ULL, 0},
        {"2.5e+", "e+", 0x4004000000000000ULL, 0},
        {"0x1.8p+2", "", 0x4018000000000000ULL, 0},
        {"0x.p1", "x.p1", 0, 0},
        {"  -.", "  -.", 0, 0},
        {"-0e999999999999999", "", 0x8000000000000000ULL, 0},
        {"infINITY!", "!", 0x7ff0000000000000ULL, 0},
        {"nan(value_23)!", "!", 0x7ff8000000000000ULL, 0},
        {"0x1.fffffffffffffp1023", "", 0x7fefffffffffffffULL, 0},
        {"0x1.fffffffffffff8p1023", "", 0x7ff0000000000000ULL, ERANGE},
        {"0x1.00000000000008p0", "", 0x3ff0000000000000ULL, 0},
        {"0x1.0000000000000800000000000000000000001p0", "", 0x3ff0000000000001ULL, 0},
        {"0x1p-1074", "", 1, 0},
        {"5e-324", "", 1, ERANGE},
        {"-0x1p-1075", "", 0x8000000000000000ULL, ERANGE},
        {"-1e309", "", 0xfff0000000000000ULL, ERANGE},
    };
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        char *end;
        errno = 0;
        uint64_t value = raw(strtod(cases[i].input, &end));
        if (value != cases[i].bits || errno != cases[i].error || strcmp(end, cases[i].tail)) {
            printf("Floating case %u failed\n", i);
            return 0;
        }
    }
    return raw(atof(".125")) == 0x3fc0000000000000ULL;
}

static int integers(void)
{
    char *end;
    errno = 0;
    if (strtoull("-18446744073709551616!", &end, 10) != ~0ULL ||
        *end != '!' || errno != ERANGE) return 0;
    errno = 0;
    if (strtoul("-4294967296", NULL, 10) != UINT32_MAX || errno != ERANGE) return 0;
    errno = 0;
    if (strtoull("-18446744073709551615", NULL, 10) != 1 || errno) return 0;
    if (strtol("-2147483648", NULL, 10) != INT32_MIN || errno ||
        strtoll("-9223372036854775808", NULL, 10) != (-9223372036854775807LL - 1) ||
        errno || atoi("2147483647") != INT32_MAX) return 0;
    if (strtol("0xZ", &end, 0) || *end != 'x' || errno ||
        strtol("0x12?", &end, 0) != 18 || *end != '?') return 0;
    return strtol("10", &end, 1) == 0 && *end == '1' && errno == EINVAL;
}

static const int *sort_begin, *sort_end;
static int invalid_element;

static int ascending(const void *a, const void *b)
{
    if ((uintptr_t)a < (uintptr_t)sort_begin || (uintptr_t)a >= (uintptr_t)sort_end ||
        (uintptr_t)b < (uintptr_t)sort_begin || (uintptr_t)b >= (uintptr_t)sort_end) {
        invalid_element = 1;
        return 0;
    }
    return *(const int *)a - *(const int *)b;
}

static int sorting(void)
{
    int items[17];
    sort_begin = items;
    for (unsigned count = 0; count <= sizeof items / sizeof *items; ++count) {
        sort_end = items + count;
        for (unsigned i = 0; i < count; ++i) items[i] = count - i;
        qsort(items, count, sizeof *items, ascending);
        if (invalid_element) return 0;
        for (unsigned i = 0; i < count; ++i)
            if (items[i] != (int)i + 1) return 0;
    }
    return 1;
}

static int strings(void)
{
    char dst[8] = "1234567";
    if (strncpy(dst, "xy", 5) != dst || memcmp(dst, "xy\0\0\0" "67", 8)) return 0;
    if (strncpy(dst, "abc", 3) != dst || memcmp(dst, "abc\0", 4)) return 0;
    dst[3] = '!';
    if (strncpy(dst, "ABCD", 3) != dst || memcmp(dst, "ABC!", 4)) return 0;
    if (strncmp("\xff", "\x7f", 1) <= 0 || strncmp("a", "b", 1) >= 0 ||
        strncmp("a", "b", 0) || !strchr("", 0)) return 0;
    if (strlcpy(dst, "longer", 4) != 6 || strcmp(dst, "lon") ||
        strlcat(dst, "gtext", 5) != 8 || strcmp(dst, "long") ||
        strlcat(dst, "!", 2) != 3 || strcmp(dst, "long") ||
        strlcpy(dst, "", sizeof dst) || *dst) return 0;

    const char *source = "abca";
    if (strcspn(source, "cx") != 2 || strcspn(source, "") != 4 ||
        strpbrk(source, "cx") != source + 2 || strpbrk(source, "") ||
        strrchr(source, 'a') != source + 3 || strcoll("a", "b") >= 0 ||
        strstr(source, "") != source || strstr(source, "ca") != source + 2) return 0;
    char *copy = strdup(source);
    int copied = copy && copy != source && !strcmp(source, copy);
    free(copy);
    if (!copied) return 0;

    char needle[128], haystack[256];
    memset(needle, 'a', sizeof needle);
    memset(haystack, 'a', sizeof haystack);
    needle[126] = haystack[254] = 'b';
    needle[127] = haystack[255] = '\0';
    if (strstr(haystack, needle) != haystack + 128) return 0;
    needle[126] = 'c';
    if (strstr(haystack, needle)) return 0;
    return memmove(dst + 1, dst, 3) == dst + 1 &&
           memmove(dst, dst + 1, 3) == dst && memchr(dst, 0, 3) == dst;
}

static int memory(void)
{
    unsigned start = cpm_heap_used();
    free(NULL);
    if (cpm_heap_used() != start) return 0;
    unsigned char *a = malloc(32), *b = malloc(32), *c = calloc(4, 8);
    if (!a || !b || !c || ((uintptr_t)a & 7) || cpm_heap_used() < start + 96)
        return 0;
    for (unsigned i = 0; i < 32; ++i) if (c[i]) return 0;
    memset(c, 0x85, 32);
    errno = 0;
    if (realloc(c, SIZE_MAX) || errno != ENOMEM || c[31] != 0x85) return 0;
    errno = 0;
    if (calloc(SIZE_MAX, 2) || errno != ENOMEM) return 0;
    unsigned char *larger = realloc(c, 1024);
    if (!larger) return 0;
    for (unsigned i = 0; i < 32; ++i) if (larger[i] != 0x85) return 0;

    unsigned reserved = cpm_heap_peak();
    uintptr_t first = (uintptr_t)a;
    free(b);
    free(a);
    void *merged = malloc(64);
    if ((uintptr_t)merged != first || cpm_heap_peak() != reserved) return 0;
    free(merged);
    free(larger);
    if (cpm_heap_used() != start || cpm_heap_peak() != reserved) return 0;

    void *blocks[16];
    unsigned count = 0;
    errno = 0;
    while (count < sizeof blocks / sizeof *blocks) {
        blocks[count] = malloc(1u << 20);
        if (!blocks[count]) break;
        ++count;
    }
    if (!count || count == sizeof blocks / sizeof *blocks || errno != ENOMEM ||
        cpm_heap_used() < start + (count << 20)) return 0;
    reserved = cpm_heap_peak();
    while (count) free(blocks[--count]);
    return cpm_heap_used() == start && cpm_heap_peak() == reserved;
}

static int formatting(void)
{
    char guarded[] = "!xxxx?";
    char *buffer = guarded + 1;
    if (snprintf(buffer, 4, "%s", "abcde") != 5 ||
        memcmp(guarded, "!abc\0?", sizeof guarded)) return 0;
    if (snprintf(buffer, 1, "ab") != 2 || *buffer || guarded[2] != 'b' ||
        snprintf(NULL, 0, "%s", "abc") != 3) return 0;
    errno = 0;
    if (snprintf(NULL, 1, "x") >= 0 || errno != EINVAL) return 0;

    char fixed[3] = {'a', 'b', 'c'};
    if (snprintf(buffer, 4, "%.3s", fixed) != 3 || strcmp(buffer, "abc")) return 0;
    if (snprintf(buffer, 4, "%.*s", 0, fixed) || *buffer) return 0;
    if (snprintf(buffer, 4, "%9000d", 1) != 9000 || strcmp(buffer, "   ") ||
        snprintf(buffer, 4, "%.9000d", 1) != 9000 || strcmp(buffer, "000") ||
        snprintf(buffer, 4, "%*d", -9000, 1) != 9000 || strcmp(buffer, "1  ")) return 0;
    if (snprintf(NULL, 0, "%*d", INT32_MAX, 1) != INT32_MAX) return 0;
    errno = 0;
    if (snprintf(buffer, 4, "%2147483648d", 0) >= 0 || errno != EOVERFLOW) return 0;
    errno = 0;
    if (snprintf(buffer, 4, "x%*d", INT32_MAX, 1) >= 0 || errno != EOVERFLOW) return 0;
    errno = 0;
    if (snprintf(buffer, 4, "%*d", INT32_MIN, 1) >= 0 || errno != EOVERFLOW) return 0;

    char longer[96];
    if (snprintf(longer, sizeof longer, "%hhd %hhu %hd %hu %zu %zd",
                 (signed char)-1, (unsigned char)255, (short)-2,
                 (unsigned short)65534, (size_t)7, (ptrdiff_t)-8) != 20 ||
        strcmp(longer, "-1 255 -2 65534 7 -8")) return 0;
    snprintf(longer, sizeof longer, "%#.0o %#.3o %#.1o %+05d %%-%.0d %lld",
             0u, 8u, 8u, -3, 0, -9223372036854775807LL - 1);
    if (strcmp(longer, "0 010 010 -0003 %- -9223372036854775808")) return 0;

    // A dynamic format keeps the compiler from diagnosing these runtime tests.
    const char *unsupported[] = {"%n", "%*n", "%.*", "%ls", "%z", "%"};
    for (unsigned i = 0; i < sizeof unsupported / sizeof *unsupported; ++i) {
        int untouched = 27;
        errno = 0;
        if (snprintf(buffer, 4, unsupported[i], &untouched) >= 0 ||
            errno != EINVAL || *buffer || untouched != 27) return 0;
    }
    FILE *stream = fopen("C:SDK.TXT", "r");
    if (!stream) return 0;
    errno = 0;
    int result = fprintf(stream, "%d", 1);
    int write_error = errno;
    return !fclose(stream) && result < 0 && write_error == EBADF;
}

int main(void)
{
    if (!floating()) puts("CLIB floating conversion failed");
    else if (!integers()) puts("CLIB integer conversion failed");
    else if (!sorting()) puts("CLIB sorting failed");
    else if (!strings()) puts("CLIB strings failed");
    else if (!memory()) puts("CLIB memory failed");
    else if (!formatting()) puts("CLIB formatting failed");
    else {
        puts("SDK numeric, string, heap and format tests OK");
        return 0;
    }
    return 1;
}
