# Release compatibility results

Release build `p10-938fcbaf0811` was exercised with QEMU 11.1.2 on macOS and checked with upstream cpmtools 2.23. The QEMU target is Pi 3 Model B (`raspi3b`), with an AArch32 kernel and UART. QEMU loads the kernel directly and bypasses the Pi firmware. CP/M-80 refers to Digital Research 2.2 and CP/M-68K to Digital Research 1.x. Phase 07 had a separately reported Pi boot.

| Check | Host or QEMU result | Pi 3B/3B+ release | CP/M-80 2.2 | CP/M-68K 1.x |
|---|---|---|---|---|
| Raw CP/M image interchange | Pass on macOS and Debian 13 ARM64 with upstream cpmtools 2.23. Debian's packaged cpmtools 2.23-7 listing failed in the earlier test. | Unrun | Unrun | Unrun |
| BIOS 2–4 and 8–16 console, drive and record services | Pass for exercised calls in host dispatch and QEMU probes, including invalid drive and bounds handling | Unrun | Unrun | Unrun |
| BIOS 21 sync and 24 write protection | Pass in QEMU via SYNC, cold boot and the write-protected image test | Unrun | Function 24 is ARM-specific | Function 24 is ARM-specific |
| BDOS 0, 2, 9, 11, 12 and 14 | Pass for warm boot, console output/status, version and drive selection | Unrun | Unrun | Unrun |
| BDOS 15–17, 19–23, 25–26, 32 and 35 | Pass for exercised open/close, directory search, cleanup, sequential transfer, create/rename, current drive, DMA, user area and file size | Unrun | Unrun | Unrun |
| BDOS 18, 33, 34 and 36 | Full standalone search-next and random I/O acceptance unrun. CCP listings and sequential reads across extents passed. | Unrun | Unrun | Unrun |
| BDOS 50 | Pass for CONOUT from BIOSTEST and the packed BIOS dispatcher | Unrun | Unsupported | Unrun |
| CCP DIR, TYPE, drive changes and warm boot | Pass, including missing file, unknown command, user areas and an altered fixture | Unrun | Unrun | Unrun |
| ARM executable and base-page ABI | Pass for A32 and Thumb entry, instruction-state and alignment validation, command tail, default FCBs and DMA, and malformed ARM and COM rejection | Unrun | Unsupported | Unsupported |
| HELLO, BIOSTEST and ABI assembly | Pass on the staged release through the actual CCP and BDOS. [Reference sources and procedures](compatibility.md#cross-architecture-assembly-tests) | Unrun | Unrun | Unrun |
| Digital Research ED and PIP | Pass for ED append, type and print against the CP/M 2.2 manual, and for create, reopen, backup, cross-drive copy and full and read-only errors, with independent record comparisons | Unrun | Unrun | Unrun |
| STAT, DUMP, COPY and DDT-ARM | Pass for the packaged status, hex display, COPY confirmation and ARM image inspection commands. The default utility suite separately checks full-disk cloning, write protection and image-buffer edits. | Unrun | Unrun | Unrun |
| ASARM, LOARM and ARARM | Pass on QEMU with GNU Arm cross-format checks. The staged kit assembles, archives, links and runs the demo. The demo runs again after a cold boot. [Commands and evidence locations](native-tools.md) | Unrun | Unsupported | Unsupported |
| SIZEARM, RELOC and resident DDT-ARM | QEMU passes GNU size comparison, two load addresses, malformed input rejection, ARM and Thumb entry and software stops, and native target return across BDOS | Unrun | Unsupported | Unsupported |
| CLIB and native TinyCC | QEMU passes native compile/link/run, GNU/native object and archive exchange, native runtime C rebuild, file-record checks and cold boot. macOS, native Linux and Linux container GNU sample images are byte-identical. | Unrun | Unsupported | Unsupported |
| FEAT-01 HDMI terminal | Host and QEMU pass screen cells, attributes, editing, reply ownership, USB cursor/keypad input, geometry fallback and a framebuffer pixel comparison. [Terminal commands](terminal.md) | Unrun | Unsupported | Unsupported |
| ADDON-01 Games disk | QEMU passed native Frotz play for both licensed story builds, Quetzal save and cold restore, full and read-only E:, invalid data and 80×25, 80×24 and 40×20 status layouts. cpmtools independently checked the disk records. [Games commands and evidence](games.md) | Unrun | Unsupported | Unsupported |
| ADDON-01 private Hitchhiker’s import | Host import and rejection cases checked with an original diagnostic fixture. The actual commercial story was unavailable for a play test. [Private import](games.md#the-hitchhikers-guide-to-the-galaxy) | Unrun | Unrun | Unrun |
| ADDON-02 MicroEMACS 3.6 | Build `p10-c9bc40d866f0` passed native loading from B:, editing C: via UART and USB, all four terminal personalities, HDMI framebuffer comparison, full and read-only media, backup collision and independent extraction after cold boot. [Editor commands and settings](microemacs.md) | Unrun | Unsupported | Unsupported |
| UART READER and PUNCH | QEMU PIP transfer over PL011 with AUX aliases, USB control and independent CP/M record comparison. Default serial profile refuses PIP AUX transfers. | Unrun | Unrun | Unrun |
| ADDON-02C BASIC | QEMU passes direct mode, numbered programs, sequential files, Ctrl-C, protected and full disk errors, and ASCII program persistence. | Unrun | BASIC-80 reference unrun | Unsupported |
| FEAT-02 Resident monitor | QEMU passes CCP entry, bounds checks, ARM and Thumb IRQ pause/continue, and abort to CCP | Unrun | Unsupported | Unsupported |
| FEAT-03 USB/SD image mapping | QEMU passes optional SD swap, FAT32 USB attach, file access, and safe eject | Unrun | Unsupported | Unsupported |
| FEAT-04 Network, CP/M Plus clock and AUX TCP | Host and QEMU pass offline operation and CP/M TIME/BDOS conversion. QEMU with Circle's DWC2 fix passes static IPv4, DHCP, DNS, NTP and raw auxiliary TCP I/O. | Unrun | Unsupported | Unrun |
| Confirmed sync and cold-boot persistence | Pass for QEMU serial boot and a second QEMU process using the same writable card image | Unrun | Unrun | Unrun |
| Physical firmware, HDMI and USB keyboard, then serial-only cold boot | Unrun in a physical environment. QEMU uses UART and its own boot stub. | Unrun | Unrun | Unrun |

QEMU evidence includes the packaged build ID and kernel and disk image hashes in `build/release-evidence/<kit>/result.json`. The serial captures are `uart.log` and `cold-uart.log` in the same directory. Run `make qemu-release` after staging to reproduce the test. Run `make -j6 test qemu qemu-storage qemu-ccp qemu-native qemu-utilities qemu-toolchain check-disks` for the broader phase regressions, including rejection cases. See [phase evidence](compatibility.md) for per-test transcripts and reference procedures.
