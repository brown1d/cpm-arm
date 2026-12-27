# FEAT-04 — Network, clock and auxiliary TCP transport

**Status:** Ethernet, NTP, the clock interface and auxiliary TCP are implemented.
Wi-Fi credentials are supported in configuration. Wi-Fi association still
requires the Circle WLAN firmware and supplicant integration. For commands
and implementation limits, see the [operator guide](monitor.md).

## CPM.INI

Keep the existing `[drives]` and `[console]` sections. Add optional
`[network]` and `[aux]` sections. Networking defaults to off. With no
`[aux]` section, the existing `[console] uart=transfer` setting still
selects physical UART for READER/PUNCH. The default serial-console profile
keeps the physical UART assigned to the console.

Example static Ethernet configuration with an outbound auxiliary TCP link.
The addresses and names are examples.

```ini
[network]
interface=ethernet
addressing=static
ip=192.0.2.40
netmask=255.255.255.0
gateway=192.0.2.1
dns=192.0.2.53
ntp_server=time.example.net

[aux]
transport=tcp
host=transfer.example.net
port=7000
```

Example Wi-Fi network section. Use the same IPv4 keys as Ethernet when
`addressing=static`. With DHCP, show the effective lease values in the
monitor.

```ini
[network]
interface=wifi
addressing=dhcp
ssid="Workshop Network"
password="replace-on-the-card"
ntp_server=192.0.2.123
```

| Section | Setting | Meaning |
|---|---|---|
| `network` | `interface` | `off`, `ethernet`, or `wifi`. One active interface in the first release. |
| `network` | `addressing` | `static` or `dhcp`. DHCP is the default when enabled. |
| `network` | `ip`, `netmask`, `gateway`, `dns` | IPv4 address, contiguous subnet mask, default gateway and DNS resolver for static mode. IP and netmask are required in static mode. An omitted gateway restricts traffic to the local subnet. An omitted DNS resolver allows numeric hosts only. DHCP supplies these values in DHCP mode. |
| `network` | `ssid`, `password` | Wi-Fi station SSID and WPA2-Personal passphrase. Check credential lengths and preserve case and spaces. Accept quoted values with escaped quotes and backslashes. |
| `network` | `ntp_server` | Optional IPv4 address or DNS hostname. Omitted or empty disables network time sync. |
| `aux` | `transport` | `off`, `uart`, or `tcp`. An explicit setting selects the auxiliary route. Physical `uart` requires the UART transfer profile. |
| `aux` | `host`, `port` | Required for TCP. Use an IPv4 address or DNS hostname, and a TCP port from 1 through 65535. The Pi is the client. |

Parse and validate network and auxiliary settings independently of disk
mounts. Malformed optional settings disable the affected service and
leave the CCP and available disks usable. A TCP route whose configuration
or connection fails stays offline until corrected. It must never send
bytes through a different device automatically. Preserve the rest of
`CPM.INI` when editing. The parser and monitor writer enforce a 4,096-byte INI limit.

