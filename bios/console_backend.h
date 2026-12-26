// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_CONSOLE_BACKEND_H
#define CPM_CONSOLE_BACKEND_H

#ifdef __cplusplus
extern "C" {
#endif

/* Bind once at startup. read returns a byte (0 to 255), or -1 when idle. */
void cpm_console_bind(int (*read)(void *), void (*write)(void *, unsigned char),
                      void *context);

#ifdef __cplusplus
}
#endif
#endif
