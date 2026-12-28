/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_SDK_H
#define CPM_SDK_H
enum { CPM_RECORD_BYTES = 128 };
extern void *cpm_basepage;
unsigned cpm_bdos(unsigned short, unsigned);
long _bdos(int, long);
unsigned cpm_bios(unsigned short, unsigned, unsigned);
int cpm_sync(void);
struct cpm_file;
int cpm_discard_output(struct cpm_file *);
unsigned cpm_heap_peak(void);
unsigned cpm_heap_used(void);
#endif
