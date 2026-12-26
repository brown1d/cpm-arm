// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_BIOS_PROBE_H
#define CPM_BIOS_PROBE_H

#include <stdint.h>

/* Use only disposable phase 04 fixtures. Writes one record to the end of A.
   Returns the line number of a failed check, or zero. */
int cpm_bios_probe(uintptr_t (*call)(unsigned, uintptr_t, uintptr_t), unsigned char *dma);

#endif
