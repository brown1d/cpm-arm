/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <cpm.h>
#include "DEMO.H"

static struct sample_value initialized = {START_VALUE};
static int counter;

int main(int argc, char **argv)
{
    char text[24];
    char *memory = malloc(32);
    if (!memory || malloc(32u << 20) || counter++) return 1;
    strcpy(memory, argc > 1 ? argv[1] : "WORLD");
    FILE *out = fopen("C:SDK.TXT", "w");
    if (!out || fprintf(out, "%s %d\n", memory, sample_divide(&initialized, argc > 1 ? 7 : 1)) == EOF || fclose(out))
        return 2;
    FILE *in = fopen("C:SDK.TXT", "r");
    if (!in || fseek(in, 0, SEEK_SET) || !fgets(text, sizeof text, in) ||
        fgetc(in) != EOF || !feof(in) || fclose(in))
        return 3;
    printf("SDK %s", text);
    free(memory);
    return cpm_sync() != 0;
}
