// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_ARM_SESSION_H
#define CPM_ARM_SESSION_H

#ifdef __cplusplus
extern "C" {
#endif

/* Cold and warm continuation for the board BIOS. */
void cpm_os_boot(int cold);
unsigned int bdos(unsigned short function, unsigned int parameter);

#ifdef __cplusplus
}
#endif
#endif
