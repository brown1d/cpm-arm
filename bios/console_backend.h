// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_CONSOLE_BACKEND_H
#define CPM_CONSOLE_BACKEND_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bind once at startup. read returns a byte (0 to 255), or -1 when idle. */
void cpm_console_bind(int (*read)(void *), void (*write)(void *, unsigned char),
                      void *context);
void cpm_console_bind_control(uint32_t (*control)(void *, unsigned, uint32_t, uint32_t));
uint32_t cpm_console_control(unsigned, uint32_t, uint32_t);
void cpm_console_clear_input(void);
void cpm_console_bind_reply(int (*reply)(void *, int));
int cpm_console_physical_status(void);
unsigned char cpm_console_physical_getchar(void);
int cpm_console_last_was_reply(void);
void cpm_console_note_physical(void);
int cpm_console_raw_active(void);
void cpm_console_end_raw(void);

#ifdef __cplusplus
}
#endif
#endif
