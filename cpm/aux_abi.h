/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_AUX_ABI_H
#define CPM_AUX_ABI_H

/* BDOS 50 direct BIOS call. P1 selects the operation. P2 is zero except
   for WRITE, where it holds one byte. POLL preserves all eight bits. */
enum {
    CPM_AUX_IO = 0x107,
    CPM_AUX_INFO = 0, CPM_AUX_POLL = 1, CPM_AUX_WRITE = 2,
    CPM_AUX_UNAVAILABLE = 0, CPM_AUX_UART = 1, CPM_AUX_TCP = 2, CPM_AUX_EMPTY = 0x100
};
/* Explicit Plus bank for the two slots occupied by CP/M-M3 services. */
enum { CPM_PLUS_BIOS = 0x200, CPM_PLUS_AUXIST = 18, CPM_PLUS_AUXOST = 19 };
#define CPM_AUX_ERROR 0xffffffffu

#endif
