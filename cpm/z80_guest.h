/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_Z80_GUEST_H
#define CPM_Z80_GUEST_H

#ifdef __cplusplus
extern "C" {
#endif

int cpm_z80_active(void);
void cpm_z80_service(void);
void cpm_z80_console_wait(void);
void cpm_z80_reset(void);
unsigned short glue_loadz80(void);

#ifdef __cplusplus
}
#endif
#endif
