/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>

int main(void)
{
    FILE *f = fopen("C:BYTES.DAT", "wb");
    if (!f) return 1;
    for (unsigned i = 0; i < 260; ++i)
        if (fputc(i & 255, f) == EOF) return 2;
    if (fseek(f, 127, SEEK_SET) || fputc(0x91, f) == EOF || fflush(f) || fclose(f))
        return 3;
    f = fopen("C:BYTES.DAT", "rb");
    if (!f || fseek(f, -258, SEEK_END) || fgetc(f) != 126 || fgetc(f) != 0x91 ||
        fgetc(f) != 128 || ftell(f) != 129 || ungetc('X', f) == EOF || fgetc(f) != 'X')
        return 4;
    if (fseek(f, 260, SEEK_SET) || fgetc(f) != 26 || fseek(f, 0, SEEK_END) ||
        fgetc(f) != EOF || !feof(f) || fclose(f))
        return 5;
    puts("SDK record boundaries OK");
    return 0;
}
