// SPDX-License-Identifier: GPL-3.0-or-later
#include <circle/devicenameservice.h>
#include <circle/bcmframebuffer.h>
#include <circle/exceptionhandler.h>
#include <circle/input/keyboardbuffer.h>
#include <circle/interrupt.h>
#include <circle/koptions.h>
#include <circle/memory.h>
#include <circle/memorymap.h>
#include <circle/serial.h>
#include <circle/timer.h>
#include <circle/startup.h>
#include <circle/synchronize.h>
#include <circle/usb/usbhcidevice.h>
#include "../../apps/console_echo.h"
#include "../../bios/console.h"
#include "../../bios/console_backend.h"
#include "../../bios/m3_bios.h"
#include "../../cpm/session.h"
#include "console.h"
#include "storage.h"
#include "terminal_display.h"

extern "C" unsigned char __cpm_tpa_start[], __cpm_tpa_end[];

namespace {
static cpm_terminal terminal;
static volatile unsigned keyboardFlags;

class PiConsole {
public:
    PiConsole(CSerialDevice &uart, CTimer &clock) : uart(uart), timer(clock) {}

    void Initialize(const cpm_terminal_config &config, CBcmFrameBuffer *fb)
    {
        cpm_terminal_init(&terminal, config.mode, config.columns, config.rows);
        if (fb && !display.Bind(*fb, terminal)) {
            cpm_terminal_init(&terminal, config.mode, TERM_DEFAULT_COLUMNS, TERM_DEFAULT_ROWS);
            if (display.Bind(*fb, terminal)) {
                static const char warning[] = "CONSOLE grid exceeds display; using 80x25\n";
                uart.Write(warning, sizeof warning - 1);
            } else {
                static const char warning[] = "CONSOLE framebuffer too small for 80x25; using serial\n";
                uart.Write(warning, sizeof warning - 1);
            }
        }
        keyboardFlags = cpm_terminal_key_flags(&terminal);
        display.Refresh(terminal, timer.GetTicks());
    }

    CSerialDevice &uart;
    CTimer &timer;
    TerminalDisplay display;
    bool localInput = false;
    CUSBHCIDevice *usb = nullptr;
    CKeyboardBuffer *keyboard = nullptr;

    static int Read(void *context)
    {
        auto &console = *static_cast<PiConsole *>(context);
        if (console.usb) {
            console.usb->UpdatePlugAndPlay();
            if (!console.keyboard) {
                auto *device = static_cast<CUSBKeyboardDevice *>(
                    CDeviceNameService::Get()->GetDevice("ukbd1", FALSE));
                if (device) {
                    console.keyboard = new CKeyboardBuffer(device);
                    device->RegisterRemovedHandler(RemoveKeyboard, &console);
                }
            }
        }

        console.display.Refresh(terminal, console.timer.GetTicks());
        unsigned char byte;
        if (console.keyboard && console.keyboard->Read(&byte, 1) == 1) {
            console.localInput = true;
            return byte;
        }
        if (console.uart.Read(&byte, 1) != 1) return -1;
        console.localInput = false;
        cpm_terminal_discard_replies(&terminal);
        return byte;
    }

    static void Write(void *context, unsigned char byte)
    {
        auto &console = *static_cast<PiConsole *>(context);
        console.uart.Write(&byte, 1);
        cpm_terminal_feed(&terminal, byte);
        if (!console.localInput) cpm_terminal_discard_replies(&terminal);
        keyboardFlags = cpm_terminal_key_flags(&terminal);
        console.display.Refresh(terminal, console.timer.GetTicks());
    }

    static int Reply(void *context, int consume)
    {
        auto &console = *static_cast<PiConsole *>(context);
        if (!console.localInput || !terminal.reply_size) return -1;
        return consume ? cpm_terminal_reply(&terminal) : terminal.reply[terminal.reply_head];
    }

