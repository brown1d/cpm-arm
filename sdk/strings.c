/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <string.h>
#include <errno.h>

size_t strlen(const char *s)
{
    size_t n = 0;
    while (s[n]) ++n;
    return n;
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return (unsigned char)*a - (unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
    while (n && *a && *a == *b) { ++a; ++b; --n; }
    return n ? (unsigned char)*a - (unsigned char)*b : 0;
}

char *strcpy(char *dst, const char *src)
{
    char *out = dst;
    while ((*dst++ = *src++) != 0) {}
    return out;
}

char *strncpy(char *dst, const char *src, size_t n)
{
    char *out = dst;
    while (n && *src) { *dst++ = *src++; --n; }
    while (n--) *dst++ = 0;
    return out;
}

char *strcat(char *dst, const char *src) { strcpy(dst + strlen(dst), src); return dst; }

char *strncat(char *dest, const char *source, size_t count)
{
    char *end = dest + strlen(dest);
    while (count-- && *source) *end++ = *source++;
    *end = '\0';
    return dest;
}

char *strchr(const char *s, int c)
{
    do {
        if ((unsigned char)*s == (unsigned char)c) return (char *)s;
    } while (*s++);
    return NULL;
}

char *strrchr(const char *s, int c)
{
    const char *found = NULL;
    do {
        if ((unsigned char)*s == (unsigned char)c) found = s;
    } while (*s++);
    return (char *)found;
}

char *strstr(const char *s, const char *needle)
{
    size_t n = strlen(needle);
    do {
        if (!strncmp(s, needle, n)) return (char *)s;
    } while (*s++);
    return NULL;
}

void *memmove(void *dst, const void *src, size_t n)
{
    unsigned char *a = dst;
    const unsigned char *b = src;
    if ((uintptr_t)a <= (uintptr_t)b)
        for (size_t i = 0; i < n; ++i) a[i] = b[i];
    else
        while (n) { --n; a[n] = b[n]; }
    return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *p = a, *q = b;
    while (n && *p == *q) { ++p; ++q; --n; }
    return n ? *p - *q : 0;
}

void *memchr(const void *p, int byte, size_t n)
{
    const unsigned char *s = p;
    while (n--) {
        if (*s == (unsigned char)byte) return (void *)s;
        ++s;
    }
    return NULL;
}

char *strerror(int error)
{
    switch (error) {
    case ENOENT: return "File not found";
    case ENOMEM: return "Out of memory";
    case EACCES: return "Disk or file is read-only";
    case ENOSPC: return "Disk or directory is full";
    case EINVAL: return "Invalid argument";
    case ERANGE: return "Result out of range";
    default: return "CP/M I/O error";
    }
}
