/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cpm.h>
#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/time.h>

int cpm_open_input(const char *);
FILE *cpm_stream(unsigned);

int open(const char *path, int mode, ...)
{
    if (mode) { errno = EINVAL; return -1; }
    char mapped[16];
    const char *name = path;
    unsigned n = 0;
    if (path[0] && path[1] == ':') {
        mapped[n++] = path[0];
        mapped[n++] = ':';
        name += 2;
        if (*name == '/') ++name;
    }
    size_t length = strlen(name);
    if (length + n >= sizeof mapped || strchr(name, '/')) { errno = ENOENT; return -1; }
    strcpy(mapped + n, name);
    return cpm_open_input(mapped);
}
ssize_t read(int fd, void *bytes, size_t count)
{
    FILE *file = cpm_stream(fd);
    if (!file) { errno = EBADF; return -1; }
    size_t size = fread(bytes, 1, count, file);
    return !size && ferror(file) ? -1 : (ssize_t)size;
}
off_t lseek(int fd, off_t offset, int whence)
{
    FILE *file = cpm_stream(fd);
    return !file || fseek(file, offset, whence) ? -1 : ftell(file);
}
int close(int fd) { return fclose(cpm_stream(fd)); }
char *getcwd(char *buffer, size_t n)
{
    if (n < 3) { errno = ERANGE; return NULL; }
    buffer[0] = (char)('A' + cpm_bdos(25, 0));
    buffer[1] = ':';
    buffer[2] = 0;
    return buffer;
}
char *getenv(const char *name) { (void)name; return NULL; }

time_t time(time_t *out) { if (out) *out = 0; return 0; }
struct tm *localtime(const time_t *ignored)
{
    static struct tm stamp = {.tm_mday = 1, .tm_year = 70};
    (void)ignored;
    return &stamp;
}
int gettimeofday(struct timeval *stamp, void *ignored)
{
    (void)ignored;
    stamp->tv_sec = stamp->tv_usec = 0;
    return 0;
}

double ldexp(double number, int exponent)
{
    if (exponent > 2048) exponent = 2048;
    if (exponent < -2048) exponent = -2048;
    while (exponent > 0) { number *= 2.; --exponent; }
    while (exponent < 0) { number *= .5; ++exponent; }
    return number;
}

double strtod(const char *text, char **end)
{
    const char *start = text;
    while (*text == ' ' || *text == '\t') ++text;
    bool neg = *text == '-';
    if (*text == '+' || *text == '-') ++text;
    double value = 0;
    int scale = 0;
    bool dot = false, have_digit = false;
    for (;;) {
        if (!dot && *text == '.') dot = true;
        else if (*text >= '0' && *text <= '9') {
            value = value * 10 + (*text - '0');
            if (dot) --scale;
            have_digit = true;
        } else break;
        ++text;
    }
    if (have_digit && (*text == 'e' || *text == 'E')) {
        char *tail;
        long exponent = strtol(text + 1, &tail, 10);
        if (tail != text + 1) {
            if (exponent > 400) exponent = 400;
            if (exponent < -400) exponent = -400;
            scale += (int)exponent;
            text = tail;
        }
    }
    if (end) *end = (char *)(have_digit ? text : start);
    while (scale > 0) { value *= 10.; --scale; }
    while (scale < 0) { value *= .1; ++scale; }
    return neg ? -value : value;
}
float strtof(const char *text, char **end) { return (float)strtod(text, end); }
long double strtold(const char *text, char **end) { return (long double)strtod(text, end); }
