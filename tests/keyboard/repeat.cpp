// SPDX-License-Identifier: GPL-3.0-or-later
#include "circle_host.h"
#include <circle/usb/usbkeyboard.h>
#include <algorithm>
#include <map>
#include <string>
#include <cstdio>

// Use the real Circle repeat state, HID completion handler and keyboard report
// decoder. Only hardware services and the relevant key translations are simulated.
CKeyMap::CKeyMap() = default;
CKeyMap::~CKeyMap() = default;
u8 CKeyMap::GetLEDStatus() const { return 0; }
u16 CKeyMap::Translate(u8 code, u8 modifiers)
{
    if (code == 0x28 || code == 0x58) return '\r';
    if (code == 4) return modifiers & KEY_LSHIFT_MASK ? 'A' : 'a';
    return 0;
}
const char *CKeyMap::GetString(u16 code, u8, char out[2]) const
{
    if (!code) return nullptr;
    out[0] = static_cast<char>(code);
    out[1] = 0;
    return out;
}

struct Alarm {
    unsigned deadline;
    TKernelTimerHandler *callback;
    void *arg, *context;
};

static std::map<TKernelTimerHandle, Alarm> alarms;
static TKernelTimerHandle latest;
static std::string output;

TKernelTimerHandle CTimer::StartKernelTimer(unsigned delay, TKernelTimerHandler *fn, void *arg, void *context)
{
    alarms.emplace(++latest, Alarm{ticks + delay, fn, arg, context});
    return latest;
}
void CTimer::CancelKernelTimer(TKernelTimerHandle handle) { alarms.erase(handle); }

static void advance(unsigned elapsed)
{
    CTimer &clock = *CTimer::Get();
    unsigned end = clock.ticks + elapsed;
    for (;;) {
        auto soon = std::min_element(alarms.begin(), alarms.end(), [](const auto &a, const auto &b) {
            return a.second.deadline < b.second.deadline;
        });
        if (soon == alarms.end() || soon->second.deadline > end) break;
        auto [handle, alarm] = *soon;
        alarms.erase(soon);
        clock.ticks = alarm.deadline;
        alarm.callback(handle, alarm.arg, alarm.context);
    }
    clock.ticks = end;
}

static void complete(const u8 *report, USBError error = USBErrorTransaction)
{
    auto &host = CUSBFunction::host;
    auto *request = host.pending;
    assert(request);
    host.pending = nullptr;
    request->success = report != nullptr;
    request->error = error;
    if (report) std::memcpy(request->buffer, report, request->size);
    request->complete(request, request->argument, request->context);
}

static void report(u8 key = 0, u8 modifiers = 0, u8 other = 0)
{
    const u8 keys[8] = {modifiers, 0, key, other, 0, 0, 0, 0};
    complete(keys);
}

static void record(const char *text) { output += text; }

static void configure(CUSBKeyboardDevice &keyboard)
{
    CUSBFunction::host = CUSBHostController{};
    assert(keyboard.Configure());
    keyboard.RegisterKeyPressedHandler(record);
    output.clear();
}

static void polling_stops(bool fail_restart)
{
    CUSBKeyboardDevice keyboard(nullptr);
    configure(keyboard);
    report(0x28, KEY_LSHIFT_MASK);
    advance(400);
    assert(output == "\r\r");
    if (fail_restart) {
        CUSBFunction::host.accept = false;
        report(0x28, KEY_LSHIFT_MASK);
    } else {
        for (unsigned i = 0; i < 50; ++i) complete(nullptr);
    }
    assert(!CUSBFunction::host.pending);
    const auto queued = output;
    advance(1000);
    if (output != queued) {
        std::fprintf(stderr, "FAIL ENTER repeated after %s without a new HID report\n",
                     fail_restart ? "request resubmission failed" : "the HID error limit stopped polling");
        std::abort();
    }
    assert(alarms.empty());
}

static void polling_recovers()
{
    CUSBKeyboardDevice keyboard(nullptr);
    configure(keyboard);
    report(0x28, KEY_LSHIFT_MASK);
    complete(nullptr, USBErrorFrameOverrun);
    advance(400);
    assert(output == "\r\r");

    complete(nullptr);
    assert(CUSBFunction::host.pending);
    const auto queued = output;
    advance(1000);
    if (output != queued) {
        std::fprintf(stderr, "FAIL ENTER repeated after a recoverable USB report error\n");
        std::abort();
    }
    report(4);
    assert(output == "\r\ra");  // the previous Shift state was released
    report();
    delete CUSBFunction::host.pending;
    CUSBFunction::host.pending = nullptr;
}

static void healthy_reports()
{
    {
        CUSBKeyboardDevice keyboard(nullptr);
        configure(keyboard);
        for (unsigned i = 0; i < 100; ++i) {
            report(0x28);
            report();
            advance(1);
        }
        advance(1000);
        assert(output == std::string(100, '\r') && alarms.empty());

        output.clear();
        report(0x28);
        report(0x28);  // unchanged report must leave the original delay intact
        advance(399);
        assert(output == "\r");
        advance(81);
        assert(output == "\r\r\r");
        auto old = latest;
        auto stale = alarms.at(old);
        report(4, 0, 0x28);  // another key takes ownership of repeat
        stale.callback(old, stale.arg, stale.context);
        report(4);
        advance(480);
        assert(output == "\r\r\raaa");
        report();
        advance(1000);
        assert(output == "\r\r\raaa" && alarms.empty());

        report(0x58);
        auto released = latest;
        auto late = alarms.at(released);
        report();
        late.callback(released, late.arg, late.context);
        assert(output == "\r\r\raaa\r" && alarms.empty());

        // A device removal can occur with a repeat timer armed.
        report(0x28);
        assert(!alarms.empty());
    }
    delete CUSBFunction::host.pending;
    CUSBFunction::host.pending = nullptr;
    advance(1000);
    assert(alarms.empty());
}

int main(int argc, char **)
{
    if (argc > 1) {
        polling_recovers();  // isolate this failure when comparing with the old source
        return 0;
    }
    polling_stops(false);
    polling_stops(true);
    polling_recovers();
    healthy_reports();
    std::puts("PASS Circle HID error, ENTER, repeat ownership and removal regression");
}
