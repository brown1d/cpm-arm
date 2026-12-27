# HDMI terminal and USB keyboard

CP/M-ARM starts in VT102 mode with an 80-column by 25-row logical screen. At the CP/M prompt, run `TERM` to see the active mode and dimensions. Use `TERM VT102`, `TERM VT52`, `TERM VT320` or `TERM ADM3A` to select a personality. `ADM-3A` is an alias. A mode selection clears the local screen, resets cursor, parser, attributes, margins and keyboard protocol state, and discards buffered local input and replies. The grid size is retained. The selection lasts until reboot or another `TERM` command.

## Screen color

Run `TERM COLOR WHITE`, `TERM COLOR AMBER` or `TERM COLOR GREEN` to
recolor the HDMI display. All three use a black background. `TERM COLOR`
reports the current color and `TERM` includes it below the mode and size.
Recoloring redraws the existing screen immediately. The grid, cursor,
attributes and input state are preserved. Color changes last until
reboot or another color selection.

## Boot configuration

Add this section to `CPM.INI` on the FAT32 volume. Keep the existing drive paths.

```ini
[console]
terminal=VT102
columns=80
rows=25
color=WHITE
```

The section may precede or follow `[drives]`. Missing values use the defaults shown. Mode names, color names and keys are case-insensitive. Columns range from 40 to 132 and rows from 12 to 40. Invalid or repeated settings use the default for that setting and log a diagnostic over UART. Unknown console entries are reported and ignored. A drive-only configuration uses the default terminal.

The renderer centers the grid in the HDMI framebuffer using Circle's 8×16 bitmap font with line spacing. It enlarges cells when space permits and reduces cell metrics to fit smaller framebuffers. Each cell needs at least 6×9 physical pixels. If a requested grid is too large, HDMI uses the complete 80×25 default geometry with the requested personality and reports the fallback on UART. If even 80×25 cannot fit, the terminal remains available on serial. DEC column-mode commands cannot resize the configured grid. Direct VT52 and ADM-3A addresses above the original hardware's coordinate range use extended byte values on larger grids.

## Console ownership

CP/M output is mirrored byte-for-byte to UART. A serial terminal or terminal emulator interprets those bytes using its own configuration, including text colors. `TERM` controls the local display and USB keyboard protocol. The Pi selects reply ownership by the most recent physical input device read. UART owns replies at boot and on keyboard removal. When a local USB keystroke selects the local terminal, its DA and DSR replies enter a separate input queue. They are never sent out over UART or echoed by BDOS 1. The BDOS break check reads physical input only. Buffered line input discards terminal replies. Read replies using direct BIOS console input, BDOS 6, or BDOS 1.

The USB keyboard uses Circle's configured layout for ordinary typing, including US/UK QWERTY and FR AZERTY. The existing `keymap=` boot option still applies. Layout-independent cursor, function and keypad keys follow the selected protocol. The protocol's keypad mode determines numeric or application behavior. Ctrl-C remains a physical CCP break. Terminal BEL produces a brief visual flash on HDMI. An attached serial terminal can provide its own bell.

## Supported protocol subset

| Operation | VT102 | VT52 | VT320 | ADM-3A |
|---|---|---|---|---|
| Basic controls | CR, LF, BS, HT, BEL, CAN, SUB | CR, LF, BS, HT, BEL, CAN, SUB | VT102 controls plus supported 8-bit C1 equivalents | CR, LF/down, BS/left, up/right, home and clear. HT is a CP/M-ARM extension. |
| Cursor | CSI A/B/C/D, H/f, DEC save and restore | ESC A/B/C/D/H, ESC Y followed by row and column plus 32 | VT102 operations | Ctrl-K up, Ctrl-J down/scroll, Ctrl-H left, Ctrl-L right, Ctrl-^ home, ESC = followed by row and column plus 32 |
| Erase, edit and scroll | CSI J/K, L/M, @/P and DECSTBM. IND, RI, NEL, tab stops, origin and insert mode. | ESC J/K and ESC I reverse index. Holding at the right margin follows VT52. | VT102 operations plus CSI X erase characters | Ctrl-Z clears the screen. The model wraps at the right edge and scrolls at the bottom. |
| Attributes and character sets | SGR bold, underline, blink and reverse. US/UK and DEC Special Graphics in G0/G1, with SI/SO. | ESC F/G switches between VT52 graphics and ASCII | VT102 attributes, hidden text, cursor visibility and supplemental Latin-1 rendering | Plain ASCII |
| Wrap and reset | Auto-wrap on at boot, DECAWM, RIS and DEC screen inversion | No auto-wrap. Select the personality again to reset it. | Auto-wrap on at boot, DECAWM, RIS and DEC screen inversion | Select the personality again to clear and reset it. |
| Identification and status | CSI c or ESC Z replies `CSI ?6c`. CSI 5n and 6n return status and cursor position. | ESC Z replies ESC / K | CSI c or ESC Z replies `CSI ?63;14c`. VT102 status and position reports. Replies begin in 7-bit form. ESC SP F/G selects 7-bit or 8-bit replies and key sequences. The level 62/63 form of DECSCL can also select the wire encoding. | No configured answerback or status reply |
| Cursor and keypad input | Normal CSI and application SS3 cursors. PF1–PF4 and numeric/application keypad. | ESC A/B/C/D cursors, ESC P–S PF keys, and numeric/alternate keypad. | VT102 cursor and keypad operations with 7-bit or 8-bit prefixes. PC Home/End select Find/Select, and the editing keys and F6–F12 send DEC function sequences. | Ctrl-K/J/H/L cursors, Ctrl-^ Home, rubout Delete and numeric keypad. CP/M normalizes rubout to backspace. |

