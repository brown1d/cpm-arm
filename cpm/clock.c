/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "clock.h"
#include <string.h>

#define CPM_EPOCH 252460800u
#define DAY_SECONDS 86400u

static uint32_t (*read_clock)(void);
static int (*set_clock)(uint32_t);
static unsigned clock_state;
static uint32_t last_sync;
static uint8_t scb_time[5];

void cpm_clock_bind(uint32_t (*read)(void), int (*set)(uint32_t))
{
    read_clock = read;
    set_clock = set;
    clock_state = 0;
    last_sync = 0;
}

unsigned cpm_clock_state(void) { return clock_state; }
uint32_t cpm_clock_last_sync(void) { return last_sync; }

int cpm_clock_sync(uint32_t utc)
{
    if (utc < CPM_EPOCH || !set_clock || !set_clock(utc)) return 0;
    last_sync = utc;
    clock_state = 2;
    return 1;
}

static unsigned bcd(unsigned n) { return (n / 10) * 16 + n % 10; }

static unsigned unbcd(unsigned byte)
{
    return (byte & 15) <= 9 ? (byte >> 4) * 10 + (byte & 15) : 100;
}

unsigned cpm_clock_bios(unsigned flag)
{
    if (flag == 0) {
        uint32_t utc = clock_state && read_clock ? read_clock() : 0;
        memset(scb_time, 0, sizeof scb_time);
        if (utc >= CPM_EPOCH) {
            uint32_t day = (utc - CPM_EPOCH) / DAY_SECONDS + 1;
            unsigned seconds = utc % DAY_SECONDS;
            scb_time[0] = day;
            scb_time[1] = day >> 8;
            scb_time[2] = bcd(seconds / 3600);
            scb_time[3] = bcd(seconds / 60 % 60);
            scb_time[4] = bcd(seconds % 60);
        }
        return 0;
    }
    if (flag != 255 || !set_clock) return 255;
    unsigned day = scb_time[0] | (scb_time[1] << 8);
    unsigned hour = unbcd(scb_time[2]), minute = unbcd(scb_time[3]), second = unbcd(scb_time[4]);
    if (!day || hour >= 24 || minute >= 60 || second >= 60) return 255;
    uint64_t utc = CPM_EPOCH + (uint64_t)(day - 1) * DAY_SECONDS + hour * 3600 + minute * 60 + second;
    if (utc > UINT32_MAX || !set_clock(utc)) return 255;
    clock_state = 1;
    return 0;
}

unsigned cpm_clock_get(uint8_t date[4])
{
    cpm_clock_bios(0);
    memcpy(date, scb_time, 4);
    return scb_time[4];
}

unsigned cpm_clock_set(const uint8_t date[4])
{
    memcpy(scb_time, date, 4);
    scb_time[4] = 0;
    return cpm_clock_bios(255);
}


uint32_t cpm_clock_ntp_reply(const uint8_t *packet, size_t length, const uint8_t request[8])
{
    if (length < 48 || (packet[0] & 7) != 4 || (packet[0] >> 6) == 3 ||
        packet[1] == 0 || packet[1] > 15 || memcmp(packet + 24, request, 8))
        return 0;
    unsigned version = (packet[0] >> 3) & 7;
    if (version != 3 && version != 4) return 0;
    uint32_t seconds = 0;
    for (unsigned i = 40; i < 44; ++i) seconds = (seconds << 8) | packet[i];
    if (!seconds && !packet[44] && !packet[45] && !packet[46] && !packet[47]) return 0;
    /* Era pivot at 2020. Circle system time ends at UINT32_MAX. */
    uint64_t full = seconds < 3786825600u ? (1ull << 32) + seconds : seconds;
    uint64_t utc = full - 2208988800ull;
    return utc <= UINT32_MAX ? utc : 0;
}
