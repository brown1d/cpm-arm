// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_M3_BIOS_H
#define CPM_M3_BIOS_H

#include "record_disk.h"

#ifdef __cplusplus
extern "C" {
#endif

int cpm_bios_copy_allocation(unsigned drive, uint8_t *out, size_t size);
int cpm_bios_read_record(unsigned drive, unsigned track, unsigned sector, uint8_t *out);
int cpm_bios_in_tpa(uintptr_t address, size_t bytes);
void cpm_bios_bind_aux_ready(int (*ready)(void *));
void cpm_bios_aux_endpoint(unsigned endpoint);
void cpm_bios_bind_aux(int (*poll)(void *), int (*write)(void *, uint8_t), void *context);

/* AArch32 ABI of the pinned CP/M-M3 bios.h and cpm.h. Native pointers below
   also allow the hardware-independent BIOS to run in a 64-bit host test. */
typedef struct {
    uint16_t spt;
    uint8_t bsh, blm, exm, reserved1;
    uint16_t dsm, drm, reserved2, cks, off;
} bios_dpb_t;
typedef struct __attribute__((packed)) {
    uint16_t *xlt;
    uint16_t scratch[3];
    uint8_t *dirbuf;
    bios_dpb_t *dpb;
    uint8_t *csv, *alv;
} bios_dph_t;
typedef struct __attribute__((packed)) {
    uint16_t count;
    struct __attribute__((packed)) {
        void *base;
        unsigned long length;
    } regions[1];
} bios_mrt_t;
typedef struct { uint32_t tag, version; } bios_descriptor_t;
typedef struct __attribute__((packed)) {
    uint16_t func;
    uint32_t p1, p2;
} cpm_bpb_t;

enum {
    M3_BOOT = 0, M3_WBOOT, M3_CONST, M3_CONIN, M3_CONOUT, M3_LIST, M3_PUNCH,
    M3_READER, M3_HOME, M3_SELDSK, M3_SETTRK, M3_SETSEC, M3_SETDMA,
    M3_READ, M3_WRITE, M3_LISTST, M3_SECTRAN,
    M3_GETMRT = 18, M3_GETIO, M3_SETIO, M3_FLUSH, M3_SETVEC, M3_GETBIOS = 255
};

/* The boot callback is the handoff to the OS, once installed. It runs only
   after the BIOS state has been reset and storage has synced. */
void cpm_bios_bind(cpm_disk_set *, void *tpa, unsigned long length, void (*enter)(int cold));
uintptr_t cpm_bios_call(unsigned function, uintptr_t p1, uintptr_t p2);
unsigned int glue_callbios(cpm_bpb_t *);

void bios_cboot(void);
void bios_wboot(void);
uint16_t bios_const(void);
uint8_t bios_conin(void);
void bios_conout(uint8_t byte);
void bios_list(uint8_t byte);
void bios_punch(uint8_t byte);
uint8_t bios_reader(void);
void bios_home(void);
bios_dph_t *bios_seldsk(uint8_t drive, uint8_t logged);
void bios_settrk(uint16_t track);
void bios_setsec(uint16_t sector);
void bios_setdma(void *address);
uint16_t bios_read(void);
uint16_t bios_write(uint16_t type);
uint16_t bios_listst(void);
uint16_t bios_sectran(uint16_t sector, uint16_t *table);
bios_mrt_t *bios_getmrt(void);
uint16_t bios_getiobyte(void);
void bios_setiobyte(uint16_t value);
uint16_t bios_flush(void);
void *bios_setexc(uint16_t vector, void *handler);
bios_descriptor_t *bios_getbios(void);

#ifdef __cplusplus
}
#endif
#endif