    static uint32_t Control(void *context, unsigned action, uint32_t p1, uint32_t p2)
    {
        auto &console = *static_cast<PiConsole *>(context);
        switch (action) {
        case CPM_TERM_INFO:
            if (p1 || p2) return CPM_TERM_ERROR;
            return (CPM_TERM_ABI_VERSION << 24) | (terminal.mode << 16) |
                   (terminal.columns << 8) | terminal.rows;
        case CPM_TERM_SET:
            if (p1 != CPM_TERM_ABI_VERSION || !cpm_terminal_select(&terminal, p2))
                return CPM_TERM_ERROR;
            keyboardFlags = cpm_terminal_key_flags(&terminal);
            cpm_console_clear_input();
            if (console.keyboard) {
                unsigned char discarded[KEYB_BUF_SIZE];
                console.keyboard->Read(discarded, sizeof discarded);
            }
            console.display.Refresh(terminal, console.timer.GetTicks());
            return 0;
        case CPM_TERM_CELL:
            if (p1 >= terminal.rows || p2 >= terminal.columns) return CPM_TERM_ERROR;
            return terminal.cells[p1][p2].glyph | (terminal.cells[p1][p2].attributes << 16);
        case CPM_TERM_CURSOR:
            if (p1 || p2) return CPM_TERM_ERROR;
            return (terminal.cursor_visible ? 0x10000u : 0u) | (terminal.y << 8) | terminal.x;
        case CPM_TERM_RAW:
            cpm_terminal_discard_replies(&terminal);
            return 0;
        case CPM_TERM_CLOCK:
            return p1 || p2 ? CPM_TERM_ERROR : CTimer::GetClockTicks();
        default:
            return CPM_TERM_ERROR;
        }
    }

private:
    static void RemoveKeyboard(CDevice *, void *context)
    {
        auto &console = *static_cast<PiConsole *>(context);
        delete console.keyboard;
        console.keyboard = nullptr;
        console.localInput = false;
        cpm_terminal_discard_replies(&terminal);
    }
};

void CheckTpa(CSerialDevice &uart, const CBcmFrameBuffer *framebuffer)
{
    const auto start = reinterpret_cast<uintptr_t>(__cpm_tpa_start);
    const auto end = reinterpret_cast<uintptr_t>(__cpm_tpa_end);
    const auto base = framebuffer ? framebuffer->GetBuffer() : 0;
    const auto size = framebuffer ? framebuffer->GetSize() : 0;
    const bool overlaps_screen = size && base < end && (base >= start || size > start - base);
    if (start < MEM_KERNEL_START || end <= start || end - start != 16 * MEGABYTE ||
        end > MEM_KERNEL_END || CMemorySystem::Get()->GetMemSize() <= MEM_HEAP_START + PAGE_RESERVE ||
        overlaps_screen) {
        static const char error[] = "FAIL CP/M TPA memory layout\n";
        uart.Write(error, sizeof error - 1);
        halt();
    }
}
}

extern "C" const char *cpm_circle_terminal_key(unsigned logical)
{
    unsigned key;
    if (logical >= KeyF1 && logical <= KeyF12) key = TERM_F1 + logical - KeyF1;
    else if (logical >= KeyKP_1 && logical <= KeyKP_9) key = TERM_KP1 + logical - KeyKP_1;
    else switch (logical) {
    case KeyUp: case KeyCtrlUp: key = TERM_UP; break;
    case KeyDown: case KeyCtrlDown: key = TERM_DOWN; break;
    case KeyLeft: case KeyCtrlLeft: key = TERM_LEFT; break;
    case KeyRight: case KeyCtrlRight: key = TERM_RIGHT; break;
    case KeyHome: case KeyCtrlHome: key = TERM_HOME; break;
    case KeyEnd: case KeyCtrlEnd: key = TERM_END; break;
    case KeyInsert: key = TERM_INSERT; break;
    case KeyDelete: key = TERM_DELETE; break;
    case KeyPageUp: case KeyCtrlPageUp: key = TERM_PREVIOUS; break;
    case KeyPageDown: case KeyCtrlPageDown: key = TERM_NEXT; break;
    case KeyKP_0: key = TERM_KP0; break;
    case KeyKP_Enter: key = TERM_KP_ENTER; break;
    case KeyKP_Add: key = TERM_KP_PLUS; break;
    case KeyKP_Subtract: key = TERM_KP_MINUS; break;
    case KeyKP_Divide: key = TERM_KP_DIVIDE; break;
    case KeyKP_Multiply: key = TERM_KP_MULTIPLY; break;
    case KeyKP_Period: key = TERM_KP_DOT; break;
    case KeyKP_Comma: key = TERM_KP_COMMA; break;
    default: return nullptr;
    }
    static char bytes[8];
    cpm_terminal_encode(keyboardFlags, static_cast<cpm_terminal_key>(key), bytes);
    return bytes;
}

extern "C" void cpm_sync_executable()
{
    SyncDataAndInstructionCache();
}

[[noreturn]] void RunConsole(CSerialDevice &uart)
{
    CheckTpa(uart, nullptr);
    CKernelOptions options;
    CExceptionHandler exceptions;
    CBcmFrameBuffer screen(options.GetWidth(), options.GetHeight(), 32);
    CInterruptSystem interrupts;
    CTimer timer(&interrupts);
    PiStorage storage(interrupts, timer);
    CUSBHCIDevice usb(&interrupts, &timer, TRUE);
    PiConsole console(uart, timer);

    bool screen_ready = screen.Initialize();
    CheckTpa(uart, &screen);
    if (interrupts.Initialize() && timer.Initialize()) {
        storage.Initialize(uart);
        if (usb.Initialize())
            console.usb = &usb;
    }

    console.Initialize(storage.ConsoleConfig(), screen_ready ? &screen : nullptr);
    uart.SetOptions(0);
    cpm_console_bind(PiConsole::Read, PiConsole::Write, &console);
    cpm_console_bind_control(PiConsole::Control);
    cpm_console_bind_reply(PiConsole::Reply);
    cpm_bios_bind(&storage.Drives(), __cpm_tpa_start,
                  reinterpret_cast<uintptr_t>(__cpm_tpa_end) -
                      reinterpret_cast<uintptr_t>(__cpm_tpa_start), cpm_os_boot);
    bios_cboot();
    for (const char *p = "Echo console\r\n"; *p; ++p)
        cpm_console_putchar(static_cast<unsigned char>(*p));

    unsigned column = 0;
    for (;;)
        cpm_echo_step(&column);
}
