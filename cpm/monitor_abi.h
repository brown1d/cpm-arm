/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_MONITOR_ABI_H
#define CPM_MONITOR_ABI_H
/* Packed BDOS 50 monitor control. No pointers. */
enum { CPM_MONITOR_IO = 0x108, CPM_MONITOR_INFO = 0, CPM_MONITOR_REQUEST = 1,
       CPM_MONITOR_VERSION = 1 };
#define CPM_MONITOR_ERROR 0xffffffffu
#endif
