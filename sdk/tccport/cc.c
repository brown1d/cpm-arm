/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cpm.h>
#include <stdio.h>
#include <string.h>
#include "libtcc.h"
#include "../../cpm/arm_abi.h"

static const char usage[] = "Use CC -C FILE.C [-O FILE.O] [-I A:] or CC -V";

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "-V")) {
        puts("TinyCC 0.9.27 CP/M-ARM port 1 (A32 compile-only)");
        return 0;
    }
    if (argc < 3 || strcmp(argv[1], "-C")) { puts(usage); return 1; }
    char source[15], output[15];
    const char *in = argv[2];
    size_t size = strlen(in);
    if (size < 3 || size >= sizeof source || strcmp(in + size - 2, ".C")) {
        puts(usage); return 1;
    }
    strcpy(source, in);
    source[size - 1] = 'c';
    strcpy(output, in);
    output[size - 1] = 'O';
    const char *include = NULL;
    for (int i = 3; i < argc; i += 2) {
        if (i + 1 == argc) { puts(usage); return 1; }
        const char *value = argv[i + 1];
        size_t n = strlen(value);
        if (!strcmp(argv[i], "-O") && n >= 3 && n < sizeof output && !strcmp(value + n - 2, ".O"))
            strcpy(output, value);
        else if (!strcmp(argv[i], "-I") && n == 2 && value[0] >= 'A' &&
                 value[0] < 'A' + CPM_ARM_DRIVE_COUNT && value[1] == ':')
            include = value;
        else { puts(usage); return 1; }
    }
    TCCState *cc = tcc_new();
    if (!cc) return 1;
    tcc_set_options(cc, "-nostdinc -nostdlib -fno-common");
    tcc_define_symbol(cc, "__cpm_arm__", "1");
    if (include) tcc_add_include_path(cc, include);
    tcc_add_include_path(cc, "A:");
    int result = tcc_set_output_type(cc, TCC_OUTPUT_OBJ);
    if (!result) result = tcc_add_file(cc, source);
    if (!result) result = tcc_output_file(cc, output);
    tcc_delete(cc);
    if (result) return 1;
    printf("CC: %s saved and synced (heap %u bytes)\n", output, cpm_heap_peak());
    return 0;
}
