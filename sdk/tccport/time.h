/* SPDX-License-Identifier: GPL-3.0-or-later */
typedef long time_t;
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year; };
time_t time(time_t *);
struct tm *localtime(const time_t *);