VT102 and VT320 support entering VT52 compatibility with DECANM and leaving it with ESC <. In that submode ESC Z identifies the DEC ANSI terminal as ESC / Z. A directly selected VT52 stays in its own personality until TERM changes it.

The model uses single-width, single-height cells. It omits remote width changes, double-size lines, printer control, keyboard LEDs or lock control from host escape sequences, downloadable character sets, programmable keys, application-controlled SGR colors, sixel and other graphics protocols. G2/G3 switching, extended reports and selective erasure are outside the subset. Several uncommon historical symbols render as approximations. Unsupported control strings are discarded, with bounded recovery for an unterminated string. Terminal reply buffering is bounded at 64 bytes and drops whole replies if the queue fills.

### Reference manuals

- VT102 control functions, keyboard modes and VT52 compatibility. [DEC VT102 User Guide, Appendix C](https://oldmanprogrammer.net/webapps/vt100/doc/vt102-ug/appendixc.html)
- VT52 graphics, direct address and identity. [DECscope User's Manual](https://bitsavers.org/pdf/dec/terminal/vt52/EK-VT5X-OP-001_DECscope_Users_Manual_Mar77.pdf)
- VT320 terminal settings and VT300 control encoding. [DEC VT320 operator guide](https://bitsavers.trailing-edge.com/pdf/dec/terminal/vt320/) · [DEC VT300 text programming reference](https://vt100.net/dec/ek-vt3xx-tp-002.pdf)
- ADM-3A cursor addressing, keyboard controls and clear. [Lear Siegler ADM-3A Operator's Manual](https://deramp.com/downloads/mfe_archive/030-Terminals/LearSiegler/ADM-3A/Lear%20Siegler%20ADM3A%20operators%20manual.pdf)

## BDOS 50 extension

Use the existing packed direct BIOS block. All return values are 32-bit. The historical BIOS calls occupy the low numbers, with local drive status at 24. The ARM terminal extensions use `0x100` through `0x106` and `0x109`. The constants and attributes are in [terminal_abi.h](../cpm/terminal_abi.h).

| BIOS call | P1 | P2 | Result |
|---|---|---|---|
| `0x100` INFO | 0 | 0 | Bytes from high to low are ABI version 1, mode ID, columns and rows. Zero indicates that the service is absent. |
| `0x101` SET | ABI version 1 | Mode 1 (VT102), 2 (VT52), 3 (VT320), or 4 (ADM3A) | Zero on success. |
| `0x102` CELL | Zero-based row | Zero-based column | Unicode glyph in bits 0–15 and attributes in bits 16–23. Reports the model before cursor overlay. |
| `0x103` CURSOR | 0 | 0 | Zero-based column in bits 0–7 and row in bits 8–15. Bit 16 indicates cursor visibility. |
| `0x104` RAW | Raw version 1 | 1 to acquire or 0 to release | Zero on success. |
| `0x105` POLL | 0 | 0 | Raw physical input byte or `0xFFFFFFFF` when no byte is available. Requires RAW. |
| `0x106` CLOCK | 0 | 0 | Free-running microsecond clock, wrapping at 32 bits. Compute elapsed time with unsigned subtraction. |
| `0x109` COLOR | Color version 1 | 0 to query, 1 WHITE, 2 AMBER, or 3 GREEN | Active color ID. Setting the color invalidates the framebuffer grid without resetting terminal state. |

Invalid requests return `0xFFFFFFFF`. The service accepts no pointers. `TERMTEST` exercises the model via the normal BIOS console services and the inspection and color interfaces.

A transient that acquires RAW reads with POLL and writes with BIOS CONOUT.
BDOS skips its physical break and lookahead checks while the lease is active,
so file I/O cannot consume the editor's queued Ctrl-C. Acquire and release
clear pending console lookahead and local terminal replies. Release before
returning to the CCP. BIOS cold and warm boot also release the lease.

## Reproduce the tests

Run `make test-terminal qemu-terminal`. The host suite compares full grids, cursor, attributes, dirty redraw state, replies and key strings. The QEMU suite runs the native probe in all four modes, tests serial fallback and reply ownership, exercises real emulated USB cursor and keypad reports, and compares the expected inverse cell and adjacent blank cell in `build/terminal-demo.ppm`. The UART captures are `build/terminal-*-uart.log`.

For physical verification, use a spare card and boot with 80×25 and 80×24. In each mode run `TERMTEST LOCAL` over the USB keyboard, then press Up and keypad 1 when prompted. Check HDMI readability, replug the keyboard, repeat using UART with `TERMTEST`, and use a full-screen CP/M application configured for the chosen protocol. Physical Pi acceptance remains pending.

### Framebuffer channel order

The Pi's legacy framebuffer boot hint takes priority over the mailbox
pixel-order response. If amber still appears blue on a particular
display, append `fborder=bgr` to the existing line in the SD card's
`cmdline.txt`, reboot, and run `TERM COLOR AMBER`. The corresponding
red-first override is `fborder=rgb`. This setting affects HDMI only.
[Mailbox pixel order](https://github.com/raspberrypi/firmware/wiki/Mailbox-property-interface#get-pixel-order) · [Raspberry Pi legacy framebuffer driver](https://github.com/raspberrypi/linux/blob/rpi-6.6.y/drivers/video/fbdev/bcm2708_fb.c)
