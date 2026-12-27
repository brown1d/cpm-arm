/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "network.h"
#include "storage.h"
#include "../../cpm/aux_abi.h"
#include "../../cpm/clock.h"
#include "../../bios/console.h"
#include "../../bios/m3_bios.h"
#include "../../bios/console_backend.h"
#include <circle/net/dnsclient.h>
#include <circle/net/in.h>
#include <circle/net/netsubsystem.h>
#include <circle/net/socket.h>
#include <circle/sched/scheduler.h>
#include <circle/string.h>
#include <circle/timer.h>
#include <circle/util.h>

namespace {
bool Eq(const char *a, const char *b)
{
    return strcasecmp(a, b) == 0;
}

bool Digits(const char *&text, unsigned maximum, unsigned &n)
{
    if (*text < '0' || *text > '9') return false;
    n = 0;
    do {
        n = n * 10 + (*text++ - '0');
        if (n > maximum) return false;
    } while (*text >= '0' && *text <= '9');
    return true;
}

bool Address(const char *text, uint8_t (&bytes)[4])
{
    uint8_t parsed[4];
    for (unsigned i = 0; i != 4; ++i) {
        unsigned octet;
        if (!Digits(text, 255, octet) || *text != (i == 3 ? 0 : '.')) return false;
        parsed[i] = octet;
        if (i != 3) ++text;
    }
    memcpy(bytes, parsed, 4);
    return true;
}

bool Host(const char *s)
{
    unsigned len = strlen(s);
    if (!len || len >= 128) return false;
    unsigned label = 0;
    for (const char *p = s; *p; ++p) {
        char c = *p;
        if (c == '.') {
            if (!label || p[-1] == '-') return false;
            label = 0;
            continue;
        }
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || (label && c == '-')) || ++label > 63) return false;
    }
    return label && s[len - 1] != '-';
}

template<size_t N>
bool Text(const char *value, char (&out)[N])
{
    char decoded[N]{};
    unsigned used = 0;
    bool quoted = *value == '"';
    if (quoted) ++value;
    while (*value && (!quoted || *value != '"')) {
        if (quoted && *value == '\\') {
            ++value;
            if (*value != '\\' && *value != '"') return false;
        }
        if ((unsigned char)*value < 32 || used + 1 >= N) return false;
        decoded[used++] = *value++;
    }
    if (quoted && (*value != '"' || value[1])) return false;
    memcpy(out, decoded, N);
    return true;
}

const char *Name(const NetworkSettings &s)
{
    return s.interface == NetworkSettings::Ethernet ? "ethernet" :
           s.interface == NetworkSettings::Wifi ? "wifi" : "off";
}

void Print(const char *text)
{
    while (*text) cpm_console_putchar(*text++);
}

bool Blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

char *Trim(char *p)
{
    while (Blank(*p)) ++p;
    char *end = p + strlen(p);
    while (end > p && Blank(end[-1])) *--end = 0;
    return p;
}

bool SameAdapter(const NetworkSettings &a, const NetworkSettings &b)
{
    return a.interface == b.interface && a.dhcp == b.dhcp &&
           (a.dhcp || (!memcmp(a.ip, b.ip, 4) && !memcmp(a.mask, b.mask, 4) &&
                       !memcmp(a.gateway, b.gateway, 4) && !memcmp(a.dns, b.dns, 4)));
}

bool Resolve(CNetSubSystem *net, const char *host, CIPAddress &ip)
{
    uint8_t bytes[4];
    if (Address(host, bytes)) {
        ip.Set(bytes);
        return true;
    }
    return !net->GetConfig()->GetDNSServer()->IsNull() && CDNSClient(net).Resolve(host, &ip);
}

uint32_t QueryTime(CNetSubSystem *net, const char *host)
{
    CIPAddress ip;
    if (!Resolve(net, host, ip)) return 0;
    CSocket socket(net, IPPROTO_UDP);
    if (socket.Connect(ip, 123) < 0) return 0;
    uint8_t request[48]{}, reply[1600];
    request[0] = 0x23;
    uint64_t stamp = CTimer::GetClockTicks64() | (1ull << 63);
    for (unsigned i = 0; i < 8; ++i) request[40 + i] = stamp >> (56 - i * 8);
    if (socket.Send(request, sizeof request, MSG_DONTWAIT) != sizeof request) return 0;
    socket.SetOptionReceiveTimeout(1500000);
    int count = socket.Receive(reply, sizeof reply, 0);
    return count > 0 ? cpm_clock_ntp_reply(reply, count, request + 40) : 0;
}

