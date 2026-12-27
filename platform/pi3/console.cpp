// SPDX-License-Identifier: GPL-3.0-or-later
#include <circle/devicenameservice.h>
#include <circle/bcmframebuffer.h>
#include <circle/exceptionhandler.h>
#include <circle/input/keyboardbuffer.h>
#include <circle/interrupt.h>
#include <circle/koptions.h>
#include <circle/memory.h>
#include <circle/logger.h>
#include <circle/machineinfo.h>
#include <circle/string.h>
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
#include "../../cpm/aux_abi.h"
#include "build_id.h"
#include "console.h"
#include "storage.h"
#include "network.h"
#include "monitor.h"
#include "../../cpm/clock.h"
#include "../../cpm/monitor_abi.h"
#include <circle/sched/task.h>
#include <circle/sched/scheduler.h>
#include "terminal_display.h"

extern "C" unsigned char __cpm_tpa_start[], __cpm_tpa_end[];

namespace {
static cpm_terminal terminal;
static volatile unsigned keyboardFlags;
class NetworkTask : public CTask {
public:
    NetworkTask(PiNetwork &net, bool clock) : net(net), clock(clock) {}
    void Run() override { if (clock) net.TimeWorker(); else net.Run(); }
private:
    PiNetwork &net;
    bool clock;
};

uint32_t ReadClock() { return CTimer::Get()->GetUniversalTime(); }
int WriteClock(uint32_t utc) { return CTimer::Get()->SetTime(utc, FALSE); }

class PiConsole {
public:
    PiConsole(CSerialDevice &uart, CTimer &clock) : uart(uart), timer(clock) {}

    const char *Initialize(const cpm_terminal_config &config, CBcmFrameBuffer *fb)
    {
        const char *warning = nullptr;
        transfer = config.uart_transfer;
        cpm_terminal_init(&terminal, config.mode, config.columns, config.rows);
        if (fb && !display.Bind(*fb, terminal)) {
            cpm_terminal_init(&terminal, config.mode, TERM_DEFAULT_COLUMNS, TERM_DEFAULT_ROWS);
            warning = display.Bind(*fb, terminal)
                ? "CONSOLE grid exceeds display; using 80x25\n"
                : "CONSOLE framebuffer too small for 80x25\n";
        }
        cpm_terminal_select_color(&terminal, config.color);
        keyboardFlags = cpm_terminal_key_flags(&terminal);
        display.Refresh(terminal, timer.GetTicks());
        return warning;
    }

    CSerialDevice &uart;
    CTimer &timer;
    TerminalDisplay display;
    bool localInput = false;
    bool transfer = false;
    PiNetwork *network = nullptr;
    PiStorage *storage = nullptr;
    CUSBHCIDevice *usb = nullptr;
    CKeyboardBuffer *keyboard = nullptr;

    static int Read(void *context)
    {
        auto &console = *static_cast<PiConsole *>(context);
        if (console.network) CScheduler::Get()->Yield();
        if (console.usb) {
            console.usb->UpdatePlugAndPlay();
            console.storage->ServiceUSB();
            if (!console.keyboard) {
                auto *device = static_cast<CUSBKeyboardDevice *>(
                    CDeviceNameService::Get()->GetDevice("ukbd1", FALSE));
                if (device) {
                    console.keyboard = new CKeyboardBuffer(device);
                    device->RegisterRemovedHandler(RemoveKeyboard, &console);
                    device->RegisterKeyStatusHandlerRaw(MonitorKeys, TRUE);
                }
            }
        }

        console.display.Refresh(terminal, console.timer.GetTicks());
        unsigned char byte;
        if (console.keyboard && console.keyboard->Read(&byte, 1) == 1) {
            console.localInput = true;
            return byte;
        }
        if (console.transfer || console.uart.Read(&byte, 1) != 1) return -1;
        console.localInput = false;
        cpm_terminal_discard_replies(&terminal);
        return byte;
    }

    static void Write(void *context, unsigned char byte)
    {
        auto &console = *static_cast<PiConsole *>(context);
        if (!console.transfer) console.uart.Write(&byte, 1);
        cpm_terminal_feed(&terminal, byte);
        if (!console.localInput) cpm_terminal_discard_replies(&terminal);
        keyboardFlags = cpm_terminal_key_flags(&terminal);
        console.display.Refresh(terminal, console.timer.GetTicks());
    }

    static int AuxPoll(void *context)
    {
        auto &console = *static_cast<PiConsole *>(context);
        unsigned char byte;
        CScheduler::Get()->Yield();
        if (console.network->TcpSelected()) return console.network->Poll();
        if (!console.network->UartSelected()) return -1;
        int count = console.uart.Read(&byte, 1);
        if (count < 0) return -1;
        return count == 1 ? static_cast<int>(byte) : static_cast<int>(CPM_AUX_EMPTY);
    }

    static int AuxReady(void *context)
    {
        auto &console = *static_cast<PiConsole *>(context);
        return console.network->OutputReady();
    }

