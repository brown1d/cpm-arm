/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../../cpm/arm_abi.h"
#include "../../cpm/aux_abi.h"
#include <stddef.h>
#include <stdint.h>
#undef NULL
#include <portab.h>
#include <bdos.h>
#include <basepage.h>

_Static_assert(sizeof(struct fcb) == 36, "Digital Research FCB layout");
_Static_assert(offsetof(struct b_page, fcb1) == CPM_ARM_FCB1_OFFSET, "Digital Research FCB1");
_Static_assert(offsetof(struct b_page, buff) == CPM_ARM_TAIL_OFFSET, "Digital Research tail");
_Static_assert(sizeof(struct b_page) == 256, "Digital Research base page");

struct b_page *_base;
extern unsigned char __bss_end[];
extern void _main(void);
_Noreturn void _exit(unsigned status);

typedef unsigned (*bdos_function)(unsigned short, unsigned);
static bdos_function bdos;
static uintptr_t next, limit;

static unsigned bios(unsigned short function, unsigned parameter)
{
    struct bios_parm block = {function, parameter, 0};
    return bdos(50, (uintptr_t)&block);
}

int dr_aux_available(void)
{
    unsigned endpoint = bios(CPM_AUX_IO, CPM_AUX_INFO);
    return endpoint != CPM_AUX_UNAVAILABLE && endpoint != CPM_AUX_ERROR;
}

void app_main(void *basepage)
{
    _base = basepage;
    bdos = *(const bdos_function *)((const char *)basepage + CPM_ARM_BDOS_OFFSET);
    limit = (uintptr_t)_base->htpa - CPM_ARM_STACK_BYTES;
    next = ((uintptr_t)__bss_end + 7) & ~(uintptr_t)7;
    _base->freelen = limit - next;
    _main();
}

long __BDOS(unsigned function, long parameter)
{
    unsigned drive;
    unsigned writing = 0;
    switch (function) {
    case GET_RO: {
        unsigned mask = bdos(GET_RO, 0);
        for (drive = 0; drive < CPM_ARM_DRIVE_COUNT; ++drive)
            if (bios(CPM_ARM_BIOS_DRIVE_STATUS, drive) == CPM_ARM_DRIVE_READ_ONLY)
                mask |= 1u << drive;
        return mask;
    }
    case SEL_DISK:
        drive = (unsigned)parameter;
        break;
    case DELETE: case S_WRITE: case CREATE: case RENAME: case SET_ATT:
    case B_WRITE: case B_WRZF:
        writing = 1;
        /* fall through */
    case OPEN: case S_READ: case B_READ: case FILSIZ:
        drive = ((const struct fcb *)parameter)->drive & 0x1f;
        drive = drive ? drive - 1 : bdos(RET_CDISK, 0);
        break;
    default:
        return bdos(function, parameter);
    }

    unsigned access = bios(CPM_ARM_BIOS_DRIVE_STATUS, drive);
    if (access == CPM_ARM_DRIVE_UNAVAILABLE) {
        bdos(9, (uintptr_t)"\r\nDrive unavailable.\r\n$");
        _exit(1);
    }
    if (writing && (access == CPM_ARM_DRIVE_READ_ONLY || (bdos(GET_RO, 0) & (1u << drive)))) {
        bdos(9, (uintptr_t)"\r\nDestination drive is read-only.\r\n$");
        _exit(1);
    }
    return bdos(function, parameter);
}

_Noreturn void _exit(unsigned status)
{
    (void)status;
    if (bios(21, 0))
        bdos(9, (uintptr_t)"\r\nMedia sync failed.\r\n$");
    bdos(0, 0);
    __builtin_trap();
}

void *sbrk(unsigned bytes)
{
    if (bytes > UINT32_MAX - 7)
        return (void *)-1;
    bytes = (bytes + 7) & ~7u;
    if (bytes > limit - next)
        return (void *)-1;
    void *previous = (void *)next;
    next += bytes;
    return previous;
}
