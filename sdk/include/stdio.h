/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_STDIO_H
#define CPM_STDIO_H
#include <stddef.h>
#include <stdarg.h>
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
typedef struct cpm_file FILE;
extern FILE *stdin, *stdout, *stderr;
FILE *fopen(const char *, const char *);
int fclose(FILE *);
int fflush(FILE *);
int fgetc(FILE *);
int fputc(int, FILE *);
int ungetc(int, FILE *);
char *fgets(char *, int, FILE *);
int fputs(const char *, FILE *);
int getc(FILE *);
int putc(int, FILE *);
int getchar(void);
int putchar(int);
int puts(const char *);
void perror(const char *);
size_t fread(void *, size_t, size_t, FILE *);
size_t fwrite(const void *, size_t, size_t, FILE *);
int fseek(FILE *, long, int);
long ftell(FILE *);
void rewind(FILE *);
int feof(FILE *);
int ferror(FILE *);
void clearerr(FILE *);
int remove(const char *);
int rename(const char *, const char *);
#if defined(__GNUC__) && !defined(__TINYC__)
#define CPM_PRINTF(index, first) __attribute__((format(__printf__, index, first)))
#define CPM_SCANF(index, first) __attribute__((format(__scanf__, index, first)))
#else
#define CPM_PRINTF(index, first)
#define CPM_SCANF(index, first)
#endif
int printf(const char *, ...) CPM_PRINTF(1, 2);
int vprintf(const char *, va_list) CPM_PRINTF(1, 0);
int fprintf(FILE *, const char *, ...) CPM_PRINTF(2, 3);
int vfprintf(FILE *, const char *, va_list) CPM_PRINTF(2, 0);
int snprintf(char *, size_t, const char *, ...) CPM_PRINTF(3, 4);
int vsnprintf(char *, size_t, const char *, va_list) CPM_PRINTF(3, 0);
int sprintf(char *, const char *, ...) CPM_PRINTF(2, 3);
int scanf(const char *, ...) CPM_SCANF(1, 2);
int fscanf(FILE *, const char *, ...) CPM_SCANF(2, 3);
int sscanf(const char *, const char *, ...) CPM_SCANF(2, 3);
int vscanf(const char *, va_list) CPM_SCANF(1, 0);
int vfscanf(FILE *, const char *, va_list) CPM_SCANF(2, 0);
int vsscanf(const char *, const char *, va_list) CPM_SCANF(2, 0);
#undef CPM_PRINTF
#undef CPM_SCANF
#endif
