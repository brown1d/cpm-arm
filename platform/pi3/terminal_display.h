// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPM_PI3_TERMINAL_DISPLAY_H
#define CPM_PI3_TERMINAL_DISPLAY_H

#include <circle/bcmframebuffer.h>
#include <circle/chargenerator.h>
#include "../../bios/terminal.h"

class TerminalDisplay {
public:
    bool Bind(CBcmFrameBuffer &, const cpm_terminal &);
    void Refresh(cpm_terminal &, unsigned ticks);

private:
    CBcmFrameBuffer *frame = nullptr;
    CCharGenerator font{Font8x16};
    unsigned cellWidth = 0, cellHeight = 0, left = 0, top = 0;
    unsigned bellCount = 0, bellTime = 0;
    bool blink = false, bell = false, redFirst = true;

    void Draw(const cpm_terminal &, unsigned x, unsigned y);
};

#endif
