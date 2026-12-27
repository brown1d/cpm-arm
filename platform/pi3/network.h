/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CPM_PI_NETWORK_H
#define CPM_PI_NETWORK_H
#include <stdint.h>
#include <stddef.h>

class CNetSubSystem;
class PiStorage;

struct NetworkSettings {
    enum { Off, Ethernet, Wifi } interface = Off;
    enum { Auto, Disabled, Uart, Tcp } transport = Auto;
    bool dhcp = true;
    uint8_t ip[4]{}, mask[4]{}, gateway[4]{}, dns[4]{};
    char ssid[33]{}, password[64]{}, ntp[128]{}, host[128]{};
    unsigned port = 0;
    bool Edit(bool aux, const char *key, const char *value);
    bool ValidNetwork() const;
    bool ValidAux(bool uart) const;
};

class PiNetwork {
public:
    PiNetwork(PiStorage &storage, bool uart);
    void Load(const char *ini, size_t length);
    bool Command(const char *command);
    void Run();
    void TimeWorker();
    bool WantsBackground() const { return active.interface == NetworkSettings::Ethernet; }
    bool TcpSelected() const { return active.transport == NetworkSettings::Tcp; }
    bool UartSelected() const;
    bool OutputReady() const { return UartSelected() || (online && tx.Free()); }
    int Poll();
    int Write(uint8_t byte);

private:
    class Queue {
        uint8_t bytes[4096]{};
        unsigned start = 0, length = 0;
    public:
        unsigned Used() const { return length; }
        unsigned Free() const { return sizeof bytes - length; }
        void Clear() { start = length = 0; }
        void Push(uint8_t byte);
        int Pop();
        const uint8_t *Front() const { return bytes + start; }
        unsigned Contiguous() const;
        void Drop(unsigned count);
    };

    PiStorage &storage;
    const bool uart;
    NetworkSettings active{}, staged{}, adapter_settings{};
    CNetSubSystem *adapter = nullptr;
    Queue rx, tx;
    unsigned generation = 0, written = 0, received = 0, dropped = 0;
    uint64_t synchronized_at = 0;
    bool online = false, restart_required = false;
    const char *net_error = nullptr, *aux_error = nullptr, *ntp_error = nullptr;
    void Disconnect();
    void Apply();
    void Status(bool aux);
    void Save();
};

#endif
