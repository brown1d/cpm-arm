/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "arm_debug.h"
#include "arm_image.h"
#include "session.h"
#include "../bios/console.h"
#include <cpm.h>
#include <stdbool.h>
#include <string.h>

extern void cpm_sync_executable(void);
extern unsigned cpm_debug_enter(uint32_t *);
extern _Noreturn void cpm_debug_return(void);
extern void cpm_debug_undefined(void);
extern uint32_t cpm_debug_vector(uint32_t);
extern unsigned char __cpm_tpa_start[], __cpm_tpa_end[];

uint32_t debug_frame[17], debug_bottom, debug_top;
static uint32_t original_vector;
static bool active, armed, thumb, finished;
static uint32_t stop_address, saved;
static const char digits[] = "0123456789ABCDEF";

static void print(const char *s)
{
    while (*s) cpm_console_putchar((unsigned char)*s++);
}

static void hex(uint32_t value)
{
    for (unsigned i = 8; i; --i) cpm_console_putchar(digits[(value >> ((i - 1) * 4)) & 15]);
}

static uint16_t half(uint32_t address)
{
    const unsigned char *p = (const unsigned char *)(uintptr_t)address;
    return p[0] | (uint16_t)p[1] << 8;
}

static void put_half(uint32_t address, uint16_t value)
{
    unsigned char *p = (unsigned char *)(uintptr_t)address;
    p[0] = value;
    p[1] = value >> 8;
}

static bool in_code(uint32_t address, unsigned width)
{
    return address >= debug_bottom && address <= debug_top - width && !(address & (width - 1));
}

static void restore_stop(void)
{
    if (!armed) return;
    if (thumb) put_half(stop_address, saved);
    else arm_set_word((unsigned char *)(uintptr_t)stop_address, saved);
    armed = false;
    cpm_sync_executable();
}

static bool set_stop(uint32_t address, bool state)
{
    if (!in_code(address, state ? 2 : 4)) return false;
    restore_stop();
    thumb = state;
    stop_address = address;
    if (state) {
        saved = half(address);
        put_half(address, 0xdecb);
    } else {
        saved = arm_word((const unsigned char *)(uintptr_t)address);
        arm_set_word((unsigned char *)(uintptr_t)address, 0xe7f00cfb);
    }
    armed = true;
    cpm_sync_executable();
    return true;
}

int cpm_debug_is_active(void) { return active; }

void cpm_debug_reset(void)
{
    if (!active) return;
    restore_stop();
    cpm_debug_vector(original_vector);
    cpm_sync_executable();
    active = false;
}

static unsigned debug_bdos(unsigned short function, unsigned value)
{
    if (!function) cpm_debug_return();
    if (function == CPM_DEBUG_START) return 1;
    return bdos(function, value);
}

static bool condition(unsigned cc)
{
    unsigned psr = debug_frame[16];
    bool n = psr >> 31, z = (psr >> 30) & 1, c = (psr >> 29) & 1, v = (psr >> 28) & 1;
    bool flags[] = {z, c, n, v, c && !z, n == v, n == v && !z, true};
    return flags[cc / 2] != (bool)(cc & 1);
}

static bool stack_word(uint32_t address, uint32_t *out)
{
    if (address < ARM_STACK_BASE || address > (uintptr_t)__cpm_tpa_end - 4 || address & 3) return false;
    *out = arm_word((const unsigned char *)(uintptr_t)address);
    return true;
}

static uint32_t sign_extend(uint32_t value, unsigned bits)
{
    uint32_t sign = 1u << (bits - 1);
    return (value ^ sign) - sign;
}

