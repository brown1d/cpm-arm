// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_CONSOLE_H
#define CPM_CONSOLE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Status is nonblocking and does not consume the pending character. */
int cpm_console_status(void);
/* Blocks until a byte is available. CR, LF and CRLF become CR, DEL becomes BS. */
unsigned char cpm_console_getchar(void);
/* Writes one byte verbatim. Use CR and LF for a new line. */
void cpm_console_putchar(unsigned char byte);

#ifdef __cplusplus
}
#endif
#endif
