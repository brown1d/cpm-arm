// SPDX-License-Identifier: GPL-3.0-or-later
#include <circle/startup.h>
#include <circle/actled.h>
#include <circle/logger.h>
#include <circle/serial.h>
#include <circle/devicenameservice.h>
#include <circle/string.h>
#include <circle/memory.h>
#include <circle/machineinfo.h>
#include "build_id.h"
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
    auto print = [&](const char *line) {
        CString s(line);
        uart.Write((const char *)s, s.GetLength());
    };
    print("CP/M-ARM build=" BUILD_ID " AArch32\n");
    CLogger logger(LogNotice);
    if (!logger.Initialize(&uart)) {
        print("FAIL logger initialization\n");
        halt();
        return EXIT_HALT;
    }
    auto *board = CMachineInfo::Get();
    auto *memory = CMemorySystem::Get();
    if (!board || !memory || !memory->GetMemSize()) {
        print("FAIL memory or machine discovery\n");
    } else {
        CString info;
        info.Format("Board=%s RAM=%u MiB ARM=%u MiB\n", board->GetMachineName(),
                    board->GetRAMSize(), (unsigned)(memory->GetMemSize() >> 20));
        print(info);
        if (board->GetModelMajor() != 3)
            print("FAIL expected Pi 3\n");
        else {
            print("READY\n");
            logger.SetNewTarget(nullptr);
            RunConsole(uart);
        }
    }
    halt();
    return EXIT_HALT;
}
