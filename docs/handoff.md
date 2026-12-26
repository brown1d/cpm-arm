# Local handoff after phase 07

The user wants to develop a self-booting CP/M system for Raspberry Pi 3B/3B+ in local Codex on a Mac. The long-term goal is a direct A> prompt, native ARM programs and CP/M-80 compatibility. Use QEMU throughout. GitHub was considered and then dropped in favor of local Git. No remote or credentials are needed.

## What exists

Commit d161ede is the original phases 01 and 02 bootstrap. The subsequent compiler update pins both C and C++ to 16.2.0. See docs/plan.md for the original ten tasks and docs/progress.md for the source audit, upstream pins and verification. The reference log for 0.2 is prebuilt/uart.log. The kernel now starts the CP/M-M3 BDOS and CCP from the pinned source archive when drive A is available. The echo loop remains as a diagnostic fallback when the BIOS cannot start CP/M.

Circle initializes the Pi 3 in 32-bit mode. Register CDeviceNameService before initializing the PL011 serial port or startup can halt before the first message. UART0 on GPIO14/15 uses 115200 8N1. QEMU uses qemu-system-aarch64 with raspi3b and tests/entry.S to park secondary cores and enter AArch32 at 0x8000. This runs the same staged kernel as the Pi. QEMU bypasses the Pi firmware boot and can attach FAT32 SD images to exercise the kernel's own storage path. The working reference reports 1024 MiB total and 960 MiB ARM. Full physical cold-boot and I/O acceptance remains pending.

## Run and continue

The user first reported a rainbow splash stall and later reported a keyboard layout mismatch. The build now defaults to US QWERTY and stages `cmdline.txt` for the FAT32 root. Use `keymap=US`, `keymap=FR` or `keymap=UK` in that file and reboot. Rebuild after cleaning the ARM objects when upgrading from the previous target profile. Verify US and French key positions on the physical Pi, then continue phase 08. If the splash stall recurs, the separate minimal Circle probe in `build/pi-boot-probe` loads `kernel7.img` at `0x8000` with firmware UART logging enabled.

1. Confirm the checkout, Git status and project instructions. On Apple Silicon use `make clean` when upgrading, then `make doctor` and `make -j6 test qemu`. The Makefile now selects Apple Clang and Homebrew GNU objcopy for the AArch64 stub. The kernel still uses GCC and G++ 16.2.0, and the original 0.2 rebuild notes are in docs/progress.md.
2. Use `make qemu-interactive` for manual UART input. The portable interface is in bios/console.h. The Pi adapter provides USB keyboard input and mirrors output to UART and HDMI. Circle uses the BCM system timer on hardware and QEMU. The build applies checksum-verified patches to the extracted Circle source for key repeat and USB disconnect handling.
3. Run `make disks` and `make check-disks` for the generated fixtures and host checks. `tools/disks.py` defines the geometry and generates the native M3 DPB initializer, cpmtools diskdefs and four images under `build/disks`. The card paths are `/CPM.INI` and `/DISKS/*.DSK`. The INI has a `[drives]` section and absolute FAT paths. See docs/compatibility.md for compatibility evidence and the remaining reference-system tests.
4. Phase 05 added the shared record API in bios/record_disk.h. Host files and the Circle/FatFs adapter share bounds, size and drive-map logic. Circle uses the Pi 3 EMMC controller via `NO_SDHOST` for the normal kernel and the QEMU SD path. Start a clean build when moving from phase 04. Run `make qemu-storage` with mtools to verify the same kernel's storage fingerprints against the host. Physical storage and console checks remain pending.
5. Phase 06 added CP/M-M3's `bios_*` entry points, the packed `glue_callbios` dispatcher and the generated per-drive DPH/DPB wiring. Circle owns startup and exception vectors. The TPA is `[0x00400000, 0x01400000)`, below Circle's relocated stack and heap reservations. The host test and the separate QEMU BIOS probe read all four fixture markers and verified that only A's scratch record changed.
6. Phase 07 binds the original BDOS and CCP through cpm/session.c. Run `make qemu-ccp` for original and altered fixture transcripts or `make qemu-interactive` for a disposable SD card and interactive CCP. The numbered BIOS and file services are documented in docs/compatibility.md. The local build requires `vendor/cpm-m3.tgz` and preserves upstream sources and notices.
7. Phase 08 is next. Replace the disabled loader and execution hooks with a checked native .ARM loader and publish the ABI. Use the reserved TPA, preserve the base-page BDOS entry, and validate the executable, load endpoints, instruction state and cache synchronization. Keep warm boot on the saved resident CCP stack. Add the native and historical-reference assembly tests from the plan.

## Disk and program architecture

Keep FAT32 below the virtual disk interface. The system has four 8 MiB disk images A through D and a 16 MiB transient program area. Use the audited C sources for BDOS and CCP porting. Reserve .ARM for native programs and .COM for later Z80 emulation. M3 .com files in the upstream tree may be native M3 binaries. The first operating milestone includes DIR, TYPE, a native hello program, ED, PIP and persistence after sync and cold boot. Extra disks, RAM disk, networking and Z80 guest compatibility follow later.

## Compatibility acceptance

The roadmap requires evidence for common BDOS semantics, numbered BIOS services, disk interoperability and native assembly tests on ARM, CP/M-80 2.2 and CP/M-68K 1.x. The proposed ARM ABI preserves the CP/M-M3 base-page BDOS pointer at offset 0x28 and the ARM register calling convention. See docs/compatibility.md for the interface details, HELLO and BIOSTEST examples, and the test matrix. The Pi Z80 guest remains a later milestone. Native CP/M assembly execution and historical reference-system runs remain pending.

This is a summary of the engineering conversation, not a verbatim transcript. The original chat remains the reference for earlier discussion.
