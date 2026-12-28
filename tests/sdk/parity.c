/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <ctype.h>
#include <errno.h>
#include <locale.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int formatted(void)
{
    char small[5], full[32];
    int count = snprintf(small, sizeof small, "%08x", 0x2au);
    int measured = snprintf(NULL, 0, "%s %d", "CPM", 42);
    int written = sprintf(full, "%#06o:%+d", 8u, 3);
    printf("PARITY format %d %s %d %d %s\n", count, small, measured, written, full);
    errno = 0;
    volatile int width = 2147483647;
    int overflow = snprintf(small, sizeof small, "x%*d", width, 1);
    int code = errno;
    printf("PARITY format overflow %d\n", overflow < 0 && code == EOVERFLOW);
    return count == 8 && measured == 6 && written == 9 && overflow < 0 && code == EOVERFLOW;
}

static int memory(void)
{
    char *buffer = calloc(4, 1);
    if (!buffer) return 0;
    int zeroed = buffer[0] == 0 && buffer[1] == 0 && buffer[2] == 0 && buffer[3] == 0;
    memcpy(buffer, "abc", 4);
    volatile size_t huge = (size_t)-1;
    errno = 0;
    void *grown = realloc(buffer, huge);
    int preserved = !grown && errno == ENOMEM && !strcmp(buffer, "abc");
    free(grown ? grown : buffer);
    free(NULL);
    errno = 0;
    void *large = malloc(huge);
    int exhausted = !large && errno == ENOMEM;
    free(large);
    printf("PARITY allocator %d %d %d\n", zeroed, preserved, exhausted);
    return zeroed && preserved && exhausted;
}

static int streams(void)
{
    const char *name = "PARITY.TXT";
    remove(name);
    errno = 0;
    FILE *f = fopen(name, "r");
    int missing = !f && errno == ENOENT;
    if (f) fclose(f);
    f = fopen(name, "w");
    if (!f) return 0;
    int written = fwrite("ABCD", 2, 2, f) == 2 && fputc(256 + '\n', f) == '\n';
    int closed = fclose(f) == 0;
    f = fopen(name, "r");
    if (!f) return 0;
    char line[8], sentinel[2] = "K";
    int full = fgets(line, sizeof line, f) == line && !strcmp(line, "ABCD\n");
    int empty = !fgets(sentinel, sizeof sentinel, f) && feof(f) && !strcmp(sentinel, "K");
    int reset = fseek(f, 0, SEEK_SET) == 0 && !feof(f);
    char bytes[6];
    int bulk = fread(bytes, 2, 3, f) == 2 && !memcmp(bytes, "ABCD\n", 5) && feof(f);
    closed = fclose(f) == 0 && closed;
    int cleaned = remove(name) == 0;
    printf("PARITY streams %d%d%d%d%d%d%d%d\n",
           missing, written, closed, full, empty, reset, bulk, cleaned);
    return missing && written && closed && full && empty && reset && bulk && cleaned;
}

static int conversion(void)
{
    char *tail;
    double value = strtod(" \v-0x1.8p+2!", &tail);
    unsigned syntax = value == -6.0 && *tail == '!';
    errno = 0;
    double ranged = strtod("1e400!", &tail);
    unsigned overflow = ranged > 1e300 && errno == ERANGE && *tail == '!';
    errno = 0;
    long long integer = strtoll("-9223372036854775808!", &tail, 10);
    unsigned bound = integer == (-9223372036854775807LL - 1) && !errno && *tail == '!';
    printf("PARITY conversions %u %u %u\n", syntax, overflow, bound);
    return syntax && overflow && bound;
}

