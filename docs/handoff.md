# Local handoff after phase 18

The user wants to develop a self-booting CP/M system for Raspberry Pi 3B/3B+ in local Codex on a Mac. The long-term goal is a direct A> prompt, native ARM programs and CP/M-80 compatibility. Use QEMU throughout. GitHub was considered and then dropped in favor of local Git. No remote or credentials are needed.

## What exists

Commit d161ede is the original phases 01 and 02 bootstrap. The subsequent compiler update pins both C and C++ to 16.2.0. See docs/plan.md for the original ten tasks and docs/progress.md for the source audit, upstream pins and verification. The reference log for 0.2 is prebuilt/uart.log. The kernel now starts the CP/M-M3 BDOS and CCP from the pinned source archive when drive A is available. The echo loop remains as a diagnostic fallback when the BIOS cannot start CP/M. The resident CCP runs checked AArch32 transients from CP/M disks. Commit da9c760 records basic Pi 3 boot and CCP TYPE and USER during phase 07.

Circle initializes the Pi 3 in 32-bit mode. Register CDeviceNameService before initializing the PL011 serial port or startup can halt before the first message. UART0 on GPIO14/15 uses 115200 8N1. QEMU uses qemu-system-aarch64 with raspi3b and tests/entry.S to park secondary cores and enter AArch32 at 0x8000. This runs the same staged kernel as the Pi. QEMU bypasses the Pi firmware boot and can attach FAT32 SD images to exercise the kernel's own storage path. The working reference reports 1024 MiB total and 960 MiB ARM. Full physical cold-boot and I/O acceptance remains pending.

## Run and continue

The user first reported a rainbow splash stall and later reported a keyboard layout mismatch. The build now defaults to US QWERTY and stages `cmdline.txt` for the FAT32 root. Use `keymap=US`, `keymap=FR` or `keymap=UK` in that file and reboot. Rebuild after cleaning the ARM objects when upgrading from the previous target profile. The keyboard setting and native programs still need physical Pi checks. If the splash stall recurs, the separate minimal Circle probe in `build/pi-boot-probe` loads `kernel7.img` at `0x8000` with firmware UART logging enabled.