void Quoted(CString &dest, const char *text)
{
    dest.Append("\"");
    for (; *text; ++text) {
        if (*text == '"' || *text == '\\') dest.Append("\\");
        char byte[] = {*text, 0};
        dest.Append(byte);
    }
    dest.Append("\"\n");
}

const char *Route(const NetworkSettings &settings)
{
    switch (settings.transport) {
    case NetworkSettings::Uart: return "uart";
    case NetworkSettings::Tcp: return "tcp";
    case NetworkSettings::Disabled: return "off";
    default: return "auto";
    }
}
}

bool NetworkSettings::Edit(bool aux, const char *key, const char *v)
{
    if (aux) {
        if (Eq(key, "transport")) {
            if (Eq(v, "off")) transport = Disabled;
            else if (Eq(v, "uart")) transport = Uart;
            else if (Eq(v, "tcp")) transport = Tcp;
            else return false;
            return true;
        }
        if (Eq(key, "host")) return Host(v) && Text(v, host);
        if (Eq(key, "port")) {
            unsigned n;
            if (!Digits(v, 65535, n) || *v || !n) return false;
            port = n;
            return true;
        }
        return false;
    }
    if (Eq(key, "interface")) {
        if (Eq(v, "off")) interface = Off;
        else if (Eq(v, "ethernet")) interface = Ethernet;
        else if (Eq(v, "wifi")) interface = Wifi;
        else return false;
        return true;
    }
    if (Eq(key, "addressing")) {
        if (Eq(v, "dhcp")) dhcp = true;
        else if (Eq(v, "static")) dhcp = false;
        else return false;
        return true;
    }
    if (Eq(key, "ip")) return Address(v, ip);
    if (Eq(key, "netmask")) return Address(v, mask);
    if (Eq(key, "gateway")) return Address(v, gateway);
    if (Eq(key, "dns")) return Address(v, dns);
    if (Eq(key, "ntp_server")) {
        if (!strcmp(v, "\"\"")) v = "";
        return (!*v || Host(v)) && Text(v, ntp);
    }
    if (Eq(key, "ssid")) return Text(v, ssid);
    if (Eq(key, "password")) return Text(v, password);
    return false;
}

bool NetworkSettings::ValidNetwork() const
{
    if (interface == Off) return true;
    if (interface == Wifi && (!*ssid || strlen(password) < 8)) return false;
    if (dhcp) return true;
    uint32_t bits = ((uint32_t)mask[0] << 24 | (uint32_t)mask[1] << 16 |
                     (uint32_t)mask[2] << 8 | mask[3]);
    uint32_t inverse = ~bits;
    return bits && !(inverse & (inverse + 1)) && (ip[0] || ip[1] || ip[2] || ip[3]);
}

bool NetworkSettings::ValidAux(bool uart) const
{
    if (transport == Tcp) return port && *host;
    return transport != Uart || uart;
}

PiNetwork::PiNetwork(PiStorage &storage, bool uart) : storage(storage), uart(uart) {}

bool PiNetwork::UartSelected() const
{
    return uart && (active.transport == NetworkSettings::Auto || active.transport == NetworkSettings::Uart);
}

void PiNetwork::Load(const char *ini, size_t count)
{
    unsigned section = 0;
    bool net_invalid = false, aux_invalid = false;
    while (count) {
        size_t length = 0;
        while (length < count && ini[length] != '\n') ++length;
        char line[300];
        bool nul = false;
        for (size_t i = 0; i < length; ++i) nul |= !ini[i];
        if (length < sizeof line && !nul) {
            memcpy(line, ini, length);
            line[length] = 0;
            char *p = Trim(line);
            if (*p == '[') section = !strcmp(p, "[network]") ? 1 : !strcmp(p, "[aux]") ? 2 : 0;
            else if (section && *p && *p != '#' && *p != ';') {
                char *sep = strchr(p, '=');
                if (sep) *sep++ = 0;
                if (!sep || !staged.Edit(section == 2, Trim(p), sep ? Trim(sep) : "")) {
                    if (section == 1) net_invalid = true;
                    else aux_invalid = true;
                }
            }
        } else if (section == 1) net_invalid = true;
        else if (section == 2) aux_invalid = true;
        size_t consumed = length + (length < count);
        ini += consumed;
        count -= consumed;
    }
    active = staged;
    if (net_invalid || !active.ValidNetwork()) {
        active.interface = NetworkSettings::Off;
        net_error = "invalid network configuration";
    }
    if (aux_invalid || !active.ValidAux(uart)) {
        active.transport = NetworkSettings::Disabled;
        aux_error = "invalid AUX configuration";
    }
    staged = active;
}

