// SPDX-License-Identifier: GPL-3.0-or-later
#include <circle/startup.h>
#include <circle/actled.h>
#include <circle/logger.h>
#include <circle/serial.h>
#include <circle/devicenameservice.h>
#include "console.h"

static_assert(sizeof(void *) == 4 && RASPPI == 3, "Pi 3 AArch32 required");

int main()
{
    CDeviceNameService names;
    CSerialDevice uart;
    if (!uart.Initialize(115200)) {
        CActLED led;
        led.On();
        halt();
        return EXIT_HALT;
    }
    CLogger logger(LogNotice);
    RunConsole(uart);
}
