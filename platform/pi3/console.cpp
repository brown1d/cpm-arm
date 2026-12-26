// SPDX-License-Identifier: GPL-3.0-or-later
#include <circle/devicenameservice.h>
#include <circle/exceptionhandler.h>
#include <circle/input/keyboardbuffer.h>
#include <circle/interrupt.h>
#include <circle/koptions.h>
#include <circle/screen.h>
#include <circle/serial.h>
#include <circle/timer.h>
#include <circle/usb/usbhcidevice.h>
#include "../../apps/console_echo.h"
#include "../../bios/console.h"
#include "../../bios/console_backend.h"
#include "console.h"
#include "storage.h"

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
}

[[noreturn]] void RunConsole(CSerialDevice &uart)
{
    CKernelOptions options;
    CExceptionHandler exceptions;
    CScreenDevice screen(options.GetWidth(), options.GetHeight());
    CInterruptSystem interrupts;
    CTimer timer(&interrupts);
    PiStorage storage(interrupts, timer);
    CUSBHCIDevice usb(&interrupts, &timer, TRUE);
    PiConsole console(uart);

    if (screen.Initialize())
        console.screen = &screen;
    if (interrupts.Initialize() && timer.Initialize()) {
        storage.Initialize(uart);
        if (usb.Initialize())
            console.usb = &usb;
    }

    uart.SetOptions(0);
    cpm_console_bind(PiConsole::Read, PiConsole::Write, &console);
    for (const char *p = "Echo console\r\n"; *p; ++p)
        cpm_console_putchar(static_cast<unsigned char>(*p));

    unsigned column = 0;
    for (;;)
        cpm_echo_step(&column);
}
