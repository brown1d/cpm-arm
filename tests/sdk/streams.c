/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int invalid_io(void)
{
    static const char *names[] = {
        NULL, "", "C:DIR/KEEP.TXT", "C:DIR\\KEEP.TXT",
        "C:.KEEP.TXT", "C:KEEP..TXT", "C:LONGNAMES.TXT", "C:KEEP.TOOLONG",
    };
    for (unsigned i = 0; i < sizeof names / sizeof *names; ++i) {
        errno = 0;
        if (fopen(names[i], "r") || errno != EINVAL) return 0;
        errno = 0;
        if (remove(names[i]) != EOF || errno != EINVAL) return 0;
        errno = 0;
        if (rename("C:BYTES.DAT", names[i]) != EOF || errno != EINVAL) return 0;
    }

    FILE *f = fopen("C:STREAM.TXT", "w");
    char small[4] = "ab\n";
    if (!f) return 0;
    errno = 0;
    if (fwrite(small, 2, SIZE_MAX, f) || errno != ERANGE || ftell(f)) return 0;
    errno = 0;
    if (fwrite(NULL, 1, 1, f) || errno != EINVAL || ftell(f)) return 0;
    if (fwrite(small, 3, 1, f) != 1 || fclose(f)) return 0;
    errno = 0;
    if (fflush(f) != EOF || errno != EBADF) return 0;

    f = fopen("C:STREAM.TXT", "r");
    if (!f) return 0;
    errno = 0;
    if (fread(small, 2, SIZE_MAX, f) || errno != ERANGE ||
        ftell(f) || strcmp(small, "ab\n")) return 0;
    if (fgets(small, 1, f) != small || *small || ftell(f)) return 0;
    if (!fgets(small, sizeof small, f) || strcmp(small, "ab\n")) return 0;
    if (fgets(small, sizeof small, f) || !feof(f) || strcmp(small, "ab\n")) return 0;
    rewind(f);
    if (feof(f) || ungetc('x', f) != 'x' || fread(small, 2, 2, f) != 2 ||
        memcmp(small, "xab\n", 4) || fclose(f)) return 0;

    FILE *files[9];
    for (unsigned i = 0; i < sizeof files / sizeof *files; ++i) {
        files[i] = fopen("C:BYTES.DAT", "rb");
        if (!files[i]) return 0;
    }
    errno = 0;
    if (fopen("C:BYTES.DAT", "rb") || errno != EMFILE || fclose(files[0])) return 0;
    files[0] = fopen("C:BYTES.DAT", "rb");
    if (!files[0]) return 0;
    for (unsigned i = 0; i < sizeof files / sizeof *files; ++i)
        if (fclose(files[i])) return 0;
    return 1;
}

static int storage_errors(void)
{
    errno = 0;
    if (fopen("E:MISSING.TXT", "r") || errno != ENODEV) return 0;
    errno = 0;
    if (fopen("D:BLOCKED.TXT", "w") || errno != EACCES) return 0;
    errno = 0;
    if (fopen("C:RESERVE.$$$", "w") || errno != EINVAL) return 0;
    errno = 0;
    if (fopen("A:STAGED.TXT", "w") || errno != EEXIST) return 0;
    FILE *f = fopen("A:STAGED.$$$", "r");
    char data[16];
    if (!f || !fgets(data, sizeof data, f) || strcmp(data, "keep\n")) return 0;
    return fclose(f) == 0;
}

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
    if (!invalid_io() || !storage_errors()) {
        puts("SDK stdio argument or EOF check failed");
        return 6;
    }
    puts("SDK record boundaries and stdio checks OK");
    return 0;
}