static bool next_pc(uint32_t *next)
{
    uint32_t pc = debug_frame[15];
    bool t = (debug_frame[16] & 0x20) != 0;
    if (!in_code(pc, t ? 2 : 4)) return false;
    if (t) {
        unsigned i = half(pc);
        *next = (pc + 2) | 1u;
        if ((i & 0xf000) == 0xd000 && (i >> 8 & 15) < 14) {
            if (condition(i >> 8 & 15))
                *next = (pc + 4 + sign_extend((i & 255) << 1, 9)) | 1u;
        } else if ((i & 0xf800) == 0xe000) {
            *next = (pc + 4 + sign_extend((i & 2047) << 1, 12)) | 1u;
        } else if ((i & 0xff00) == 0x4700) {
            unsigned reg = i >> 3 & 15;
            if (reg == 15) return false;
            *next = debug_frame[reg];
            if ((i & 0x80) && *next == (uintptr_t)debug_bdos) *next = (pc + 2) | 1u;
        } else if ((i & 0xff00) == 0xbd00) {
            unsigned count = 0;
            for (unsigned j = 0; j < 8; ++j) count += (i >> j) & 1;
            return stack_word(debug_frame[13] + 4 * count, next);
        } else if ((i & 0xff00) == 0xbf00 && (i & 15)) return false;
        else if ((i & 0xf800) >= 0xe800) {
            if (!in_code(pc + 2, 2)) return false;
            unsigned second = half(pc + 2);
            if ((i & 0xf800) == 0xf000 && (second & 0xd000) == 0xd000) {
                unsigned sign = i >> 10 & 1;
                uint32_t encoded = sign << 24 | (!(sign ^ (second >> 13 & 1))) << 23 |
                                   (!(sign ^ (second >> 11 & 1))) << 22 |
                                   (i & 1023) << 12 | (second & 2047) << 1;
                *next = (pc + 4 + sign_extend(encoded, 25)) | 1u;
            } else if (((i & 0xfbf0) == 0xf100 || (i & 0xfbff) == 0xf04f) &&
                       !(second & 0x8000) && ((second >> 8) & 15) != 15) {
                *next = (pc + 4) | 1u; // ADD.W or MOV.W immediate to a general register
            } else if ((i & 0xfff0) == 0xf810 && (i & 15) != 15 &&
                       (second & 0x0800) && (second >> 12) != 15) {
                *next = (pc + 4) | 1u; // LDRB.W with an immediate and no PC operand
            } else return false;
        } else if ((i & 0xff87) == 0x4487 || (i & 0xff87) == 0x4687 ||
                   (i & 0xf500) == 0xb100) return false;
        return true;
    }
    uint32_t i = arm_word((const unsigned char *)(uintptr_t)pc);
    *next = pc + 4;
    if (i >> 28 == 15) return false;
    if (!condition(i >> 28)) return true;
    if ((i & 0x0e000000) == 0x0a000000) {
        *next = pc + 8 + sign_extend((i & 0xffffff) << 2, 26);
    } else if ((i & 0x0ffffff0) == 0x012fff10 || (i & 0x0ffffff0) == 0x012fff30) {
        unsigned reg = i & 15;
        if (reg == 15) return false;
        *next = debug_frame[reg];
        if ((i & 0x20) && *next == (uintptr_t)debug_bdos) *next = pc + 4;
    } else if ((i & 0x0fff8000) == 0x08bd8000) {
        unsigned count = 0;
        for (unsigned j = 0; j < 15; ++j) count += (i >> j) & 1;
        return stack_word(debug_frame[13] + 4 * count, next);
    } else if ((i & 0x0c00f000) == 0x0000f000 || (i & 0x0c10f000) == 0x0410f000 ||
               (i & 0x0e108000) == 0x08108000 || (i & 0x0f000000) == 0x0f000000) return false;
    return true;
}

static void position(void)
{
    print((debug_frame[16] & 0x20) ? "THUMB PC " : "A32 PC ");
    hex(debug_frame[15]);
    if (in_code(debug_frame[15], (debug_frame[16] & 0x20) ? 2 : 4)) {
        print(" WORD ");
        hex((debug_frame[16] & 0x20) ? half(debug_frame[15]) :
            arm_word((const unsigned char *)(uintptr_t)debug_frame[15]));
    }
    print("\r\n");
}

static void execute(void)
{
    unsigned event = cpm_debug_enter(debug_frame);
    bool hit = armed && stop_address == debug_frame[15];
    restore_stop();
    if (event == 2) {
        finished = true;
        print("\r\nTarget exited\r\n");
    } else {
        print(hit ? "\r\nBreakpoint " : "\r\nUndefined instruction ");
        position();
    }
}

static void monitor(void)
{
    position();  // entry stop before the first instruction executes
    for (;;) {
        char line[32];
        unsigned n = 0;
        print("DBG>");
        for (;;) {
            unsigned char c = cpm_console_getchar();
            if (c == 3) return;
            if (c == '\r') { print("\r\n"); break; }
            if (c == '\b' && n) { --n; print("\b \b"); }
            if (c >= ' ' && c <= '~' && n + 1 < sizeof line) {
                cpm_console_putchar(c);
                line[n++] = c;
            }
        }
        line[n] = 0;
        if (!n) continue;
        unsigned command = (unsigned char)line[0] & ~32u;
        if (command == 'Q') return;
        if (command == 'R') {
            position();
            for (unsigned i = 0; i < 15; ++i) {
                print("R");
                cpm_console_putchar(digits[i]);
                print("=");
                hex(debug_frame[i]);
                print(i % 4 == 3 || i == 14 ? "\r\n" : " ");
            }
            print("CPSR=");
            hex(debug_frame[16]);
            print("\r\n");
        } else if (command == 'C') restore_stop();
        else if (command == 'B') {
            char *s = line + 1;
            while (*s == ' ') ++s;
            uint32_t address = 0;
            unsigned count = 0;
            while (*s && count < 8) {
                unsigned char c = *s;
                if (c >= 'a' && c <= 'f') c -= 'a' - 'A';
                if (c >= '0' && c <= '9') c -= '0';
                else if (c >= 'A' && c <= 'F') c -= 'A' - 10;
                else break;
                ++s;
                address = (address << 4) | c;
                ++count;
            }
            if (!count || *s || !set_stop(address & ~1u, address & 1))
                print("Use B HEXADDRESS (bit 0 for Thumb)\r\n");
        } else if ((command == 'G' || command == 'T') && !finished) {
            if (command == 'T') {
                uint32_t next;
                if (!next_pc(&next) || (next & ~1u) == debug_frame[15] ||
                    !set_stop(next & ~1u, next & 1u)) {
                    print("Cannot step this instruction; use G or a breakpoint\r\n");
                    continue;
                }
            }
            execute();
        } else print("R registers  B address  C clear  T step  G run  Q quit\r\n");
    }
}