void PiNetwork::Queue::Push(uint8_t byte)
{
    if (Free()) { bytes[(start + length) % sizeof bytes] = byte; ++length; }
}

int PiNetwork::Queue::Pop()
{
    if (!length) return CPM_AUX_EMPTY;
    int byte = bytes[start];
    Drop(1);
    return byte;
}

unsigned PiNetwork::Queue::Contiguous() const
{
    unsigned end = sizeof bytes - start;
    return length < end ? length : end;
}

void PiNetwork::Queue::Drop(unsigned count)
{
    start = (start + count) % sizeof bytes;
    length -= count;
}

void PiNetwork::Disconnect()
{
    online = false;
    dropped += tx.Used();
    tx.Clear();
    rx.Clear();
    cpm_bios_aux_endpoint(UartSelected() ? CPM_AUX_UART : CPM_AUX_UNAVAILABLE);
}

int PiNetwork::Poll()
{
    if (!online) return -1;
    return rx.Pop();
}

int PiNetwork::Write(uint8_t byte)
{
    unsigned instance = generation;
    auto start = CTimer::GetClockTicks64();
    while (online && instance == generation && !tx.Free() &&
           CTimer::GetClockTicks64() - start < 2000000ull)
        CScheduler::Get()->MsSleep(1);
    if (!online || instance != generation || !tx.Free()) ++dropped;
    else tx.Push(byte);
    return 0;
}

void PiNetwork::Run()
{
    auto *scheduler = CScheduler::Get();
    while (true) {
        if (active.interface == NetworkSettings::Wifi) net_error = "Wi-Fi backend not available";
        if (active.interface != NetworkSettings::Ethernet || restart_required) {
            scheduler->MsSleep(250);
            continue;
        }
        if (!adapter) {
            adapter_settings = active;
            adapter = new CNetSubSystem(active.dhcp ? nullptr : active.ip,
                                          active.mask, active.gateway, active.dns, "cpm-arm");
            if (!adapter->Initialize(FALSE)) {
                net_error = "Ethernet initialization failed";
                restart_required = true;
                continue;
            }
        }
        net_error = adapter->IsRunning() ? nullptr :
                    adapter->GetNetDeviceLayer()->IsRunning() ? "waiting for DHCP" : "Ethernet link down";
        if (!TcpSelected() || net_error) {
            scheduler->MsSleep(250);
            continue;
        }
        unsigned instance = generation;
        CIPAddress ip;
        aux_error = "resolving endpoint";
        char host[sizeof active.host];
        strcpy(host, active.host);
        unsigned port = active.port;
        if (!Resolve(adapter, host, ip) || instance != generation) {
            aux_error = "endpoint resolution failed";
            scheduler->Sleep(2);
            continue;
        }
        CSocket socket(adapter, IPPROTO_TCP);
        aux_error = "connecting";
        if (socket.Connect(ip, port) < 0 || instance != generation) {
            aux_error = "TCP connect failed";
            scheduler->Sleep(2);
            continue;
        }
        online = true;
        cpm_bios_aux_endpoint(CPM_AUX_TCP);
        aux_error = nullptr;
        uint8_t frame[1600];
        while (instance == generation && adapter->IsRunning()) {
            auto status = socket.GetStatus();
            if (!status.bConnected) break;
            if (rx.Free() >= sizeof frame && status.bRxReady) {
                int count = socket.Receive(frame, sizeof frame, MSG_DONTWAIT);
                if (count <= 0) break;
                if (instance != generation) break;
                for (int i = 0; i < count; ++i) rx.Push(frame[i]);
                received += count;
            }
            if (tx.Used() && status.bTxReady) {
                unsigned count = tx.Contiguous();
                if (count > 1024) count = 1024;
                // Send may yield. Give the socket a stable buffer across reconfiguration.
                memcpy(frame, tx.Front(), count);
                int sent = socket.Send(frame, count, MSG_DONTWAIT);
                if (instance != generation || sent < 0) break;
                tx.Drop(sent);
                written += sent;
            }
            scheduler->MsSleep(10);
        }
        Disconnect();
        aux_error = "TCP disconnected";
        scheduler->Sleep(1);
    }
}

