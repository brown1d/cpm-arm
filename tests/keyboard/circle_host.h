// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// These Circle interfaces are supplied by the host doubles below.
#define _circle_types_h
#define _circle_timer_h
#define _circle_synchronize_h
#define _circle_devicenameservice_h
#define _circle_logger_h
#define _circle_numberpool_h
#define _circle_util_h
#define _circle_macros_h
#define _circle_usb_usbfunction_h
#define _circle_usb_usbendpoint_h
#define _circle_usb_usbrequest_h
#define _circle_usb_usbhostcontroller_h

#include <cassert>
#include <cstdint>
#include <cstring>

using u8 = uint8_t;
using u16 = uint16_t;
using boolean = bool;
constexpr bool TRUE = true, FALSE = false;
constexpr unsigned IRQ_LEVEL = 1;
inline void EnterCritical(unsigned) {}
inline void LeaveCritical() {}

using TKernelTimerHandle = unsigned;
using TKernelTimerHandler = void(TKernelTimerHandle, void *, void *);
#define MSEC2HZ(ms) (ms)

class CTimer {
public:
    static CTimer *Get() { static CTimer timer; return &timer; }
    unsigned GetTicks() const { return ticks; }
    TKernelTimerHandle StartKernelTimer(unsigned delay, TKernelTimerHandler *, void *, void *);
    void CancelKernelTimer(TKernelTimerHandle);
    unsigned ticks = 0;
};

constexpr unsigned USB_TIMEOUT_NONE = 0;
constexpr unsigned DESCRIPTOR_ENDPOINT = 5;
constexpr unsigned REQUEST_IN = 128, REQUEST_OUT = 0;
constexpr unsigned REQUEST_CLASS = 32, REQUEST_TO_INTERFACE = 1;
enum USBError { USBErrorTransaction, USBErrorFrameOverrun };

struct TUSBEndpointDescriptor {
    u8 bmAttributes = 3, bEndpointAddress = 128;
};
struct TUSBDeviceDescriptor {
    u16 idVendor = 0, idProduct = 0;
};
class CUSBDevice {
public:
    const TUSBDeviceDescriptor *GetDeviceDescriptor() { return &descriptor; }
private:
    TUSBDeviceDescriptor descriptor;
};
class CUSBEndpoint {
public:
    CUSBEndpoint(CUSBDevice *, const TUSBEndpointDescriptor *) {}
};
class CUSBRequest {
public:
    using Completion = void(CUSBRequest *, void *, void *);
    CUSBRequest(CUSBEndpoint *, void *buffer, unsigned size) : buffer(buffer), size(size) {}
    void SetCompletionRoutine(Completion *fn, void *arg, void *ctx)
    {
        complete = fn;
        argument = arg;
        context = ctx;
    }
    boolean GetStatus() const { return success; }
    unsigned GetResultLength() const { return size; }
    USBError GetUSBError() const { return error; }

    void *buffer;
    unsigned size;
    Completion *complete = nullptr;
    void *argument = nullptr, *context = nullptr;
    boolean success = false;
    USBError error = USBErrorTransaction;
};
class CUSBHostController {
public:
    boolean SubmitAsyncRequest(CUSBRequest *request, unsigned = 0)
    {
        if (!accept) return false;
        assert(!pending);
        pending = request;
        return true;
    }
    boolean IsPlugAndPlay() const { return pnp; }
    int ControlMessage(CUSBEndpoint *, unsigned, unsigned, unsigned, unsigned, void *, unsigned)
    {
        return 0;
    }
    int Transfer(CUSBEndpoint *, void *, unsigned size, unsigned) { return size; }

    CUSBRequest *pending = nullptr;
    bool accept = true, pnp = true;
};
class CUSBFunction {
public:
    explicit CUSBFunction(CUSBFunction *) {}
    unsigned GetNumEndpoints() const { return 1; }
    const void *GetDescriptor(unsigned kind)
    {
        if (kind != DESCRIPTOR_ENDPOINT || provided) return nullptr;
        provided = true;
        return &descriptor;
    }
    boolean Configure() { return true; }
    unsigned GetInterfaceClass() const { return 3; }
    unsigned GetInterfaceSubClass() const { return 1; }
    unsigned GetInterfaceProtocol() const { return 1; }
    unsigned GetInterfaceNumber() const { return 0; }
    void ConfigurationError(const char *) {}
    CUSBDevice *GetDevice() { return &device; }
    CUSBEndpoint *GetEndpoint0() { return nullptr; }
    CUSBHostController *GetHost() { return &host; }
    inline static CUSBHostController host;

private:
    CUSBDevice device;
    TUSBEndpointDescriptor descriptor;
    bool provided = false;
};
enum LogLevel { LogError, LogWarning };
class CLogger {
public:
    static CLogger *Get() { static CLogger logger; return &logger; }
    void Write(const char *, LogLevel, const char *) {}
};
class CNumberPool {
public:
    explicit CNumberPool(unsigned) {}
    unsigned AllocateNumber(boolean, const char *) { return 1; }
    void FreeNumber(unsigned) {}
};
class CDeviceNameService {
public:
    static CDeviceNameService *Get() { static CDeviceNameService service; return &service; }
    void AddDevice(const char *, unsigned, CUSBFunction *, boolean) {}
    void RemoveDevice(const char *, unsigned, boolean) {}
};

#define PACKED __attribute__((packed))
#define DMA_BUFFER(type, name, count) type name[count]
