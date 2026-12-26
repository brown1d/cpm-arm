// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_CONSOLE_ECHO_H
#define CPM_CONSOLE_ECHO_H

#ifdef __cplusplus
extern "C" {
#endif

/* Temporary console exercise. Initialize column to zero before the first byte. */
void cpm_echo_step(unsigned *column);

#ifdef __cplusplus
}
#endif
#endif