void PiNetwork::TimeWorker()
{
    auto *scheduler = CScheduler::Get();
    uint64_t next = 0;
    unsigned instance = generation;
    while (true) {
        if (instance != generation) { instance = generation; next = 0; ntp_error = nullptr; }
        uint64_t now = CTimer::GetClockTicks64();
        if (adapter && active.interface == NetworkSettings::Ethernet && !restart_required &&
            adapter->IsRunning() && *active.ntp && now >= next) {
            char host[sizeof active.ntp];
            strcpy(host, active.ntp);
            auto utc = QueryTime(adapter, host);
            if (instance == generation) {
                if (utc && cpm_clock_sync(utc)) {
                    synchronized_at = CTimer::GetClockTicks64();
                    ntp_error = nullptr;
                    next = now + 3600000000ull;
                } else {
                    ntp_error = "NTP did not return valid time";
                    next = now + 30000000ull;
                }
            }
        }
        scheduler->Sleep(1);
    }
}

void PiNetwork::Apply()
{
    active = staged;
    net_error = nullptr;
    aux_error = nullptr;
    restart_required = adapter && active.interface != NetworkSettings::Off &&
                       !SameAdapter(active, adapter_settings);
    ++generation;
    Disconnect();
}

void PiNetwork::Status(bool aux)
{
    CString line;
    if (aux) {
        line.Format("AUX %s %s:%u CTS=%u RTS=%u RX=%u TX=%u DROPPED=%u %s\r\n",
                    TcpSelected() ? "tcp" : UartSelected() ? "uart" : "off", active.host, active.port,
                    online && tx.Free(), online && rx.Free() >= 1600,
                    received, written, dropped, aux_error ? aux_error : online ? "connected" : "");
        Print(line);
        return;
    }
    const char *state = restart_required ? "configuration requires reboot" :
                        net_error ? net_error : adapter && adapter->IsRunning() &&
                        active.interface == NetworkSettings::Ethernet ? "link ready" : "idle";
    const uint8_t *ip = active.ip, *mask = active.mask, *gw = active.gateway, *dns = active.dns;
    if (adapter && !restart_required && active.interface == NetworkSettings::Ethernet) {
        auto *cfg = adapter->GetConfig();
        ip = cfg->GetIPAddress()->Get();
        mask = cfg->GetNetMask();
        gw = cfg->GetDefaultGateway()->Get();
        dns = cfg->GetDNSServer()->Get();
    }
    line.Format("NET %s %s %s\r\nIP %u.%u.%u.%u MASK %u.%u.%u.%u GW %u.%u.%u.%u DNS %u.%u.%u.%u\r\n",
                Name(active), active.dhcp ? "dhcp" : "static", state,
                ip[0], ip[1], ip[2], ip[3], mask[0], mask[1], mask[2], mask[3],
                gw[0], gw[1], gw[2], gw[3], dns[0], dns[1], dns[2], dns[3]);
    Print(line);
    auto clock = cpm_clock_state();
    bool stale = clock == 2 && (ntp_error ||
                 CTimer::GetClockTicks64() - synchronized_at > 7200000000ull);
    line.Format("TIME %s NTP %s LAST UTC EPOCH %u %s\r\n",
                stale ? "stale" : clock == 2 ? "synchronized" : clock == 1 ? "manual" : "unset",
                *active.ntp ? active.ntp : "off", cpm_clock_last_sync(), ntp_error ? ntp_error : "");
    Print(line);
}

void PiNetwork::Save()
{
    CString text, address;
    text.Format("[network]\ninterface=%s\naddressing=%s\n", Name(staged), staged.dhcp ? "dhcp" : "static");
    const struct { const char *key; const uint8_t *ip; } addresses[] = {
        {"ip", staged.ip}, {"netmask", staged.mask}, {"gateway", staged.gateway}, {"dns", staged.dns}
    };
    for (const auto &item : addresses) {
        const auto *p = item.ip;
        address.Format("%s=%u.%u.%u.%u\n", item.key, p[0], p[1], p[2], p[3]);
        text.Append(address);
    }
    text.Append("ntp_server=");
    text.Append(staged.ntp);
    text.Append("\nssid=");
    Quoted(text, staged.ssid);
    text.Append("password=");
    Quoted(text, staged.password);
    if (staged.transport != NetworkSettings::Auto) {
        address.Format("\n[aux]\ntransport=%s\n", Route(staged));
        text.Append(address);
        if (staged.transport == NetworkSettings::Tcp) {
            address.Format("host=%s\nport=%u\n", staged.host, staged.port);
            text.Append(address);
        }
    }
    Print(storage.SaveNetwork(text, text.GetLength())
        ? "CPM.INI saved\r\n" : "CPM.INI save failed; check SD:/CPM.NEW and SD:/CPM.BAK\r\n");
}

