// SPDX-License-Identifier: GPL-3.0-or-later
#include <circle/devicenameservice.h>
#include <circle/bcmframebuffer.h>
#include <circle/exceptionhandler.h>
#include <circle/input/keyboardbuffer.h>
#include <circle/interrupt.h>
#include <circle/koptions.h>
#include <circle/memory.h>
#include <circle/memorymap.h>
#include <circle/screen.h>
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

extern "C" unsigned char __cpm_tpa_start[], __cpm_tpa_end[];

namespace {
class PiConsole {
public:
    explicit PiConsole(CSerialDevice &uart) : uart(uart) {}

    CSerialDevice &uart;
    CScreenDevice *screen = nullptr;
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

        unsigned char byte;
        if (console.keyboard && console.keyboard->Read(&byte, 1) == 1)
            return byte;
        return console.uart.Read(&byte, 1) == 1 ? byte : -1;
    }

    static void Write(void *context, unsigned char byte)
    {
        auto &console = *static_cast<PiConsole *>(context);
        console.uart.Write(&byte, 1);
        if (console.screen)
            console.screen->Write(&byte, 1);
    }

private:
    static void RemoveKeyboard(CDevice *, void *context)
    {
        auto &console = *static_cast<PiConsole *>(context);
        delete console.keyboard;
        console.keyboard = nullptr;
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

extern "C" void cpm_sync_executable()
{
    SyncDataAndInstructionCache();
}

[[noreturn]] void RunConsole(CSerialDevice &uart)
{
    CheckTpa(uart, nullptr);
    CKernelOptions options;
    CExceptionHandler exceptions;
    CScreenDevice screen(options.GetWidth(), options.GetHeight());
    CInterruptSystem interrupts;
    CTimer timer(&interrupts);
    PiStorage storage(interrupts, timer);
    CUSBHCIDevice usb(&interrupts, &timer, TRUE);
    PiConsole console(uart);

    bool screen_ready = screen.Initialize();
    CheckTpa(uart, screen.GetFrameBuffer());
    if (screen_ready)
        console.screen = &screen;
    if (interrupts.Initialize() && timer.Initialize()) {
        storage.Initialize(uart);
        if (usb.Initialize())
            console.usb = &usb;
    }

    uart.SetOptions(0);
    cpm_console_bind(PiConsole::Read, PiConsole::Write, &console);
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