static int locale_checks(void)
{
    const char *name = setlocale(LC_ALL, NULL);
    int initial = name && !strcmp(name, "C");
    name = setlocale(LC_CTYPE, "POSIX");
    int alias = name && (!strcmp(name, "C") || !strcmp(name, "POSIX"));
    struct lconv *locale = localeconv();
    int numeric = !strcmp(locale->decimal_point, ".") && !*locale->thousands_sep &&
                  !*locale->grouping && !*locale->currency_symbol &&
                  locale->frac_digits == ((char)-1 < 0 ? 127 : 255);
    unsigned hash = 0;
    for (int c = EOF; c <= 255; ++c) {
        unsigned flags = (isalnum(c) != 0) | ((isalpha(c) != 0) << 1) |
            ((isblank(c) != 0) << 2) | ((iscntrl(c) != 0) << 3) |
            ((isdigit(c) != 0) << 4) | ((isgraph(c) != 0) << 5) |
            ((islower(c) != 0) << 6) | ((isprint(c) != 0) << 7) |
            ((ispunct(c) != 0) << 8) | ((isspace(c) != 0) << 9) |
            ((isupper(c) != 0) << 10) | ((isxdigit(c) != 0) << 11);
        hash = hash * 31 + flags;
        hash = hash * 31 + (unsigned)toupper(c);
        hash = hash * 31 + (unsigned)tolower(c);
    }
    printf("PARITY locale %d %d %d %08x\n", initial, alias, numeric, hash);
    return initial && alias && numeric;
}

static int diagnostics(void)
{
    static const int codes[] = {
        0, ENOENT, EIO, EBADF, ENOMEM, EACCES, EEXIST, ENODEV,
        EINVAL, EMFILE, ENOSPC, EROFS, ERANGE, EOVERFLOW, -999
    };
    for (unsigned i = 0; i < sizeof codes / sizeof *codes; ++i) {
        const char *message = strerror(codes[i]);
        if (!message || !*message) return 0;
        printf("ERRTEXT %s\n", message);
    }
    errno = EINVAL;
    if (fflush(stdout)) return 0;
    perror("ERRTEXT perror");
    return errno == EINVAL;
}

static int float_io(void)
{
    char out[80];
    int count = snprintf(out, sizeof out, "% .3g %#.0f %.2e %a %A",
                         0.001234, 2.0, -1234.0, 3.0, 0.5);
    printf("PARITY float output %d %s\n", count, out);
    float first = 0;
    double second = 0;
    long double third = 0;
    int integer = 0;
    char word[5], final;
    int assigned = sscanf(" 1.0000000596046448 -0x1.8p+2 2.5 012 abc!",
                          "%f %la %Lf %i %3[a-z]%c", &first, &second, &third,
                          &integer, word, &final);
    union { float value; unsigned bits; } single;
    single.value = first;
    int scanned = assigned == 6 && single.bits == 0x3f800001 && second == -6.0 &&
                  third == 2.5L && integer == 10 && !strcmp(word, "abc") && final == '!';
    printf("PARITY float scan %d %d %08x\n", assigned, scanned, single.bits);
    FILE *file = fopen("FLOATIO.TXT", "w");
    if (!file) return 0;
    int written = fprintf(file, " %.1f,rest", 12.5);
    if (fclose(file) || written != 10) return 0;
    file = fopen("FLOATIO.TXT", "r");
    if (!file) return 0;
    int file_scanned = fscanf(file, "%lf", &second) == 1 && second == 12.5 &&
                       fgetc(file) == ',' && fscanf(file, "%4s", word) == 1 && !strcmp(word, "rest");
    int closed = fclose(file) == 0 && remove("FLOATIO.TXT") == 0;
    printf("PARITY float file %d %d\n", file_scanned, closed);
    return count > 0 && scanned && file_scanned && closed;
}

static int via_vprintf(const char *fmt, ...)
{
    va_list list;
    va_start(list, fmt);
    int count = vprintf(fmt, list);
    va_end(list);
    return count;
}

static int console_scan(void)
{
    char word[5];
    float first;
    double second;
    if (scanf("%f %lf %4s", &first, &second, word) != 3 ||
        first != -3.5f || second != 4.25 || strcmp(word, "DONE") || getchar() != '\n') return 1;
    return via_vprintf("Console read %.1f %.2f %s\n", (double)first, second, word) == 28 ? 0 : 2;
}

static int temperature(void)
{
    float c;
    printf("Enter temperature in C: ");
    if (scanf("%f", &c) != 1) {
        puts("Invalid temperature");
        return 1;
    }
    float f = c * 1.8f + 32.0f;
    printf("Temperature in F: %.6f\n", (double)f);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "SCANSTD")) return console_scan();
    if (argc > 1 && !strcmp(argv[1], "TEMP")) return temperature();
#ifdef __GLIBC__
    puts("REFERENCE glibc");
#endif
    if (!formatted() || !memory() || !streams() || !conversion() ||
        !locale_checks() || !diagnostics() || !float_io()) return 1;
    puts("PARITY OK");
    return 0;
}