    static int AuxWrite(void *context, uint8_t byte)
    {
        auto &console = *static_cast<PiConsole *>(context);
        CScheduler::Get()->Yield();
        if (console.network->TcpSelected()) return console.network->Write(byte);
        if (!console.network->UartSelected()) return -1;
        return console.uart.Write(&byte, 1) == 1 ? 0 : -1;
    }

    void Diagnostic(const char *message)
    {
        if (!transfer) {
            CString text(message);
            uart.Write((const char *)text, text.GetLength());
            return;
        }
        for (const char *p = message; *p; ++p) {
            if (*p == '\n') Write(this, '\r');
            Write(this, *p);
        }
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
        case CPM_TERM_COLOR:
            if (p1 != CPM_TERM_COLOR_VERSION) return CPM_TERM_ERROR;
            if (p2) {
                if (!cpm_terminal_select_color(&terminal, p2)) return CPM_TERM_ERROR;
                console.display.Refresh(terminal, console.timer.GetTicks());
            }
            return terminal.color;
        case CPM_TERM_CELL:
            if (p1 >= terminal.rows || p2 >= terminal.columns) return CPM_TERM_ERROR;
            return terminal.cells[p1][p2].glyph | (terminal.cells[p1][p2].attributes << 16);
        case CPM_TERM_CURSOR:
            if (p1 || p2) return CPM_TERM_ERROR;
            return (terminal.cursor_visible ? 0x10000u : 0u) | (terminal.y << 8) | terminal.x;
        case CPM_TERM_RAW:
            cpm_terminal_discard_replies(&terminal);
            return 0;
        case CPM_MONITOR_IO:
            return p2 ? CPM_MONITOR_ERROR : MonitorControl(p1);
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

void CheckTpa(const CBcmFrameBuffer *framebuffer)
{
    const auto start = reinterpret_cast<uintptr_t>(__cpm_tpa_start);
    const auto end = reinterpret_cast<uintptr_t>(__cpm_tpa_end);
    const auto base = framebuffer ? framebuffer->GetBuffer() : 0;
    const auto size = framebuffer ? framebuffer->GetSize() : 0;
    const bool overlaps_screen = size && base < end && (base >= start || size > start - base);
    if (start < MEM_KERNEL_START || end <= start || end - start != 16 * MEGABYTE ||
        end > MEM_KERNEL_END || CMemorySystem::Get()->GetMemSize() <= MEM_HEAP_START + PAGE_RESERVE ||
        overlaps_screen) {
        CLogger::Get()->Write("CPM", LogError, "FAIL CP/M TPA memory layout");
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
    CheckTpa(nullptr);
    CKernelOptions options;
    CExceptionHandler exceptions;
    CBcmFrameBuffer screen(options.GetWidth(), options.GetHeight(), 32);
    CInterruptSystem interrupts;
    CTimer timer(&interrupts);
    PiStorage storage(interrupts, timer);
    CUSBHCIDevice usb(&interrupts, &timer, TRUE);
    PiConsole console(uart, timer);
    CScheduler scheduler;

    bool screen_ready = screen.Initialize();
    CheckTpa(&screen);
    if (interrupts.Initialize() && timer.Initialize()) {
        storage.Initialize();
        if (usb.Initialize())
            console.usb = &usb;
    }

    const char *display_warning = console.Initialize(storage.ConsoleConfig(), screen_ready ? &screen : nullptr);
    console.Diagnostic("CP/M-ARM build=" BUILD_ID " AArch32\n");
    CLogger::Get()->Initialize(console.transfer ? nullptr : &uart);
    auto *board = CMachineInfo::Get();
    auto *memory = CMemorySystem::Get();
    if (!board || !memory || !memory->GetMemSize() || board->GetModelMajor() != 3) {
        console.Diagnostic("FAIL Pi 3 memory or machine discovery\n");
        halt();
    }
    CString info;
    info.Format("Board=%s RAM=%u MiB ARM=%u MiB\n", board->GetMachineName(),
                board->GetRAMSize(), (unsigned)(memory->GetMemSize() >> 20));
    console.Diagnostic(info);
    console.Diagnostic("READY\n");
    CLogger::Get()->SetNewTarget(nullptr);
    console.Diagnostic(storage.Diagnostics());
    if (display_warning)
        console.Diagnostic(display_warning);
    if (console.transfer)
        console.Diagnostic("UART is assigned to READER/PUNCH\n");
    uart.SetOptions(0);
    PiNetwork network(storage, console.transfer);
    network.Load(storage.Config(), storage.ConfigLength());
    console.network = &network;
    console.storage = &storage;
    cpm_clock_bind(ReadClock, WriteClock);
    cpm_bios_bind_aux(PiConsole::AuxPoll, PiConsole::AuxWrite, &console);
    cpm_bios_aux_endpoint(network.UartSelected() ? CPM_AUX_UART : CPM_AUX_UNAVAILABLE);
    cpm_bios_bind_aux_ready(PiConsole::AuxReady);
    BindMonitor(storage, network);
    timer.RegisterPeriodicHandler(MonitorTick);
    new NetworkTask(network, false);
    new NetworkTask(network, true);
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
