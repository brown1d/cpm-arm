/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_CC_SYS_TIME_H
#define CPM_CC_SYS_TIME_H
struct timeval { long tv_sec, tv_usec; };
int gettimeofday(struct timeval *, void *);
#endif
