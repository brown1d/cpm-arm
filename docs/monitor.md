# Resident monitor and USB media

Enter `MON` at the CP/M prompt on any mounted drive. `HELP` lists one
command per line, with examples for commands that take arguments.
`CONT` returns to the caller. `BOOT` flushes the mounted disks
and returns to a fresh CCP session. After a mount change, `CONT` also
resets BDOS disk state and returns to a fresh CCP.

While a native ARM or Thumb program is executing, use Ctrl+Alt+Pause on
a USB keyboard. The monitor captures the general registers, PC, CPSR
and VFP state at IRQ return. `REGS` shows the interrupted state and
`CONT` resumes it. `BOOT` abandons it. Requests during resident code
are deferred until execution reaches the transient area. The DDT
debugger retains control during a DDT session. Storage and network
changes require the CCP boundary. Use `BREAK OFF` or `BREAK ON` in the
monitor to disable or enable the keyboard chord.

BUG-02 tracks extending the enabled chord to the idle CCP prompt. The
expected flow is Ctrl+Alt+Pause to open `MON>`, then `CONT` to return to
the same CCP drive and user area when no operation requires a reset.
In the current build, type `MON` at the CCP.
[BUG-02](bugs.md#bug-02--monitor-break-chord-does-not-open-the-monitor)

`MEM 00400100 20` examines 0x20 bytes of the TPA. Both arguments are hex.
Each read is bounded to 256 bytes. `DISKS` lists active CP/M images.
`SYNC` reports whether the images flushed successfully.

## Attach a FAT32 USB stick

Use a FAT32 volume with an 8 MiB CP/M image, then insert the stick and
enter `MON`. Circle's volume names are `USB:`, `USB2:` and `USB3:`.

```text
MON> VOLUMES
MON> IMAGES USB:/
MON> ATTACH C: USB:/USER.DSK
MON> BOOT
A>C:
C>DIR
C>MON
MON> EJECT USB:
MON> BOOT
A>
```

Wait for `Safe to remove USB media` before removing the stick.
`SWAP B: SD:/DISKS/OTHER.DSK` can also replace an SD-backed optional
drive. `DETACH B:` removes an optional mapping. Only B: through D: can
be changed. Runtime mappings are session-only. A cold boot reads the
SD mappings from `CPM.INI`. An unexpected removal invalidates the
affected mapping. Reattaching requires an explicit monitor command
and a fresh CCP session.

## Network configuration

Use `NET STATUS`, `AUX STATUS` and `TIME` to inspect the network,
auxiliary route and wall clock. `NET CONFIG` lists the editing
commands. `NET SET <key> <value>` stages a field. `NET PASSWORD` reads
a hidden passphrase. `NET APPLY` applies settings in memory. If the
resident Ethernet stack needs a different addressing configuration,
save and cold-boot to restart it. `NET SAVE` updates `SD:/CPM.INI`
and retains `SD:/CPM.BAK` for recovery. `NET DISCARD` abandons edits
since the last apply.

`AUX TCP CONNECT <host> <port>` selects and schedules an outbound
connection. `AUX UART` requires the physical UART transfer profile.
`AUX OFF` takes the auxiliary route offline. The socket carries
standard CP/M READER/PUNCH traffic. Disconnected writes are discarded,
and the monitor reports the number of dropped bytes. Ethernet
activation, DNS, NTP and TCP retries run after local startup.

The release builds the Ethernet path. Wireless settings can be stored;
this build reports that the Wi-Fi backend is unavailable. The pinned
Circle archive has no WPA supplicant checkout or board-specific Wi-Fi
firmware. [Configuration keys and compatibility](network-plan.md)

## Native monitor call

The packed BDOS 50 block accepts BIOS extension `0x108`.
Operation 0 in P1 returns interface version 1. Operation 1 requests
a stop at the next eligible native IRQ return. P2 is zero for both
operations. A successful request returns zero. An unsupported or
unavailable request returns `0xFFFFFFFF`. A C application can use
`cpm_bios(0x108, 1, 0)`. Assembly can fill the same
[packed block](arm-abi.md) and call BDOS 50. The monitor control call
does not alter the standard CP/M device entry points.