bool PiNetwork::Command(const char *command)
{
    if (Eq(command, "NET STATUS")) Status(false);
    else if (Eq(command, "AUX STATUS")) Status(true);
    else if (Eq(command, "NET DISCARD")) { staged = active; Print("Staged settings discarded\r\n"); }
    else if (Eq(command, "NET CONFIG")) {
        Print("Network and auxiliary examples\r\n"
              "NET SET interface ethernet\r\n"
              "NET SET addressing static\r\n"
              "NET SET ip 192.0.2.40\r\n"
              "NET SET netmask 255.255.255.0\r\n"
              "NET SET gateway 192.0.2.1\r\n"
              "NET SET dns 192.0.2.53\r\n"
              "NET SET ntp_server time.example.net\r\n"
              "NET SET ssid \"Workshop Network\"\r\n"
              "NET PASSWORD          Hidden input\r\n"
              "NET APPLY             Apply settings\r\n"
              "NET SAVE              Write CPM.INI\r\n"
              "NET DISCARD           Discard edits\r\n"
              "AUX OFF               Disable AUX\r\n"
              "AUX UART              Select UART\r\n"
              "AUX TCP CONNECT 192.0.2.10 7000\r\n");
    } else if (!strncasecmp(command, "NET SET ", 8)) {
        char key[32];
        const char *space = strchr(command + 8, ' ');
        if (space && static_cast<size_t>(space - (command + 8)) < sizeof key) {
            unsigned n = space - (command + 8);
            memcpy(key, command + 8, n);
            key[n] = 0;
            while (*space == ' ') ++space;
            if (!Eq(key, "password") && staged.Edit(false, key, space)) {
                Print("Setting staged\r\n");
                return true;
            }
        }
        Print("Invalid setting\r\n");
    } else if (Eq(command, "NET PASSWORD")) {
        char value[64]{};
        unsigned length = 0;
        bool valid = true;
        Print("Wi-Fi password (hidden): ");
        for (;;) {
            auto c = cpm_console_getchar();
            if (c == '\r' || c == 3) { if (c == 3) valid = false; break; }
            if (c == 8 && length) value[--length] = 0;
            else if (c >= 32 && c < 127) {
                if (length + 1 >= sizeof value) valid = false;
                else value[length++] = c;
            }
        }
        if (valid && (!length || length >= 8)) {
            memcpy(staged.password, value, sizeof value);
            Print("\r\nPassword staged\r\n");
        } else Print("\r\nPassword not changed\r\n");
        for (volatile char &byte : value) byte = 0;
    } else if (Eq(command, "NET APPLY") || Eq(command, "NET SAVE")) {
        if (!staged.ValidNetwork() || !staged.ValidAux(uart)) Print("Invalid network or AUX configuration\r\n");
        else if (Eq(command, "NET SAVE")) Save();
        else {
            Apply();
            Print(restart_required ? "Use NET SAVE, then cold boot to change Ethernet settings\r\n"
                                   : "Network configuration applied\r\n");
        }
    } else if (Eq(command, "AUX UART") || Eq(command, "AUX OFF")) {
        bool selecting_uart = Eq(command, "AUX UART");
        if (selecting_uart && !uart) Print("UART is assigned to the console\r\n");
        else {
            staged.transport = selecting_uart ? NetworkSettings::Uart : NetworkSettings::Disabled;
            active.transport = staged.transport;
            ++generation;
            Disconnect();
            Print("AUX route selected\r\n");
        }
    } else if (!strncasecmp(command, "AUX TCP CONNECT ", 16)) {
        const char *start = command + 16;
        const char *end = strchr(start, ' ');
        char host[sizeof staged.host];
        size_t length = end ? end - start : 0;
        unsigned number;
        if (!length || length >= sizeof host) Print("Use AUX TCP CONNECT <host> <port>\r\n");
        else {
            memcpy(host, start, length);
            host[length] = 0;
            while (*end == ' ') ++end;
            if (!Host(host) || !Digits(end, 65535, number) || !number || *end)
                Print("Invalid TCP endpoint\r\n");
            else {
                strcpy(staged.host, host);
                strcpy(active.host, host);
                staged.port = active.port = number;
                staged.transport = active.transport = NetworkSettings::Tcp;
                ++generation;
                Disconnect();
                aux_error = nullptr;
                Print("TCP route scheduled\r\n");
            }
        }
    } else return false;
    return true;
}
