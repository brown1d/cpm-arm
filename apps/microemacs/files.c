/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cpm.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../arm/utility.h"
#include "estruct.h"
#include "edef.h"
#include "port.h"

extern int bclear(BUFFER *);
extern int mlyesno(char *);

static FILE *help_stream;
static char line_text[ME_LINE_LIMIT];

int me_name(const char *input, char *output)
{
    char upper[16];
    size_t length = strlen(input);
    if (!length || length >= sizeof upper) return 0;
    for (size_t i = 0; i < length; ++i) {
        char c = input[i];
        upper[i] = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
    }
    upper[length] = 0;
    const char *text = upper;
    struct file_name name;
    if (!parse_name(&text, &name) || *text || !name.drive) return 0;
    *output++ = 'A' + name.drive - 1;
    *output++ = ':';
    for (size_t i = 0; i < sizeof name.stem && name.stem[i] != ' '; ++i)
        *output++ = name.stem[i];
    if (name.ext[0] != ' ') {
        *output++ = '.';
        for (size_t i = 0; i < sizeof name.ext && name.ext[i] != ' '; ++i)
            *output++ = name.ext[i];
    }
    *output = 0;
    return 1;
}

int ffropen(char *name)
{
    help_stream = fopen(name, "rb");
    return help_stream ? FIOSUC : errno == ENOENT ? FIOFNF : FIOERR;
}

int ffclose(void)
{
    if (!help_stream) return FIOERR;
    int result = fclose(help_stream);
    help_stream = NULL;
    return result ? FIOERR : FIOSUC;
}

/* Inspect binary records so a Ctrl-Z can only hide permitted padding. */
static const char *load_lines(FILE *file, LINE *head, unsigned *count, int *final_nl)
{
    unsigned used = 0;
    int c;
    for (;;) {
        c = fgetc(file);
        if (c == '\r') {
            if (fgetc(file) != '\n') return "Bare carriage return in file";
            c = '\n';
        }
        if (c == 26) {
            while ((c = fgetc(file)) == 26 || c == 0) {}
            if (c != EOF) return "Data follows CP/M text EOF";
        }
        if (c == EOF && ferror(file)) return "File read error";
        if (c == '\n' || c == EOF) {
            if (used || c == '\n') {
                LINE *line = lalloc(used);
                if (!line) return "Out of editor memory";
                memcpy(line->l_text, line_text, used);
                line->l_bp = head->l_bp;
                line->l_fp = head;
                head->l_bp->l_fp = line;
                head->l_bp = line;
                ++*count;
                *final_nl = c == '\n';
            }
            if (c == EOF) return NULL;
            used = 0;
        } else {
            if (c != '\t' && (c < ' ' || c > '~')) return "File contains non-text bytes";
            if (used == sizeof line_text) return "Line exceeds 8192 bytes";
            line_text[used++] = c;
        }
    }
}

static void dispose(LINE *head)
{
    for (LINE *line = head->l_fp; line != head;) {
        LINE *next = line->l_fp;
        free(line);
        line = next;
    }
}

/* Splice a temporary list in before a real line or the buffer sentinel. */
static void transfer_lines(LINE *head, LINE *before)
{
    if (head->l_fp == head) return;
    head->l_fp->l_bp = before->l_bp;
    before->l_bp->l_fp = head->l_fp;
    head->l_bp->l_fp = before;
    before->l_bp = head->l_bp;
}