1. Confirm the checkout, Git status and project instructions. On Apple Silicon use `make clean` when upgrading, then `make doctor` and `make -j6 test qemu`. The Makefile now selects Apple Clang and Homebrew GNU objcopy for the AArch64 stub. The kernel still uses GCC and G++ 16.2.0, and the original 0.2 rebuild notes are in docs/progress.md.
2. Use `make qemu-interactive` for manual UART input. The portable interface is in bios/console.h. The Pi adapter provides USB keyboard input and mirrors output to UART and HDMI. Circle uses the BCM system timer on hardware and QEMU. The build applies checksum-verified patches to the extracted Circle source for key repeat and USB disconnect handling.
3. Run `make disks` and `make check-disks` for the generated fixtures and host checks. `tools/disks.py` defines the geometry and generates the native M3 DPB initializer, cpmtools diskdefs and four images under `build/disks`. The card paths are `/CPM.INI` and `/DISKS/*.DSK`. The INI has a `[drives]` section and absolute FAT paths. See docs/compatibility.md for compatibility evidence and the remaining reference-system tests.
4. Phase 05 added the shared record API in bios/record_disk.h. Host files and the Circle/FatFs adapter share bounds, size and drive-map logic. Circle uses the Pi 3 EMMC controller via `NO_SDHOST` for the normal kernel and the QEMU SD path. Start a clean build when moving from phase 04. Run `make qemu-storage` with mtools to verify the same kernel's storage fingerprints against the host. Physical storage and console checks remain pending.
5. Phase 06 added CP/M-M3's `bios_*` entry points, the packed `glue_callbios` dispatcher and the generated per-drive DPH/DPB wiring. Circle owns startup and exception vectors. The TPA is `[0x00400000, 0x01400000)`, below Circle's relocated stack and heap reservations. The host test and the separate QEMU BIOS probe read all four fixture markers and verified that only A's scratch record changed.
6. Phase 07 binds the original BDOS and CCP through cpm/session.c. Run `make qemu-ccp` for original and altered fixture transcripts or `make qemu-interactive` for a disposable SD card and interactive CCP. The numbered BIOS and file services are documented in docs/compatibility.md. The local build requires `vendor/cpm-m3.tgz` and preserves upstream sources and notices.
7. Phase 08 adds the checked .ARM loader in cpm/native.c, the native stack switch in platform/pi3/native_entry.S and the executable TPA mapping in the Circle page table. The [ARM ABI](arm-abi.md) covers the versioned M3-derived header, entry, BDOS, tail and FCBs. Run `make qemu-native` or try `HELLO DAVID` in `make qemu-interactive`. Use the README card instructions to run HELLO on the Pi.
8. Phase 09 adds native ED, PIP and SYNC command subsets. `make apps` builds the binaries and `make qemu-interactive` stages them on disposable drive A. Use `make qemu-utilities` to exercise editing, copying, sync, cold boot and destination failures. BIOS function 24 reports mounted-drive write protection without changing the selected drive. See [commands and SD instructions](utilities.md).
9. Phase 10 stages the private local SD kit with `make release`. The verified kit is `build/releases/cpm-arm-local-p10-938fcbaf0811-eea9625fb8f8`. `make verify` reads the latest kit or accepts `RELEASE_DIR`. `make release-source` stages the separate source distribution. QEMU runs the staged kernel and images via `make qemu-release`, recording separate startup and cold-start transcripts plus hashes under `build/release-evidence`. The kit contains the compatibility matrix and installation instructions.
10. Finish the phase 10 physical check on a confirmed spare card. The mounted `PI` volume already contained a CP/M installation and four images, and no Pi UART device was available. The volume was left untouched. Stage the kit's `SD` contents on the spare, record HDMI/USB and serial-only cold boots, and confirm note persistence after power-off. Then update the release matrix. Historical CP/M-80 and CP/M-68K comparisons are still unrun.
11. Digital Research ED, PIP and STAT and the native DUMP, COPY and DDT-ARM utilities are now the default in `make apps`, `make release` and `make qemu-interactive`. Run `make qemu-utilities` for their regressions or `make qemu-release` for the staged package. Include the [ED append, type and print check](utilities.md#ed-append-type-and-print) in the next physical Pi run. Use `make phase09-apps` and `make qemu-phase09-utilities` for the earlier subsets.
12. Phases 11–13 deliver ASARM, LOARM and ARARM. Run `make qemu-toolchain` for the native toolchain and GNU Arm format tests. The default local kit and interactive image include the [CCP demonstration](native-tools.md). Use `make qemu-release` to verify that a demo built on the kit still runs after a cold boot. The [native development tools roadmap](native-tools-plan.md) records the acceptance criteria. Exercise the tools on a physical Pi when a spare card is available.

## Native development tools

Phases 14–18 ship SIZEARM, RELOC, resident DDT execution, CLIB and TinyCC. Run `make qemu-devtools qemu-sdk` for runtime, debugger and cross-toolchain checks. The SDK includes the same `CRT0.O` and `CLIB.A` as the CP/M disk. GCC on macOS and Linux, and GCC in the pinned container, generated identical sample images. The native suite recompiled the runtime C modules and rebuilt the archive with ARARM using the shared low-level helper object. See the [tool guide](development.md) and [SDK reference](../sdk/README.md). Next checks are physical Pi acceptance and a second-generation TinyCC bootstrap. Rebuilding the helper assembly on target is also pending.

The rebuilt `CLIB.A` includes binary64 parsing, the expanded string API,
stdio error handling, bounded formatting, `cpm_heap_used()` and
startup checks for the base page and BDOS entry. Disk and console
calls now check startup readiness, and storage errors retain their
distinct meanings at the stdio boundary. Use `make qemu-sdk` with
the shipped archive and a second archive rebuilt on the CCP with
TinyCC. The SDK has C locale interfaces, standard error diagnostics,
floating formatted output and console, file and string scanning.
The parity probe can use a glibc transcript for comparison. On Pi,
use applications relinked against the rebuilt `CLIB.A` and repeat the
console scan, startup, BASIC and MicroEMACS save checks. For console
`scanf`, verify echo and Backspace before pressing Enter.

## Keyboard regression

BUG-01 is closed at the user's request after they reported that the symptom appears resolved with FEAT-01. Run `make test-keyboard qemu-keyboard` for repeat and release coverage. The hardware reproduction procedure remains in the [bug register](bugs.md).

BUG-02 remains open. The user reports that Ctrl+Alt+Pause works in BASIC with `BREAK ON` but leaves the idle CCP at its prompt. Extend the shortcut to the CCP and verify that `CONT` preserves the drive and user area. In the current build, type `MON` at the CCP. [BUG-02](bugs.md#bug-02--monitor-break-chord-does-not-open-the-monitor)

BUG-03 tracks intermittent monitor entry. Compare repeated `MON` commands at the CCP with repeated break requests from a running native program to identify the affected path. [BUG-03](bugs.md#bug-03--intermittent-monitor-entry)

BUG-04 tracks `IMAGES` and `MEM` falling through to the unknown-command message. The bare forms need usage messages. Check the documented forms with arguments on the affected build. [BUG-04](bugs.md#bug-04--images-and-mem-are-reported-as-unknown)

BUG-05 reformats `HELP` and `NET CONFIG` as one command per line, with examples for commands that take arguments. The monitor regression checks that the examples fit a 40-column display. [BUG-05](bugs.md#bug-05--monitor-command-list-is-hard-to-read)

BUG-07 tracks native BASIC failing to open the mixed-case `hello.BAS`
that MBASIC reopens. QEMU confirmed the mixed-case lookup and missing
default extension with an ASCII fixture. Next, reproduce with the
reported MBASIC edition and capture the file in ASCII and tokenized
formats before changing filename lookup.
[BUG-07](bugs.md#bug-07--native-basic-cannot-load-a-mixed-case-mbasic-filename)

BUG-08 tracks the reported WordStar right-margin breaks. Use the paced
`MACHINES.TXT` procedure at 80×24 on the affected Pi, recording the first
differing HDMI viewport and UART stream. The QEMU viewports matched
reference CP/M 2.2 in both editing modes. Use Ctrl+E and Ctrl+X for movement since the
installed WordStar keyboard mapping handles the arrows the same way on
both systems.
[BUG-08](bugs.md#bug-08--wordstar-lines-appear-split-at-the-right-margin-while-scrolling)

BUG-09 tracks MicroEMACS reporting a CP/M error when overwriting a file.
Capture the exact message on the affected disk and check for an existing
same-stem `.BAK` before choosing the correction.
[BUG-09](bugs.md#bug-09--microemacs-reports-a-cpm-error-when-overwriting-a-file)

## Feature track

FEAT-01 ships the configurable HDMI terminal and TERM. Run `make test-terminal qemu-terminal` for modeled-screen, USB, UART and framebuffer checks. Keep mode and geometry independent, and use the [terminal guide](terminal.md) for the pending Pi acceptance. FEAT-02 provides `MON`, Ctrl+Alt+Pause, and the native monitor control call. FEAT-03 adds runtime USB FAT32 and SD image mappings. FEAT-04 builds the background Ethernet stack, CP/M wall clock and AUX TCP route. The user confirmed DHCP, NTP, PIP-to-PUNCH transfer to Netcat, saving updated settings to SD, and retaining those settings across a cold boot on hardware. The next hardware checks are TCP READER and USB media handling. Addressing changes to an active Ethernet stack apply after a saved configuration and cold boot. WLAN firmware and supplicant integration remain pending. [Hardware report](progress.md#feat-04--user-reported-hardware-results) · [Monitor commands](monitor.md) · [Network configuration](network-plan.md)

FEAT-05 launches .COM files through an on-demand Z80 runner in the native
CCP. The staged kit includes ZHELLO.COM. Run `make test-z80 qemu-z80
qemu-monitor` for host, shared storage and monitor checks. The user reported
that ZHELLO runs on Raspberry Pi. WordStar 3.30 and SuperCalc2 1.00 are
[optional local installs](z80.md#optional-wordstar-and-supercalc2-installation).
Both use the DEC VT-100 application profiles and passed QEMU save and
cold-reopen tests with the private VT102 console configuration at 80×24. Use the
private B: disk and `wordstar/CPM.INI` under
`build-local/z80-office/verified/` on a spare card and record the same
workflows on HDMI/USB and serial.
[Z80 operator guide](z80.md) · [Reference and design](z80-plan.md)

FEAT-06 adds black-background white, amber and green HDMI text through
`TERM COLOR` and the `[console]` boot setting. Run `make test-terminal
qemu-terminal`. Check all three colors on a spare Pi card, including a
reverse-video application and a serial-only boot. BUG-06 reproduces
light-blue amber under QEMU with the legacy framebuffer hint. Check
the renderer fix on the affected Pi.
[Terminal controls](terminal.md#screen-color) · [BUG-06](bugs.md#bug-06--amber-appears-light-blue-on-hdmi)

## Add-on track

ADDON-01 adds optional E: with native Frotz and the pinned Zork I and II source builds. `make qemu-games` exercises both titles and Quetzal saves. The next check is a spare-card Pi boot, play and power-cycle restore over HDMI/USB and UART. [Games instructions](games.md)

The private Hitchhiker’s importer needs the user's authorized version 3 story for title-specific play and save acceptance. The import workflow keeps the input Games disk and its saves. [Private import instructions](games.md#the-hitchhikers-guide-to-the-galaxy)

ADDON-02 installs native MicroEMACS 3.6 on B:. The editor uses the FEAT-01 terminal profiles and a scoped BIOS raw-console lease so Ctrl-C reaches the editor without the ordinary BDOS break check intercepting it. Use `make check-microemacs qemu-microemacs` and `make release` followed by `make verify qemu-release`. Next, boot the staged kit on a spare Pi 3 card and record USB/HDMI, serial-only and cold-boot persistence results for all four terminal personalities. [MicroEMACS guide](microemacs.md)

The Kermit track now provides a PL011 transfer profile with BIOS READER/PUNCH, PIP aliases and a raw byte interface. Next, test the hardware profile and port the Kermit protocol engine on top. The resident monitor specification covers shared UART and TCP routing. [PIP over UART](utilities.md#pip-over-uart) · [Monitor routing](feature-plan.md#auxiliary-transport-routing)

ADDON-02C ships native BASIC on B:. Check `make check-basic qemu-basic` and the staged-kit test. Next, run the sample and save/reload workflow on a spare Pi card and compare ASCII sources and the common language against an authorized CP/M-80 BASIC-80 5.21 reference. [BASIC guide](basic.md)

## Disk and program architecture

Keep FAT32 below the virtual disk interface. The system has four base 8 MiB disk images A through D, an optional 8 MiB Games image on E: and a 16 MiB transient program area. Use the audited C sources for BDOS and CCP porting. Use .ARM for native programs and .COM for Z80 transients. M3 .com files in the upstream tree may be native M3 binaries. The first operating milestone includes DIR, TYPE, a native hello program, ED, PIP and persistence after sync and cold boot. The Z80 runner shares the mounted drives and console with native programs.

## Compatibility acceptance

The roadmap requires evidence for common BDOS semantics, numbered BIOS services, disk interoperability and native assembly tests on ARM, CP/M-80 2.2 and CP/M-68K 1.x. The ARM ABI preserves the CP/M-M3 base-page BDOS pointer at offset 0x28. The native QEMU suite verifies ARM and Thumb entry, command tail, default FCBs and DMA, BDOS 12 and 50, and warm boot. The compatibility document links the Z80 and 68000 HELLO and BIOSTEST source and records the remaining reference OS and media exchange tests. The user reported ZHELLO works on Pi. Physical WordStar and SuperCalc2 acceptance remains pending.

This is a summary of the engineering conversation, not a verbatim transcript. The original chat remains the reference for earlier discussion.