static bool tpa_contains(uintptr_t address, uint32_t size)
{
    return address >= (uintptr_t)__cpm_tpa_start && address <= (uintptr_t)__cpm_tpa_end &&
           size <= (uintptr_t)__cpm_tpa_end - address;
}

unsigned cpm_debug_start(const struct cpm_debug_request *request)
{
    if (active || !tpa_contains((uintptr_t)request, sizeof *request) ||
        !tpa_contains((uintptr_t)request->image, request->size) || request->size > CPM_DEBUG_IMAGE_MAX)
        return 1;
    struct arm_image image;
    if (arm_image_header(request->image, request->size, &image) || image.file_bytes != request->size)
        return 1;

    cpm_basepage_t *page = (cpm_basepage_t *)__cpm_tpa_start;
    char tail[sizeof request->tail];
    memcpy(tail, request->tail, sizeof tail);
    unsigned char *target = (unsigned char *)(uintptr_t)image.base;
    const unsigned char *source = request->image;
    if ((uintptr_t)target <= (uintptr_t)source) {
        for (unsigned i = 0; i < image.file_bytes; ++i) target[i] = source[i];
    } else {
        for (unsigned i = image.file_bytes; i; --i) target[i - 1] = source[i - 1];
    }
    if (arm_image_relocate(target, &image, image.base)) {
        // The caller's image and executable TPA can overlap.
        bdos(0, 0);
        return 1;
    }
    if (image.version == ARM_RELOC_FORMAT) memset(target + image.bss_offset, 0, image.bss_bytes);
    memset(&page->fcb1, 0, sizeof page->fcb1);
    memset(&page->fcb2, 0, sizeof page->fcb2);
    memset(page->tail, 0, sizeof page->tail);
    while (page->tail[0] < sizeof tail && tail[page->tail[0]]) {
        ++page->tail[0];
        page->tail[page->tail[0]] = tail[page->tail[0] - 1];
    }
    page->textbase = target;
    page->textlen = image.initialized;
    page->database = target + image.initialized;
    page->bssbase = target + image.bss_offset;
    page->bsslen = image.bss_bytes;
    page->freelen = ARM_STACK_BASE - image.base - image.bss_offset - image.bss_bytes;
    page->entry = (void (*)(cpm_basepage_t *))(uintptr_t)image.entry;
    page->bdos = debug_bdos;
    bdos(bdos_setdmaaddress_c, (uintptr_t)page->tail);
    memset(debug_frame, 0, sizeof debug_frame);
    debug_frame[0] = (uintptr_t)page;
    debug_frame[13] = (uintptr_t)__cpm_tpa_end;
    debug_frame[14] = (uintptr_t)cpm_debug_return;
    debug_frame[15] = image.entry & ~1u;
    debug_frame[16] = 0x1f | ((image.entry & 1u) << 5);
    debug_bottom = image.base + (image.version == ARM_RELOC_FORMAT ? ARM_RELOC_HEADER : CPM_ARM_HEADER_BYTES);
    debug_top = image.base + image.initialized;
    original_vector = cpm_debug_vector(0xea000000 | (((uintptr_t)cpm_debug_undefined - 12) >> 2 & 0xffffff));
    active = true;
    finished = false;
    cpm_sync_executable();
    // The debugger outlives the DDT transient. Its monitor stack must survive
    // the target's use of the TPA stack.
    extern _Noreturn void cpm_debug_monitor(void (*)(void), uintptr_t);
    static _Alignas(8) unsigned char stack[8192];
    cpm_debug_monitor(monitor, (uintptr_t)(stack + sizeof stack));
}

_Noreturn void cpm_debug_close(void)
{
    cpm_debug_reset();
    bdos(0, 0);
    for (;;) {}
}
