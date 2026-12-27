// SPDX-License-Identifier: GPL-3.0-or-later
#include "terminal_display.h"
#include <circle/bcmpropertytags.h>
#include <circle/koptions.h>
#include <circle/util.h>
#include <circle/synchronize.h>
#include <circle/timer.h>

namespace {
constexpr uint32_t RGB(unsigned red, unsigned green, unsigned blue)
{
    return red | (green << 8) | (blue << 16);
}

constexpr uint32_t Foreground[][2] = {
    {RGB(191, 191, 191), RGB(238, 238, 238)}, // White
    {RGB(224, 150, 48), RGB(255, 194, 85)},   // Amber
    {RGB(77, 194, 95), RGB(131, 238, 147)},    // Green
};

bool RedFirst()
{
    if (auto *options = CKernelOptions::Get()) {
        const char *order = options->GetAppOptionString("fborder", "");
        if (!strcmp(order, "rgb")) return true;
        if (!strcmp(order, "bgr")) return false;

        // Circle's legacy framebuffer allocation leaves the pixel-order
        // request unset. In that path the firmware hint gives the byte order.
        unsigned swap = options->GetAppOptionDecimal("bcm2708_fb.fbswap");
        if (swap <= 1) return swap == 0;
    }

    constexpr unsigned GetPixelOrder = 0x00040006;
    CBcmPropertyTags tags;
    TPropertyTagSimple order{};
    // Use the Pi's legacy blue-first layout if neither hint is available.
    return tags.GetTag(GetPixelOrder, &order, sizeof order) && order.nValue == 1;
}

unsigned Min(unsigned a, unsigned b) { return a < b ? a : b; }

bool LinePixel(unsigned glyph, unsigned x, unsigned y, unsigned w, unsigned h)
{
    // Direction bits for horizontal and vertical half strokes, in order
    // left, right, above, below. DEC rule characters meet at cell boundaries.
    unsigned direction;
    switch (glyph) {
    case 0x2500: direction = 3; break;
    case 0x2502: direction = 12; break;
    case 0x250c: direction = 10; break;
    case 0x2510: direction = 9; break;
    case 0x2514: direction = 6; break;
    case 0x2518: direction = 5; break;
    case 0x251c: direction = 14; break;
    case 0x2524: direction = 13; break;
    case 0x252c: direction = 11; break;
    case 0x2534: direction = 7; break;
    default: direction = 15; break;
    }
    unsigned middleX = w / 2, middleY = h / 2;
    return (y == middleY &&
            ((x <= middleX && (direction & 1)) || (x >= middleX && (direction & 2)))) ||
           (x == middleX &&
            ((y <= middleY && (direction & 4)) || (y >= middleY && (direction & 8))));
}
}

bool TerminalDisplay::Bind(CBcmFrameBuffer &buffer, const cpm_terminal &model)
{
    if (!buffer.GetBuffer() || !buffer.GetPitch() || buffer.GetDepth() != 32 ||
        buffer.GetWidth() > buffer.GetPitch() / 4 ||
        buffer.GetHeight() > buffer.GetSize() / buffer.GetPitch()) return false;
    unsigned fontWidth = font.GetCharWidth();
    unsigned fontHeight = font.GetCharHeight();
    unsigned maxWidth = buffer.GetWidth() / model.columns;
    unsigned maxHeight = buffer.GetHeight() / model.rows;
    if (maxWidth < 6 || maxHeight < 9) return false;
    unsigned scale = Min(maxWidth / fontWidth, maxHeight / fontHeight);
    cellWidth = scale ? fontWidth * scale : Min(fontWidth, maxWidth);
    cellHeight = scale ? fontHeight * scale : Min(fontHeight, maxHeight);
    left = (buffer.GetWidth() - cellWidth * model.columns) / 2;
    top = (buffer.GetHeight() - cellHeight * model.rows) / 2;
    redFirst = RedFirst();
    frame = &buffer;
    memset(reinterpret_cast<void *>(frame->GetBuffer()), 0, frame->GetSize());
    DataMemBarrier();
    return true;
}

void TerminalDisplay::Draw(const cpm_terminal &t, unsigned x, unsigned y)
{
    cpm_terminal_cell cell = t.cells[y][x];
    unsigned code = cell.glyph;
    bool reverse = bool(cell.attributes & CPM_TERM_REVERSE) ^ t.reverse ^ bell;
    bool hide = (cell.attributes & CPM_TERM_HIDDEN) || ((cell.attributes & CPM_TERM_BLINK) && blink);
    unsigned foreground = Foreground[t.color - CPM_TERM_WHITE][bool(cell.attributes & CPM_TERM_BOLD)];
    if (!redFirst)
        foreground = ((foreground & 0xff) << 16) | (foreground & 0xff00) | (foreground >> 16);
    unsigned background = 0;
    if (reverse) { background = foreground; foreground = 0; }
    unsigned px = left + x * cellWidth;
    unsigned py = top + y * cellHeight;
    unsigned pitch = frame->GetPitch();
    bool cursor = t.cursor_visible && x == t.x && y == t.y;
    for (unsigned sy = 0; sy < cellHeight; ++sy) {
        auto *row = reinterpret_cast<uint32_t *>(frame->GetBuffer() + (py + sy) * pitch) + px;
        auto bits = font.GetPixelLine(static_cast<char>(code <= 255 ? code : '?'),
                                      sy * font.GetCharHeight() / cellHeight);
        for (unsigned sx = 0; sx < cellWidth; ++sx) {
            bool pixel;
            if (code >= 0x2500 && code <= 0x253c) pixel = LinePixel(code, sx, sy, cellWidth, cellHeight);
            else if (code >= 0x2581 && code <= 0x2588)
                pixel = sy >= cellHeight - cellHeight * (code - 0x2580) / 8;
            else if (code >= 0x23ba && code <= 0x23bd) {
                unsigned line = code - 0x23ba;
                pixel = sy == cellHeight * (line + (line >= 2 ? 3 : 1)) / 8;
            } else if (code == 0x2592) pixel = (sx + sy) % 2;
            else pixel = font.GetPixel(sx * font.GetCharWidth() / cellWidth, bits);
            if (cell.attributes & CPM_TERM_UNDERLINE && sy == cellHeight - 2) pixel = true;
            if (hide) pixel = false;
            if (cursor && sy == cellHeight - 1) pixel = !pixel;
            row[sx] = pixel ? foreground : background;
        }
    }
}

void TerminalDisplay::Refresh(cpm_terminal &model, unsigned ticks)
{
    if (!frame) return;
    if (model.bell != bellCount) {
        bellCount = model.bell;
        bellTime = ticks;
        bell = true;
        cpm_terminal_redraw(&model);
    } else if (bell && ticks - bellTime >= MSEC2HZ(70)) {
        bell = false;
        cpm_terminal_redraw(&model);
    }
    bool phase = (ticks / MSEC2HZ(500)) & 1;
    if (blink != phase) {
        blink = phase;
        for (unsigned y = 0; y < model.rows; ++y)
            for (unsigned x = 0; x < model.columns; ++x)
                if (model.cells[y][x].attributes & CPM_TERM_BLINK) Draw(model, x, y);
    }
    for (unsigned y = 0; y < model.rows; ++y) {
        for (unsigned x = model.dirty_first[y]; x < model.dirty_end[y]; ++x) Draw(model, x, y);
        model.dirty_first[y] = model.columns;
        model.dirty_end[y] = 0;
    }
    DataMemBarrier();
}
