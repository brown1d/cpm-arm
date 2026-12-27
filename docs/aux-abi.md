# CP/M auxiliary port

The Pi PL011 is the serial console by default. In the transfer profile it
becomes the auxiliary device. Console input and output go through USB and
HDMI. The Pi port uses 115200 baud, 8N1, without software flow control.
[Configure PIP and the host serial port](utilities.md#pip-over-uart)

Historical BDOS 3 and 4 call BIOS READER (7) and PUNCH (6). READER blocks
until a byte arrives and returns Ctrl-Z if the auxiliary port is unavailable
or the driver reports a read error. PUNCH sends one byte. These historical
calls have no separate status channel. IOBYTE is retained for ABI
compatibility. The auxiliary route is selected by configuration.

A native application can also use direct BIOS `0x107` via BDOS 50.
All results are 32-bit. The following operations form the initial ABI.

| P1 | P2 | Result |
|---|---|---|
| 0, INFO | 0 | 0 for unavailable, 1 for PL011, 2 for connected TCP |
| 1, POLL | 0 | A raw byte from 0 to 255, or `0x100` when no byte is available |
| 2, WRITE | Byte from 0 to 255 | 0 on success |

Invalid calls and driver errors return `0xFFFFFFFF`. PIP applies its
historical text conventions after reading from the driver. Use the raw
operations for protocol bytes with bit 7 set or embedded Ctrl-Z.
[ABI constants](../cpm/aux_abi.h)

The planned TCP route preserves the standard BIOS and BDOS auxiliary calls and places routing and diagnostics in the monitor. [Network and transport specification](network-plan.md#readerpunch-over-tcp)

For readiness, the packed BIOS block can select the CP/M Plus
compatibility bank with `0x200` in its function word. Functions 18
and 19 in that bank are AUXIST and AUXOST. Both accept zero parameters
and report `0xFF` for ready or zero for idle. This leaves the native
CP/M-M3 functions at 18 and 19 intact. Standard READER/PUNCH and BDOS
3/4 use the selected route.
