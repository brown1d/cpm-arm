# Native utilities

The local SD release and interactive QEMU use the native Digital Research ED, PIP and STAT ports, together with DUMP, COPY, DDT-ARM and SYNC. Run `make qemu-interactive` to try the default suite on a disposable card or `make release` to stage it for the Pi.

## Create a note and copy it

1. Enter `ED C:NOTE.TXT`. At the editor prompt, enter `I`, type a unique line, and press Enter. The default insert mode uppercases the text.
2. Press Ctrl-Z to return to the editor prompt, then enter `E` to save and exit.
3. Reopen the note with `ED C:NOTE.TXT`. Enter `#A` to load the file, `B` to move to the beginning, and `#T` to display it. Enter `E` to save and exit. ED handles the previous file as its backup.
4. Enter `PIP D:NOTE.TXT=C:NOTE.TXT` followed by `TYPE D:NOTE.TXT`. Use a fresh destination during this check. The original PIP can replace an existing destination.
5. Run `SYNC` and wait for `SYNC: media synced` before powering off.

[STAT, DUMP, COPY and DDT-ARM commands](#stat-dump-copy-and-ddt-arm)

## Phase 09 utility subsets

The small original ED and PIP subsets are available through `make phase09-apps` in `build/apps/phase09`. SYNC is shared.

### Phase 09 walkthrough


1. At `A>`, enter `ED C:NOTE.TXT` and press Enter.
2. At `*`, enter `I` and press Enter. Type a unique line and press Enter.
3. Press Ctrl-Z to return to the `*` prompt. Enter `E` to save and return to the CCP. ED reports `saved and synced`.
4. To reopen, enter `ED C:NOTE.TXT`, then `#A` to load the file and `#T` to display it. Enter `Q` to exit.
5. Enter `PIP D:NOTE.TXT=C:NOTE.TXT`, then `TYPE D:NOTE.TXT`. PIP reports `copied and synced`.
6. Enter `SYNC` to check that the mounted images have synced. Wait for `SYNC: media synced` before powering off.

## Supported commands

| Utility | Supported behavior |
|---|---|
| `ED [drive:]name[.type]` | Work on up to 32 KiB of plain ASCII text in the current user area. `#A` loads an existing file once. `I` appends text with backspace on the current line and Ctrl-Z to leave insert mode. `#T` displays the buffer. `E` saves and exits, and `Q` or Ctrl-C discards unsaved changes. Saved text uses CR/LF for entered lines and Ctrl-Z for end-of-file and record padding. |
| `PIP [drive:]dest[.type]=[drive:]source[.type]` | Copy a single file into a new destination in the current user area. Copies complete 128-byte records, including binary bytes and any final padding. A destination that already exists is an error. |
| `SYNC` | Flush every mounted CP/M image and report whether all flushes succeeded. |

ED and PIP accept explicit drives A–D and uppercase CP/M 8.3 names with letters, digits, hyphen, underscore or dollar sign. The default is the current drive. ED implements append and display through an in-memory buffer. PIP implements a single file-to-file copy. The wider Digital Research command sets include cursor movement, search and substitution in ED, and wildcards, concatenation, device transfers, attributes and options in PIP. Those commands are outside this subset.

Both utilities write a temporary `name.$$$` on the destination drive. A successful operation closes and syncs the file, renames it to the requested name, and syncs again. ED preserves an edited original as `name.BAK` and refuses to replace an existing backup. Full destinations report an error and the utility removes its temporary file. If a previous interrupted operation leaves a `.$$$` file, review that file before reusing its name. A write-protected image is detected before creating a temporary file.

## Compatibility and evidence

The phase 01 source audit located Digital Research's CP/M-8K-derived `ed.c` and `pip.c` in the pinned CP/M-M3 tree at `88d3425f9fca587e1741565b0a7aac04a0db22e8`. That tree contains the Cortex-M-specific application startup, runtime and historical data-size assumptions. The ARM utilities are original implementations of the command subset above. They use the published ARM base page and BDOS for all file operations. [Digital Research CP/M 2.2 Operating System Manual, July 1982](https://deramp.com/downloads/mfe_archive/040-Software/Digital%20Research/CPM2-2/Manuals/CPM_Operating_System_Manual_Jul82.pdf)

`make qemu-phase09-utilities` exercises these subsets on QEMU raspi3b and compares records with cpmtools. It verifies ED create, reopen and append with a backup; PIP text and multi-extent binary copies; successful sync and a separate cold boot; and full, nearly full and FAT-write-protected destinations. [Compatibility matrix](compatibility.md#compatibility-suite-and-acceptance-matrix)

## Digital Research ARM ports

Run `make dr-apps` with the pinned `vendor/cpm-m3.tgz` available locally. This builds ED, PIP and STAT in `build/dr-apps` from the CP/M-8K-derived Digital Research C sources carried by CP/M-M3. The original tree includes a Cortex-M build. These ports compile for the Pi 3's AArch32 environment and use the same ARM base page, loader and BDOS as the other native programs. The build also includes the native utilities listed below.

The application shim supplies legacy context save/restore, a bounded allocator, and the BDOS entry through the base page. PIP's build overlay bounds its 16-bit transfer buffers using the TPA's available space. The shim checks mounted-drive write protection before mutations and flushes the images before warm boot. Original source files and notices stay in the local archive.

Run `make qemu-interactive` to use the ports under their original command names on a disposable image. `make qemu-dr-interactive` is an alias. ED supports its original command mode, including `I`, Ctrl-Z, `H`, `#A`, `B`, `#T` and `E`. PIP uses the original destination-first syntax and options.

### ED append, type and print

An ED session starts with an empty edit buffer. `A` loads the next line of the disk file, `nA` loads the next `n` lines, `#A` reads through EOF or until the buffer fills, and `0A` reads until the buffer is at least half full or reaches EOF. To add new text to a file that fits in the buffer, enter `#A`, `-B`, then `i`. Enter the new lines and press Ctrl-Z followed by `E` to save. If the buffer fills while reading a large file, use `W` to write out buffered lines and make room before appending more.

`T` displays the current line from the character pointer, `nT` displays `n` lines starting there, `-nT` displays preceding text up to the pointer, and `0T` displays the part of the current line before it. `T` leaves the pointer in place. Press a key to stop a long display. `B#T` shows the entire buffered text from the beginning.

`0P` displays up to 23 lines from the current pointer without moving it. `P` moves forward one page and displays it, and `-P` moves backward one page and displays it. Use a count to page more than once. The page length and move-then-display behavior follow the bundled Digital Research editor. [CP/M 2.2 manual, Chapter 2, §§2.1.2, 2.1.5 and 2.3](https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/ch2.htm)

For a fresh Pi card, use the SD directory and installation instructions from `make release`. To build a separate A: image, run `make dr-disk` and copy `build/dr-apps/DRSYS.DSK` to a spare card's `DISKS` directory. Point A: in `CPM.INI` to `/DISKS/DRSYS.DSK`. Keep the Digital Research builds for private local use.

Run `make qemu-utilities` for the default suite checks. They exercise ED append, type, paging, save-and-restart and backup, as well as PIP text and multi-extent binary copies and its lowercase option. They also test a full or write-protected destination, cleanup and persistence. The ED command transcript is `build/ed-cpm22-uart.log`. Physical Pi execution and historical reference OS runs remain pending.

### STAT, DUMP, COPY and DDT-ARM

DUMP, COPY and DDT-ARM are original CP/M-ARM utilities. The pinned CP/M-M3 archive supplies STAT and its companion sort routine.

| Command | Behavior |
|---|---|
| `STAT`, `STAT C:`, `STAT README.TXT` | Original Digital Research status and allocation utility. It displays logged drives, their free space and the file allocation details. Mounted FAT write protection is included in the read-only status. |
| `DUMP [A:]FILE.BIN` | Prints the file's 128-byte logical records as hex and ASCII in rows of 16 bytes. Display includes the final record's padding. A key stops the display. |
| `COPY D:=C:` | Whole-image copy with the destination first. It accepts distinct drives and allows mounted destinations B: through E:. Type the exact prompted phrase, such as `OVERWRITE D:`, to replace the destination. Use a disposable destination. COPY verifies write access before copying and reports sync status when finished. An I/O failure can leave a partial copy. |
| `DDT HELLO.ARM` | Opens the native ARM image monitor. `E FILE.ARM` loads an image, `D [start[,end]]` displays bytes at hexadecimal load addresses, `S address byte` changes a payload byte in the private buffer, `X` shows the entry and state, and `Q` exits. It accepts version 1 ARM and Thumb images up to 128 KiB. Edits stay in memory. Execution, live registers, breakpoints and single-stepping are outside this subset. |

The original CP/M-68K manuals describe DUMP, whole-disk COPY and DDT for 68000 programs. The ARM builds use the formats and storage drivers of this port. [CP/M-68K Programmer's Guide, chapters 7–8](https://www.bitsavers.org/pdf/digitalResearch/cpm-68k/CPM-68K_Programmers_Guide_Jun83.pdf) · [CP/M-68K User's Guide, COPY](https://bitsavers.trailing-edge.com/pdf/digitalResearch/cpm-68k/CPM-68K_Users_Guide_Jun83.pdf#page=49)

## PIP over UART

With the power off, attach the same 3.3 V TTL serial adapter as for the
serial console. On a working copy of the SD card add `uart=transfer`
under `[console]` in `CPM.INI`. If a console section already exists,
add the setting there. Boot with HDMI and a USB keyboard. Keep the host
serial terminal at 115200 baud, 8N1, with local echo and flow control off.

```text
A>PIP C:IN.TXT=RDR:
A>PIP PUN:=C:IN.TXT
```

After launching the first command, send plain ASCII text over UART, using
CR/LF for line endings and a Ctrl-Z byte to end input. Pace the host
sender to allow time for SD writes. The second command sends the text
back through the UART. Use `AXI:` and `AXO:` for the same devices with
the original M3 names. PIP's reader strips bit 7 and treats Ctrl-Z as text
EOF. Run `SYNC` before powering off. Remove `uart=transfer` or change it
to `uart=console` to restore the UART console.

Use `make qemu-aux` to exercise both pairs of PIP names. The test drives
the CCP by USB, checks the UART bytes and extracts the written CP/M
records on the host.
