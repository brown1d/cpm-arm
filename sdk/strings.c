/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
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

static char *substring_scan(const char *s, const char *needle, size_t n)
{
    do {
        if (!strncmp(s, needle, n)) return (char *)s;
    } while (*s++);
    return NULL;
}

char *strstr(const char *s, const char *needle)
{
    if (!*needle) return (char *)s;
    if (!needle[1]) return strchr(s, *needle);
    size_t length = strlen(needle);
    size_t local[64], *prefix = local;
    if (length > sizeof local / sizeof *local) {
        if (length > SIZE_MAX / sizeof *prefix) return substring_scan(s, needle, length);
        int previous_error = errno;
        prefix = malloc(length * sizeof *prefix);
        if (!prefix) {
            errno = previous_error;
            return substring_scan(s, needle, length);
        }
    }
    prefix[0] = 0;
    for (size_t i = 1, matched = 0; i < length; ++i) {
        while (matched && needle[i] != needle[matched]) matched = prefix[matched - 1];
        if (needle[i] == needle[matched]) ++matched;
        prefix[i] = matched;
    }
    const char *result = NULL;
    for (size_t matched = 0; *s; ++s) {
        while (matched && *s != needle[matched]) matched = prefix[matched - 1];
        if (*s == needle[matched] && ++matched == length) {
            result = s + 1 - length;
            break;
        }
    }
    if (prefix != local) free(prefix);
    return (char *)result;
}

char *strdup(const char *s)
{
    size_t size = strlen(s) + 1;
    char *copy = malloc(size);
    return copy ? memcpy(copy, s, size) : NULL;
}

size_t strlcpy(char *dst, const char *src, size_t size)
{
    size_t length = strlen(src);
    if (size) {
        size_t copied = length < size ? length : size - 1;
        memcpy(dst, src, copied);
        dst[copied] = '\0';
    }
    return length;
}

size_t strlcat(char *dst, const char *src, size_t size)
{
    size_t length = 0;
    while (length < size && dst[length]) ++length;
    if (length == size) return size + strlen(src);
    return length + strlcpy(dst + length, src, size - length);
}

size_t strcspn(const char *s, const char *reject)
{
    size_t length = 0;
    while (s[length] && !strchr(reject, s[length])) ++length;
    return length;
}

char *strpbrk(const char *s, const char *accept)
{
    s += strcspn(s, accept);
    return *s ? (char *)s : NULL;
}

int strcoll(const char *a, const char *b) { return strcmp(a, b); }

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
    static char unknown[32];
    switch (error) {
    case 0: return "Success";
    case ENOENT: return "No such file or directory";
    case EIO: return "Input/output error";
    case EBADF: return "Bad file descriptor";
    case ENOMEM: return "Cannot allocate memory";
    case EACCES: return "Permission denied";
    case EEXIST: return "File exists";
    case ENODEV: return "No such device";
    case EMFILE: return "Too many open files";
    case ENOSPC: return "No space left on device";
    case EROFS: return "Read-only file system";
    case EINVAL: return "Invalid argument";
    case ERANGE: return "Numerical result out of range";
    case EOVERFLOW: return "Value too large for defined data type";
    default:
        snprintf(unknown, sizeof unknown, "Unknown error %d", error);
        return unknown;
    }
}
