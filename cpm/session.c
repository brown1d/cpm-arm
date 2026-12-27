// SPDX-License-Identifier: GPL-3.0-or-later
#include "session.h"
#include "clock.h"
#include "native.h"
#include "z80_guest.h"
#include "arm_debug.h"
#include <cpm.h>
#include <stddef.h>

extern int bdosinit(void);
extern int cpm_bios_in_tpa(uintptr_t address, size_t bytes);
extern int ccp(void);
extern unsigned int m3_bdos(unsigned short function, unsigned int parameter);
extern void bios_conout(unsigned char);
extern void bios_wboot(void);
extern char *copyrt;

/* GCC's freestanding context saves the resident CCP stack across warm boot. */
static void *ccp_context[5];
static int ccp_active;
static int restart_failed;

unsigned int bdos(unsigned short function, unsigned int parameter)
{
    if (function == bdos_version_c)
        return 0xff22; /* Local ARM architecture marker, CP/M 2.2 API level. */
    if (function == 104 || function == 105) {
        if (!cpm_bios_in_tpa(parameter, 4)) return 255;
        return function == 104 ? cpm_clock_set((const uint8_t *)(uintptr_t)parameter)
                               : cpm_clock_get((uint8_t *)(uintptr_t)parameter);
    }
    if (function == CPM_DEBUG_START) return cpm_debug_start((const void *)(uintptr_t)parameter);
    return m3_bdos(function, parameter);
}

static void print(const char *text)
{
    while (*text)
        bios_conout((unsigned char)*text++);
}

/* The upstream BDOS warm path assumes the BIOS never returns to its caller. */
void m3_warm_start(void)
{
    cpm_z80_reset();
    bios_wboot();
    restart_failed = 1;
    if (ccp_active)
        __builtin_longjmp(ccp_context, 1);
}

void cpm_os_boot(int cold)
{
    if (cold) {
        restart_failed = 0;
        bdosinit();
        bdos(bdos_getsetusernumber_c, 0);
        bdos(bdos_selectdisk_c, 0);
        print("CP/M-ARM\r\nBased on ");
        print(copyrt);
        print("\r\n");
    }

    if (ccp_active) {
        cpm_z80_reset();
        __builtin_longjmp(ccp_context, 1);
    }

    ccp_active = 1;
    (void)__builtin_setjmp(ccp_context);
    cpm_debug_reset();
    cpm_reset_native();
    if (!restart_failed) {
        ccp();
        bios_wboot();
    }

    /* A failed BIOS sync prevents handing control to a new CCP session. */
    ccp_active = 0;
    print("\r\nCP/M warm boot failed\r\n");
}
