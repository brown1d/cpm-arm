# Implementation record | 0.2

## 01 — Build and port audit

Implemented Makefile, platform/pi3/Makefile, tools/project.py, vendor/circle.tgz, docs/audit-files.txt and reserved apps, bios and cpm directories. Commands run included make doctor, make audit, make -j6 bootdir and make -j6 test qemu. The doctor and audit passed. make kernel invokes the Circle library build with RASPPI=3 AARCH=32 and checks the ELF and map. ELF32 ARM entry and _start both resolved to 0x8000. The fresh source rebuild produced an identical 48,756-byte image.

| Input | Revision and terms |
| --- | --- |
| [Circle](https://github.com/rsta2/circle/tree/20bc3101116de089a9a6deb6d5d909725cbf26be) | 51.1.1, GPLv3 family with individual source notices retained |
| [CP/M-M3](https://github.com/johnsonjh/cpm-m3/tree/88d3425f9fca587e1741565b0a7aac04a0db22e8) | Audited only. Digital Research and port-specific rights require review before redistribution. No blanket licence assumed. |
| [Firmware](https://github.com/raspberrypi/firmware/tree/0641c5bf25d185d5bf25d8dcafd1da6dc8fdbf68/boot) | Matching Circle boot revision. Broadcom terms bundled. |
| [GNU Arm GCC](https://packages.debian.org/trixie/gcc-arm-none-eabi) | 14.2.1, GPLv3 family, runtime exceptions where applicable. External build tool. |

### CP/M source findings

Paths below start at CPM-M3/target. The pinned inventory passed for all 20 files.

- os/dri-68k/ccp.c supplies the command processor. bdosmain.c, bdosmisc.c, bdosrw.c, conbdos.c and fileio.c provide BDOS dispatch and services. Audit packed structures, pointer widths and C declarations before cross-compilation.
- os/glue/modubios.c is the modular BIOS boundary. Replace os/platform-lm3s9d92/consuart0.c and diskflash.c with C adapters for Circle console and image sectors. Replace the flash geometry and platform configuration.
- Replace bstrap.c, bootvectors.s, vectors.s and exception.c in that platform with Circle startup and exception handling. Review os/glue/arch-m3-noicache.s for stack and execution transitions. The Pi needs cache maintenance after loading code.
- os/glue/calledbydri.c handles BDOS 59 and loader dispatch. os/glue/glue.c provides glue_loadcom. Adapt native suffix, base page, bounds checks and entry convention. Reserve .COM for Z80. Existing M3 .com binaries are native to their original environment.
- apps/dri-8k contains ed.c and pip.c. Neither requested utility source is missing. Replace apps/platform-lm3s9d92/header.s and setjmp.s and provide a Pi linker script and native runtime. No CP/M sources were linked into this build.

## 02 — Boot and diagnostics

Implemented platform/pi3/main.cpp, config.txt, vendor/firmware, tests/entry.S, tests/test_boot.py and tools/qemu.py. make test passed four cases covering a valid tree, missing files, incorrect target configuration and corruption. make qemu passed on QEMU 10.0.13 raspi3b with 1024 MiB total and 960 MiB ARM memory. See prebuilt/uart.log for the actual serial capture.

Kernel SHA-256 was 710401b9eaa5d1e5854166a33cb494b6f35fc794ea963e4051cba2efbf7f4363.

Pending hardware checks include firmware loading from microSD, physical UART routing and cold boot on Pi 3B/3B+. Phase 03 adds HDMI, keyboard and console input.

## Toolchain update after 0.2

The user selected arm-none-eabi-gcc 16.2.0. Updated tools/project.py, tests/test_compiler.py, README.md and docs/handoff.md. Require the matching G++ driver for Circle. Existing objects with no matching compiler stamp were rejected as intended.

Ran make clean, make doctor and make -j6 test qemu on Linux using the checksum-verified Homebrew x86_64 Linux compiler package relocated for this workspace, Debian binutils 2.44 and QEMU 10.0.13. All six tests passed. QEMU reached READY with p02-b6b9d2baa984. The new kernel SHA-256 is 76ca03bbbb84e9625fcc72375e9657d8dba40b698c79b9cffd3c0b0d0248558f. Native macOS and physical Pi checks remain pending. The original prebuilt snapshot is unchanged.
