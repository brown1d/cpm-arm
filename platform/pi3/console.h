// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_PI3_CONSOLE_H
#define CPM_PI3_CONSOLE_H

class CSerialDevice;
[[noreturn]] void RunConsole(CSerialDevice &uart);

#endif
