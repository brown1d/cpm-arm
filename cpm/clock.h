/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_WALL_CLOCK_H
#define CPM_WALL_CLOCK_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
uint32_t cpm_clock_ntp_reply(const uint8_t *packet, size_t length, const uint8_t request[8]);
void cpm_clock_bind(uint32_t (*read)(void), int (*set)(uint32_t));
int cpm_clock_sync(uint32_t utc);
unsigned cpm_clock_state(void); /* 0 unset, 1 manual, 2 network */
uint32_t cpm_clock_last_sync(void);
unsigned cpm_clock_bios(unsigned flag);
unsigned cpm_clock_get(uint8_t date[4]);
unsigned cpm_clock_set(const uint8_t date[4]);
#ifdef __cplusplus
}
#endif
#endif