Wi-Fi credentials are plaintext on the FAT boot volume. Redact passwords
from status, logs, errors and example configurations. Capture credentials
through a local monitor prompt with echo disabled. Keep working INI files
and any recovery copies with credentials out of source, release templates
and captured evidence. Validate the matching WLAN firmware and notices
for each board before shipping Wi-Fi support. Report unsupported hardware,
missing firmware and association failures through network status.
[Pinned Circle WLAN sample](https://github.com/rsta2/circle/tree/20bc3101116de089a9a6deb6d5d909725cbf26be/addon/wlan/sample/hello_wlan)

## Background startup

Reach the CCP prompt without waiting for device initialization, link,
Wi-Fi association, DHCP, DNS, NTP or TCP connection. Start the network
worker after local startup. Start dependent services only when their
prerequisites are ready. All waits, deadlines, retry backoff and health
checks use the monotonic timer. Unplugged Ethernet, a bad Wi-Fi password
and an unreachable server must leave console, disk and native applications
responsive. Polling from console input alone is insufficient. Schedule
network work during transfers and while the CCP waits for input. Audit
progress during CPU-bound transients separately.

Evaluate the pinned Circle Ethernet/WLAN adapters, scheduler, DHCP, DNS,
socket API and NTP client. Bound receive and transmit queues, and make
each hardware and protocol step yield within a defined work budget.
Pass data to the C BIOS through bounded queues and state snapshots.
Network tasks must never call BDOS or reenter FatFs or USB code from an
interrupt. Establish an initialization and teardown order safe for the
shared Pi USB controller. [Circle network subsystem](https://circle-rpi.readthedocs.io/en/48.0/subsystems/tcp-ip-networking.html)

## Clock and CP/M conventions

When configured, resolve a named NTP server once the resolver is usable.
Query a numeric server directly. Validate a reply against the outstanding
request and check server synchronization and timestamp validity. Set and
periodically refresh the Pi's system time in UTC after a valid reply.
The clock continues advancing after loss of network. Report unset,
manually set, synchronized or stale time and the last successful sync
in the monitor. Without a valid time source after power-on, report the
clock as unset. Keep this wall clock separate from the monotonic timer
used for input, scheduling and timeouts.
[NTPv4 specification](https://www.rfc-editor.org/info/rfc5905/)

Use the CP/M Plus BIOS **TIME function 26** convention. A get flag of
`0x00` refreshes the time fields in the system control block (SCB). A
set flag of `0xFF` takes the time from those fields. Store the date as
a two-byte little-endian day number with 1 January 1978 as day 1. Use
packed BCD hours, minutes and seconds. Reject invalid dates and BCD
fields. Reserve day zero for unset time in the ARM implementation.
Use the existing packed BDOS 50 BIOS block on native ARM to carry the
function and flag. The second parameter is unused. TIME operates on the
resident SCB time fields as on CP/M Plus. Provide application-facing
BDOS 104 and 105 with the CP/M Plus four-byte date/time buffer. BDOS 104
sets seconds to zero. BDOS 105 returns seconds separately in BCD.
CP/M 2.2 had no equivalent standard clock
call. Preserve the numbering and behavior of existing CP/M-M3 BIOS
services. Verify the available slots and document how the ARM port maps
the Plus time fields. [Digital Research CP/M Plus System Guide](https://bitsavers.computerhistory.org/pdf/digitalResearch/cpm_plus/CPM_Plus_System_Guide_Jan83.pdf) · [CP/M Plus Programmer’s Guide](https://www.bitsavers.org/pdf/digitalResearch/cpm_plus/CPM_Plus_Programmers_Guide_Jan83.pdf)

## READER/PUNCH over TCP

Route the standard BIOS READER/PUNCH and BDOS 3/4 calls through the
selected auxiliary device. Drive the TCP client from the background
worker. Open one outbound raw TCP byte stream to the configured host and
port without Telnet negotiation. Preserve all eight bits at the BIOS boundary, including NUL, and
keep PIP's existing text processing above it. Console and monitor I/O
stay on their normal devices. Kermit uses the standard CP/M auxiliary
entry points and readiness conventions. Platform-specific transport
access belongs in the device driver.

- With `transport=tcp` and no live socket, PUNCH silently discards
  output. It neither waits nor queues bytes for reconnect. READER returns
  the existing Ctrl-Z EOF indication without waiting, and input status
  reports no ready byte. Connection diagnostics and drop counts are
  available on request in the monitor.
- Drop pending bytes when a connection is lost or replaced. Associate
  queue entries with a connection instance so a reconnect can never
  replay old traffic. An in-progress read or transfer must finish or
  return via its established EOF/failure path. Kermit must not report
  completion without its protocol acknowledgement. Test interrupted
  PIP receives against an existing destination and preserve the previous
  file on a link failure where the port can detect it.
- In TCP mode CTS and RTS are **virtual** handshake state. Deassert
  both while disconnected or connecting. With a live connection,
  assert CTS when the transmit queue can accept a byte, and RTS when
  receive capacity is available. Deassert the appropriate signal on
  backpressure and reassert it when capacity returns. TCP flow control
  limits the peer normally. A raw socket carries no modem-control
  messages and the virtual signals do not drive or repurpose GPIO pins.
- Keep CP/M BIOS and BDOS conventions for every backend. On a CP/M Plus
  interface, AUXIST indicates whether input is buffered and AUXOST
  indicates whether output can be accepted, using the standard status
  values. They are readiness calls, independent of the monitor's CTS/RTS
  display. The CP/M-M3 numbers 18 and 19 already have other meanings. Native ARM
  selects the Plus bank with `0x200` in the packed BIOS function word and
  keeps the standard AUXIST/AUXOST semantics within that bank. Keep existing ARM extensions for callers
  already using them. A custom extension must never replace the
  standard byte, status or clock calls for new devices.
  [Digital Research CP/M Plus System Guide](https://bitsavers.computerhistory.org/pdf/digitalResearch/cpm_plus/CPM_Plus_System_Guide_Jan83.pdf)

## Monitor configuration and persistence

Provide `NET STATUS`, `NET CONFIG`, `NET APPLY`, `NET SAVE` and
`NET DISCARD` in FEAT-02. Show the selected and effective interface,
link or association, IPv4 address, netmask, gateway, DNS, DHCP state
when applicable, NTP state and last success, and the last actionable
error. `NET CONFIG` edits staged settings. `NET APPLY` validates and
schedules them without waiting for connectivity. Reconfiguring an
active interface requires an idle CCP boundary or explicit abort of any
owning transfer. The monitor shows progress while the worker runs.

Extend `AUX STATUS`, `AUX UART`, `AUX OFF` and
`AUX TCP CONNECT <host> <port>`. `AUX STATUS` shows selected route,
endpoint, DNS/connect state, CTS/RTS, byte counts and last error.
`AUX TCP CONNECT` selects the target and schedules an outbound
connection. A failed connection leaves that selection offline and eligible
for retry. Reject route changes during an active PIP or Kermit transfer
unless it has first been aborted. `NET DISCARD` abandons staged edits.
`NET SAVE` writes the validated network and auxiliary settings to the
FAT boot volume. Stage and sync a replacement, preserve the previous
configuration for recovery, and report a read-only card or failed save.
Retain the existing drive mappings, console profile and unrelated
settings. Verify recovery after an interrupted save without assuming
power-loss-atomic FAT renames. [Resident monitor commands](monitor.md)

## Implementation gates

| Step | Acceptance evidence |
|---|---|
| FEAT-04.1 | Host parser, defaults, redaction and save/reopen tests. Boot offline with bad optional configuration and prove A: and the CCP still work. Compare time to the first prompt with networking off and with link, DHCP, DNS and TCP intentionally stalled. Network waits must add no boot dependency. |
| FEAT-04.2 | Static IPv4 and DHCP on Pi Ethernet. Exercise link loss, DNS success and failure, and monitor apply, save and cold-boot reload. Trace network progress during foreground I/O. Repeat independently on each supported Wi-Fi board with missing firmware, wrong credentials, disconnect and recovery. |
| FEAT-04.3 | Use a controlled NTP peer by address and via DNS. Check initial unset time, a known UTC timestamp, midnight/day change, malformed replies, lost sync, and get/set tests for standard BIOS and BDOS time paths. Verify monotonic deadlines survive a wall-clock adjustment. |
| FEAT-04.4 | Use a TCP peer to check outbound connect, disconnected drop and EOF, CTS/RTS transitions and queue saturation, byte transparency, disconnect mid-transfer and reconnect without replay. Run PIP in both directions and Kermit once its protocol port is available. Check that UART mode still passes and no console bytes enter the TCP stream. |
| FEAT-04.5 | Run deterministic host and QEMU peer tests where the relevant device can be exercised. Record modeled versus real hardware coverage separately. Complete Ethernet and supported Wi-Fi acceptance on spare Pi cards, with time to prompt, connection checks, and sanitized evidence in the release matrix. |


## Reproduce the Ethernet test

Run `make qemu-monitor` for offline startup, saved configuration, USB
media and resident monitor checks. Run `make qemu-network` to exercise
the Ethernet stack against the test's isolated peer. Use a QEMU build
with Circle's DWC2 bulk NAK fix on PATH. Stock QEMU 11.1.2 emits the
guest ARP request but did not deliver the peer's reply to Circle.
The test uses QEMU USB Ethernet and a socket pair. It does not contact
a physical network. [Circle QEMU notes](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/doc/qemu.txt) · [DWC2 fix](https://github.com/smuehlst/qemu/commit/62b39b2)
