/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cpm.h>
#include <stdint.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    if (argc > 1 && argv[1][0] == 'D') {
        cpm_bdos(4, 0x99);
        if (cpm_bdos(3, 0) != 0x1a) return 1;
        puts("AUX OFFLINE PASS");
        return 0;
    }
    uint8_t date[] = {0, 0, 0, 0};
    if (argc == 1) {
        if (cpm_bdos(105, (uintptr_t)date) || date[0] || date[1]) return 1;
        date[0] = 1;
        date[2] = 0x23;
        date[3] = 0x59;
        if (cpm_bdos(104, (uintptr_t)date) || cpm_bios(26, 0, 0)) return 1;
        date[0] = 0;
        cpm_bdos(105, (uintptr_t)date);
        if ((date[0] != 1 && date[0] != 2) || date[1] || date[2] != 0x23 || date[3] != 0x59)
            return 1;
        puts("CP/M CLOCK PASS");
        cpm_bdos(4, 0x99);
        if (cpm_bdos(3, 0) == 0x1a) puts("AUX OFFLINE PASS");
        return 0;
    }
    const uint8_t data[] = {0, 0x80, 26, 0xa5, 65, 10};
    for (unsigned i = 0; i < sizeof data; ++i) cpm_bdos(4, data[i]);
    for (unsigned i = 0; i < sizeof data; ++i)
        if (cpm_bdos(3, 0) != data[i]) { puts("AUX TCP FAIL"); return 1; }
    puts("AUX TCP PASS");
    return 0;
}
