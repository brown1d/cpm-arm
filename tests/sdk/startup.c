/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cpm.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ARM_ABI.H"

void cpm_start(void *);

static int preinit_status;

void preinit_check(void)
{
    preinit_status = -1;
    char buffer[4];
    if (snprintf(buffer, sizeof buffer, "%d", 42) != 2 || strcmp(buffer, "42")) return;
    char *copy = strdup(buffer);
    int copied = copy && !strcmp(copy, buffer);
    free(copy);
    if (!copied) return;

    errno = 0;
    if (fopen("A:NOINIT.TXT", "w") || errno != EIO) return;
    errno = 0;
    if (remove("A:README.TXT") != EOF || errno != EIO) return;
    errno = 0;
    if (rename("A:README.TXT", "A:NOINIT.TXT") != EOF || errno != EIO) return;
    errno = 0;
    if (fgetc(stdin) != EOF || errno != EIO) return;
    errno = 0;
    if (fprintf(stdout, "%s", buffer) != EOF || errno != EIO) return;
    errno = 0;
    if (cpm_sync() != EOF || errno != EIO) return;
    clearerr(stdin);
    clearerr(stdout);
    preinit_status = 1;
}

static int startup_checks(void)
{
    errno = 0;
    cpm_start(NULL);
    if (errno != EINVAL) return 0;
    errno = 0;
    cpm_start((unsigned char *)cpm_basepage + 1);
    if (errno != EINVAL) return 0;

    typedef unsigned (*entry)(unsigned short, unsigned);
    entry *slot = (entry *)((unsigned char *)cpm_basepage + CPM_ARM_BDOS_OFFSET);
    entry saved = *slot;
    *slot = NULL;
    errno = 0;
    cpm_start(cpm_basepage);
    *slot = saved;
    if (errno != EIO) return 0;

    if (_bdos(-1, 0) != -1 || errno != EINVAL ||
        _bdos(65536, 0) != -1 || errno != EINVAL ||
        _bdos(25, 0) != 0) return 0;
    if (cpm_bios(CPM_ARM_BIOS_DRIVE_STATUS, 0, 0) != CPM_ARM_DRIVE_WRITABLE) return 0;
    errno = ERANGE;
    return cpm_sync() == 0 && errno == ERANGE;
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 31 || argv[argc] || strcmp(argv[0], "CPM") || !startup_checks())
        return 1;
    argv[0][0] = 'X';
    if (strcmp(argv[0], "XPM")) return 1;
    if (!strcmp(argv[1], "PREINIT")) {
        if (preinit_status != 1) return 5;
        puts("SDK pre-start I/O checks OK");
    } else if (!strcmp(argv[1], "LIMIT")) {
        if (argc != 31) return 2;
        for (int i = 2; i < argc; ++i) if (strcmp(argv[i], "A")) return 3;
        puts("SDK argument limit OK");
    } else {
        if (argc != 4 || strcmp(argv[1], "TWO WORDS") || *argv[2] || strcmp(argv[3], "END"))
            return 4;
        puts("SDK startup and quoted arguments OK");
    }
    return 37;
}
