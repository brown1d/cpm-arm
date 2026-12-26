/* SPDX-License-Identifier: GPL-3.0-or-later */
SECTIONS
{
    .cpm_tpa 0x00400000 (NOLOAD) : {
        __cpm_tpa_start = .;
        . += 0x01000000;
        __cpm_tpa_end = .;
    }
}
ASSERT(_end <= __cpm_tpa_start, "Circle kernel overlaps CP/M TPA")
ASSERT(((__cpm_tpa_start | __cpm_tpa_end) & 0xfffff) == 0, "CP/M TPA must align to MMU sections")