static int load(char *name, int insert)
{
    char path[15];
    if (!me_name(name, path)) {
        mlwrite("Use a CP/M drive and 8.3 filename");
        return ABORT;
    }
    LINE head = {.l_fp = &head, .l_bp = &head};
    unsigned count = 0;
    int final_nl = 1;
    FILE *file = fopen(path, "rb");
    int missing = !file && errno == ENOENT;
    if (!file && (!missing || insert)) {
        mlwrite("Cannot open %s: %s", path, strerror(errno));
        return ABORT;
    }
    if (file) {
        const char *error = load_lines(file, &head, &count, &final_nl);
        if (fclose(file) && !error) error = "Cannot close input file";
        if (error) {
            dispose(&head);
            mlwrite("%s", error);
            return ABORT;
        }
    }
    BUFFER *buffer = curbp;
    if (insert) {
        LINE *before = curwp->w_dotp;
        if (count) {
            curwp->w_markp = head.l_fp;
            curwp->w_marko = 0;
            transfer_lines(&head, before);
            buffer->b_flag |= BFCHG;
            if (before == buffer->b_linep) {
                if (final_nl) buffer->b_flag &= ~BFNOEOL;
                else buffer->b_flag |= BFNOEOL;
            }
        }
    } else {
        if (bclear(buffer) != TRUE) {
            dispose(&head);
            return ABORT;
        }
        transfer_lines(&head, buffer->b_linep);
        buffer->b_flag &= ~(BFTEMP | BFCHG | BFNOEOL);
        if (!final_nl) buffer->b_flag |= BFNOEOL;
        strcpy(buffer->b_fname, path);
        const char *suffix = strrchr(path, '.');
        if (suffix && (!strcmp(suffix, ".C") || !strcmp(suffix, ".H")))
            buffer->b_mode |= MDCMOD;
        buffer->b_dotp = lforw(buffer->b_linep);
        buffer->b_doto = 0;
        buffer->b_markp = NULL;
        buffer->b_marko = 0;
    }
    for (WINDOW *window = wheadp; window; window = window->w_wndp) {
        if (window->w_bufp != buffer) continue;
        if (!insert) {
            window->w_linep = window->w_dotp = buffer->b_dotp;
            window->w_doto = window->w_marko = 0;
            window->w_markp = NULL;
        }
        window->w_flag |= WFMODE | WFHARD;
    }
    if (missing) mlwrite("[New file]");
    else mlwrite(insert ? "[Inserted %d lines]" : "[Read %d lines]", count);
    return TRUE;
}

int readin(char *name, int lockflag) { (void)lockflag; return load(name, 0); }
int ifile(char *name) { return load(name, 1); }

int writeout(char *name)
{
    char path[15];
    if (!me_name(name, path)) {
        mlwrite("Use a CP/M drive and 8.3 filename");
        return FALSE;
    }
    char current[15];
    if (!me_name(curbp->b_fname, current) || strcmp(current, path)) {
        FILE *existing = fopen(path, "rb");
        if (existing) {
            if (fclose(existing) || mlyesno("Replace existing file") != TRUE) return FALSE;
        } else if (errno != ENOENT) {
            mlwrite("Cannot write %s: %s", path, strerror(errno));
            return FALSE;
        }
    }
    FILE *file = fopen(path, "w");
    if (!file) {
        mlwrite("Cannot write %s: %s", path, strerror(errno));
        return FALSE;
    }
    unsigned count = 0;
    LINE *head = curbp->b_linep;
    for (LINE *line = head->l_fp; line != head; line = line->l_fp) {
        for (int i = 0; i < line->l_used; ++i) {
            int c = lgetc(line, i);
            if (c != '\t' && (c < ' ' || c > '~')) {
                cpm_discard_output(file);
                mlwrite("Buffer contains non-text bytes");
                return FALSE;
            }
        }
        if (fwrite(line->l_text, 1, line->l_used, file) != (size_t)line->l_used)
            goto failed;
        if ((line->l_fp != head || !(curbp->b_flag & BFNOEOL)) && fputc('\n', file) == EOF)
            goto failed;
        ++count;
    }
    if (fputc(26, file) == EOF) goto failed;
    if (fclose(file)) {
        mlwrite("Save failed: %s", strerror(errno));
        return FALSE;
    }
    mlwrite("[Wrote %d lines; media synced]", count);
    return TRUE;
failed:
    {
        int failure = errno;
        cpm_discard_output(file);
        mlwrite("Save failed: %s", strerror(failure));
        return FALSE;
    }
}
