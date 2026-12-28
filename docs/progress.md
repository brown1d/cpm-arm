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

## Native macOS rebuild

Built on Apple Silicon with macOS 27.0.1, GNU Make 3.81, Python 3.13.15, Homebrew Arm GCC and G++ 16.2.0, binutils 2.47.20260726 and QEMU 11.1.2. The first `make doctor` stopped at the missing `aarch64-linux-gnu-as`. With temporary PATH wrappers for the two AArch64 stub tools, `make doctor`, `make clean` and `make -j6 test qemu` passed. The wrappers ran Apple Clang 21 and Homebrew GNU objcopy. Their build commands were:

```sh
xcrun clang --target=aarch64-linux-gnu -c tests/entry.S -o build/entry.o
/opt/homebrew/opt/binutils/bin/gobjcopy -O binary build/entry.o build/entry.bin
```

The build verified an ELF32 ARM entry point and _start at 0x8000. The 49,636-byte staged kernel matched the Linux SHA-256 above. All six host tests passed. QEMU raspi3b reached READY with build p02-b6b9d2baa984 and reported 1024 MiB total and 960 MiB ARM memory. The staged card files are in build/boot and the UART transcript is in build/uart.log.

Only docs/progress.md and docs/handoff.md were edited. Physical Pi 3B/3B+ firmware loading from microSD, UART routing and cold boot remain pending.

## 03 — Console interface

Added bios/console.h, bios/console_backend.h and bios/console_core.c for C status, blocking input and character output, plus apps/console_echo.c and apps/console_echo.h for the temporary echo exercise. Added platform/pi3/console.cpp and platform/pi3/console.h and updated platform/pi3/main.cpp to attach the Circle USB keyboard buffer and HDMI text screen, with UART available throughout the console session. Startup diagnostics go to UART. After READY, Circle logs stay in its memory buffer.

Updated Makefile, platform/pi3/Makefile and tools/project.py for the Circle libraries, the BCM system timer and native Mac QEMU stub tools. The default Pi 3 physical counter panicked under QEMU 11.1.2. The BCM system timer works with the one staged AArch32 kernel. Added vendor/circle-keyboard-repeat.patch to enable Circle key repeat and cancel its timer on keyboard removal. Added vendor/circle-usb-disconnect.patch to acknowledge a pending USB channel interrupt whose transfer was already freed. Both patches apply to extracted, hash-checked Circle sources. The bundled archive and historical prebuilt files were preserved.

Added tests/test_console.c, extended tools/qemu.py with separate boot, serial echo and interactive modes, and updated README.md and docs/handoff.md. Ran `make clean`, `make doctor`, `make -j6 test qemu` and `make check` on the Mac. A separate copy with no extracted Circle sources or build outputs also passed `make doctor && make -j6 test qemu && make check`. Six existing host tests and the new C console test passed. The C test covered idle and blocking reads, status lookahead, CR/LF normalization, DEL, Ctrl-C, repeated input and the echo line limit. QEMU passed both the boot transcript and the byte-for-byte UART echo test.

Ran `make qemu-interactive` in a PTY and verified line correction, Ctrl-C and Ctrl-A then X to exit. Also ran the same QEMU command with `-device usb-kbd,id=keyboard`, used the monitor's `sendkey b 1000` and `sendkey x 1500` to verify held keys repeat, then issued `device_del keyboard` during repeat and verified UART echo still worked.

Build p03-8969e03c7c41 verified ELF32 ARM entry and _start at 0x8000. The staged 224,764-byte kernel SHA-256 was `39ef5e13e421b354e9fc51a4dae0942fe4e675bcd77a98b3064edbf52491c26e`. Physical microSD cold boot, HDMI rendering and scrolling, USB keyboard repeat and removal, and serial-only operation on Pi 3B/3B+ remain pending.

## Compatibility roadmap update (between 03 and 04)

Updated docs/plan.md, docs/handoff.md and added docs/compatibility.md to make CP/M-80 2.2 and CP/M-68K 1.x reference comparisons part of milestone 1. The specification includes common numbered BDOS/BIOS services, the CP/M-M3 base-page BDOS pointer ABI, the packed 10-byte BPB, HELLO and BIOSTEST assembly bodies for Z80/68000/ARM, an executable test matrix, disk interchange, provenance and release evidence. Z80 binary execution on the Pi remains a subsequent milestone. Existing phase 04 work was left intact.

Extracted the two GNU ARM assembly blocks to a temporary directory and ran `arm-none-eabi-gcc -dumpfullversion` (16.2.0), `arm-none-eabi-gcc -mcpu=cortex-a53 -marm -c <example>.S -o <example>.o` and `arm-none-eabi-objdump -drs <example>.o` for each. Both assembled successfully as ELF32 little-endian ARM objects; disassembly showed the base-page pointer load and BLX, and the BIOS example encoded the expected 10-byte BPB. `git diff --check` passed. This is an assembly syntax/layout check only: no loader/link/runtime tests or Z80/68000 assembler runs were performed, no kernel build was needed for the documentation change, and all CP/M compatibility and physical Pi checks remain pending.

## 04 — Disk geometry and interchange

Added tools/disks.py and the `disks` and `check-disks` targets in Makefile. Updated README.md, docs/handoff.md, docs/plan.md and docs/compatibility.md. `make disks` generated four 8,388,608-byte raw images and their CPM.INI in build/disks, plus the C DPB header and cpmtools diskdefs. Repeating generation produced the same bytes. A separate temporary-file test confirmed that an edited image is preserved.

`make audit` passed against the checksum-pinned CP/M-M3 archive at revision `88d3425f9fca587e1741565b0a7aac04a0db22e8`. In the pinned source, `bdosdef.h` defines 32-byte entries and eight allocation words in large-disk mode. `fileio.c` reserves directory blocks from DRM and BLM, `bdosrw.c` uses EXM to select the allocation slots, and `calledbydri.c` decodes the words in little-endian order. With zero reserved tracks, blocks 0–7 hold the directory. The generated values are SPT=128, BSH=5, BLM=31, EXM=1, DSM=2047, DRM=1023, AL0=0xFF, AL1=0x00, CKS=0 and OFF=0. The M3 initializer leaves its two reserved fields zero, as in its original platform DPB. A temporary C probe instantiated the initializer with the audited `bios_dpb_t`, checked its size and field offsets, ran under the macOS C compiler and cross-compiled with `arm-none-eabi-gcc -mcpu=cortex-a53 -marm`.

`make check-disks` passed using upstream cpmtools 2.23 built with `./configure --prefix=/Users/dbrown/cpm-arm/deps/cpmtools`, followed by `make -j5` and `make install`. The verifier used `cpmls -f cpm-arm` and `cpmcp -f cpm-arm` to extract all four distinct markers and drive A's README. A byte-for-byte comparison passed for a 1,050,240-byte binary written by the generator and again for a file written by cpmtools. This exercises EX rollover into S2 and allocation words above 255.

For the cross-host check, built the upstream `cpmls` and `cpmcp` for Linux using `CC="zig cc -target aarch64-linux-musl -static" ./configure --host=aarch64-linux-musl --build=aarch64-apple-darwin` with Zig 0.15.2, then `make -j3 cpmls cpmcp`. Ran them in a Debian 13 ARM64 ramdisk in `qemu-system-aarch64 -M virt -cpu cortex-a72 -m 1024 -nographic -monitor none -nic none`. The Linux tools listed the same four images and extracted the five seed files. macOS wrote MAC.BIN to a copy of SYSTEM.DSK, then Linux extracted and compared it, added LINUX.BIN and returned the raw image over the guest's serial link. macOS listed and extracted both 1,050,240-byte files from the returned image. Both matched their source bytes with `cmp`. The transcript is build/disk-interop.log. The Debian 2.23-7 package exited while listing the raw image in the same guest. The passing Linux result used the upstream POSIX build. [cpmtools upstream](https://www.moria.de/~michael/cpmtools/)

`make doctor`, `make -j6 test qemu check-disks`, `make check` and `git diff --check` passed. The console kernel still reached READY and passed the serial echo regression. Physical Pi cold boot, HDMI and USB console checks remain pending. Pi disk I/O starts in phase 05. Native assembly execution and live disk exchange with historical CP/M systems remain pending.

## 05 — Mount FAT32 and transfer records

Added bios/record_disk.c and bios/record_disk.h for the shared C drive map, fixed-size validation, zero-based record addressing, read-only checks and flush. Added tools/host_disk.c and tools/host_disk.h for the POSIX backend and platform/pi3/storage.cpp and platform/pi3/storage.h for Circle EMMC and FatFs. Updated platform/pi3/console.cpp to mount storage before the echo banner and report results on UART. The generated `[drives]` map is parsed before opening images. A failure on A produces a diagnostic, while an unavailable optional drive retains its own status. FatFs opens existing files and requires FAT32. It never formats media at startup.

The offset is `(track × CPM_DISK_SPT + record) × CPM_DISK_RECORD_BYTES`. The pinned CP/M-M3 `modubios.c` documents zero-based SECTRAN input and preserves it for a null translation table. Its `diskflash.c` likewise computes byte offsets from zero-based track and sector. Phase 06 can pass those coordinates directly without applying another translation. Host flush uses `fsync` and Pi flush uses `f_sync`. The caller must check the flush result before reporting success.

Updated Makefile, platform/pi3/Makefile, tools/disks.py and tools/project.py for FatFs, the EMMC controller and an independently generated geometry header. `NO_SDHOST` selects Circle's EMMC driver on both the Pi and QEMU. Added platform/pi3/libc/string.h to expose Circle's freestanding string declarations to FatFs and the C disk layer with the pinned compiler. Updated README.md and docs/handoff.md.

Added tests/test_record_disk.c and tests/test_storage.py. The host regression compared first and last records and both sides of a track crossing to native file reads, wrote four records, flushed and reopened, and checked the unchanged adjacent records. It also covered range errors, missing A and optional drives, truncated media, forced read-only mode, write protection from POSIX file permissions, and rejected malformed or aliased mappings.

Updated tools/qemu.py and added tools/qemu_storage.py. Ran `make clean`, `make doctor`, `make -j6 test qemu qemu-storage check-disks`, `make check` and `git diff --check`. Seven host unit tests, the host console test, the boot and serial regressions and the cpmtools checks passed. The storage suite used GNU mtools 4.0.49 to create disposable cards. QEMU mounted all four images and matched host fingerprints over the first record, both sides of a track boundary and the last record. It also passed with read-only A, truncated B and absent C/D, diagnosed missing A, and rejected FAT16. Every test card was byte-identical after startup. See build/storage-full-uart.log, build/storage-partial-uart.log, build/storage-missing-a-uart.log and build/storage-fat16-uart.log.

Also built a temporary write probe from a fresh copy using `make -j6 bootdir disks build/entry.bin`. The probe used the normal Pi storage API to reject a write to read-only B, write two records across the track boundary on A, flush and close. After QEMU exited, mtools extracted both disk images from the scratch card. A matched the full expected 8 MiB image with precisely two records changed, and B matched its original image byte for byte. The separate probe transcript is build/storage-write-uart.log.

Build p05-017c93bfe6fd verified ELF32 ARM entry and _start at 0x8000. The staged 266,292-byte image SHA-256 was `690684fa6148216739f5b5516037fefa17e481004cd4bcaa6981f8c84c65d9d6`. Physical Pi 3B/3B+ microSD cold boot, record fingerprints on physical media, and physical write and flush persistence remain pending with the console hardware checks.

## 06 — CP/M-M3 BIOS and TPA

Added bios/m3_bios.c and bios/m3_bios.h for the CP/M-M3 C entry points, numbered dispatch, packed 10-byte BPB decoder, per-drive DPHs and the generated DPB. The native port binds these services to the existing console and shared record interface. Cold boot resets BIOS state and selects A. Warm boot flushes mounted drives, resets transfer state and retains an available selected drive and the IOBYTE. A boot hook is available for BDOS/CCP integration in phase 07. Circle continues to handle CPU startup and exception vectors. Unavailable peripheral and vector services are documented in docs/compatibility.md.

Added platform/pi3/tpa.ld and updated the Makefiles, platform/pi3/console.cpp and tools/project.py. The linker emits a 16 MiB NOBITS TPA at `[0x00400000, 0x01400000)` and rejects an overlapping kernel. In the production linker map, `_start` is `0x00008000` and `_end` is `0x0004a1e0`. The Circle reservation moves its stack boundary to `0x01408000`, coherent region to `0x01600000` and heap start to `0x01700000`. The boot check rejects a TPA outside the reservation or overlapping the firmware framebuffer. Updated README.md and docs/handoff.md.

Ran `make clean`, `make doctor`, `make -j6 test qemu qemu-storage check-disks`, `make check` and `git diff --check`. Nine unit tests, the host console test, the QEMU boot, console and four storage cases, and the cpmtools checks passed. The new tests in tests/test_bios.py, tests/test_m3_bios.c and tests/bios_probe.{c,h} checked numbered BIOS and packed BPB calls, boot and DMA state, directory markers on all four drives, invalid drive/track/sector/DMA, and byte-for-byte preservation outside the last record of A. The overlap test linked an object with `_end=0x00400004` and verified the linker rejected it. An independent AArch32 compile against the pinned upstream bios.h and cpm.h confirmed the BPB, DPB, DPH and MRT sizes and offsets.

Built a disposable QEMU probe with `make -j6 bootdir disks build/entry.bin` in a temporary copy. The probe used the shared tests/bios_probe.c through `glue_callbios` with DMA inside the linked TPA. It read all four directory markers, exercised invalid requests and warm boot, and wrote and flushed A's last record. After QEMU exited, `mcopy` extracted all four images and whole-image comparison found only the expected scratch record change. The probe transcript is build/bios-qemu-uart.log. The normal kernel only performs cold BIOS setup and runs the echo console.

Production build p06-a9e2cc5442fb staged a 268,788-byte kernel with SHA-256 `7a36df8a88f5446169d07cf366c9c01a61408437a9c74dc43529289945823d143`. Physical Pi cold boot, display and USB, and SD persistence remain pending. Native BDOS/CCP execution and historical reference tests remain upcoming.

## 07 — Native BDOS and CCP

Linked the pinned CP/M-M3 BDOS, console/FCB routines and original Digital Research CCP into the AArch32 kernel. Updated Makefile, platform/pi3/Makefile, platform/pi3/console.cpp and tools/project.py to compile the upstream units against the existing C BIOS. The regular build requires the locally supplied, checksum-verified vendor/cpm-m3.tgz. `make audit` can fetch it and verify the source inventory. The original archive and extracted source tree are preserved.

Added cpm/config.h, cpm/session.c, cpm/session.h and two local build overlays. Cold setup initializes the BDOS, selects user 0 and A, and enters the CCP. Warm boot re-enters it on the saved resident stack after the BIOS flush, including when Ctrl-C comes through the BDOS console service. The version call returns 0xFF22, using a project-local ARM marker. The legacy executable loader is excluded from the build, and native load and entry return errors pending phase 08. The CCP overlay makes TYPE stop at the first text EOF across the whole file and close the FCB. The missing-A path retains the diagnostic echo console.

Updated tools/qemu.py and tools/qemu_storage.py and added tools/qemu_ccp.py. Ran `make -j6 test qemu qemu-storage qemu-ccp check-disks`, `make check` and `git diff --check`. Nine host tests and the host console test passed. QEMU boot, missing-SD fallback and four storage cases also passed. The CCP suite captured `A>`, `DIR`, `TYPE README.TXT`, `B:`, `DIR` and `A:`. The listings and text matched independent `cpmls` and `cpmcp` results on both the original and changed scratch media. The changed image contains an extra filename, multi-record README text and bytes beyond the text EOF. Missing files, unknown commands, user areas 0 and 1 and Ctrl-C warm boot passed on both images. The board startup occurred once per run, and the read-only dialogue left the card images byte-identical. The transcripts are build/ccp-original-uart.log and build/ccp-changed-uart.log.

Added tests/bdos_probe.c and linked it into a disposable copy of the QEMU kernel with `make -j6 bootdir disks build/entry.bin`. The diagnostic called the real BDOS dispatcher after cold setup. It verified the version, console status, drive and user selection, directory search, unavailable file, DMA transfer of 263 exact sequential records across a physical extent boundary, EOF and BDOS 50 CONOUT. The transcript is build/bdos-probe-uart.log. The June 1983 Digital Research CP/M-68K manuals are the reference for these checks. Historical reference OS runs remain pending. [Programmer's Guide](https://www.bitsavers.org/pdf/digitalResearch/cpm-68k/CPM-68K_Programmers_Guide_Jun83.pdf) · [User's Guide](https://www.bitsavers.org/pdf/digitalResearch/cpm-68k/CPM-68K_Users_Guide_Jun83.pdf)

Production build p07-c0d7074cd23e staged a 290,156-byte kernel with SHA-256 `03df2f14616e35bea24d41cc12b7afacf276a2c1e1e3d4f012bd8ac3e772490d`. Physical Pi cold boot, HDMI and USB interaction, and SD persistence remain pending. Phase 08 covers native program loading and execution.

### Physical boot report

The user reported that the first SD boot stayed on the rainbow splash. The local `make check` passed and the production ELF entry is `0x8000`. No CP/M card was mounted on the Mac for inspection. Built a separate minimal Circle probe with `make RASPPI=3 AARCH=32 OPTIMIZE="-O2 -DKERNEL_MAX_SIZE=0x01400000"` in a temporary directory under build, staged it as build/pi-boot-probe/kernel7.img and copied the matching firmware into that directory. In QEMU, the probe logged both ARM entry and HDMI initialization. The physical probe result and the cause of the reported stall remain pending.

### Configurable USB keyboard

After the user reported a keyboard layout mismatch, set Circle's fallback to US QWERTY in Makefile. Added platform/pi3/cmdline.txt and updated tools/project.py to stage it with `keymap=US` by default, preserve local edits during restaging and reject stale build objects from the previous target profile. Documented the SD-card setting in README.md. The staging regression in tests/test_boot.py checks the default and preservation of an edited French setting.

Ran `make -C <dir> RASPPI=3 AARCH=32 clean` for platform/pi3 and the Circle library directories in Makefile, followed by `make -j6 test qemu qemu-storage qemu-ccp check-disks`, `make check` and `git diff --check`. Ten host tests, the host console test, and the QEMU boot, serial, storage and CCP regressions passed. The staged kernel is p07-3227aaeb5cce. A separate QEMU run injected USB HID key positions for `aqwzy` and confirmed the default US mapping, the French mapping (`qazwy`) with `-append keymap=FR`, and the US fallback with `-append keymap=XX`. UART transcripts are build/keyboard-{default,fr,invalid}-uart.log. The Pi firmware's reading of the card's cmdline.txt and the physical USB keyboard still need a board check.

## 08 — Native ARM transients

Implemented BDOS 59 and the CCP native entry path in cpm/native.c, cpm/session.c and the CP/M-M3 CCP overlay. The loader preserves the M3 base page and the first four header fields. Version 1 adds a version word and declared initialized image size. It checks the extension, architecture, region, entry alignment, complete file record count and remaining space below a 16 KiB stack. The Pi adapter and platform/pi3/native_entry.S synchronize caches, switch to the transient stack and enter ARM or Thumb state. Both a normal return and BDOS 0 warm-boot to the saved resident CCP stack.

The first QEMU run faulted on an instruction fetch at 0x00400118. Added the checksum-verified vendor/circle-executable-tpa.patch and a linker section-alignment assertion in platform/pi3/tpa.ld to make the reserved TPA executable. The loaded app uses the kernel's privileged address space. See docs/arm-abi.md for the published ABI and file format.

Added apps/arm, tests/native_abi.S, tests/reference, tools/qemu_native.py and the `make apps` and `make qemu-native` targets. The interactive QEMU target seeds HELLO and BIOSTEST on its disposable A: disk. README.md documents installing HELLO into a copy of an SD fixture with cpmtools.

Ran `make doctor`, `make -j6 test qemu qemu-storage qemu-ccp qemu-native check-disks`, `make check`, and `git diff --check` on macOS with GCC 16.2.0 and QEMU 11.1.2. All ten host tests, the console test and existing QEMU regressions passed. QEMU printed `Hello, DAVID` and returned to A: twice, then ran the Thumb version through BDOS 0, printed `B` via BDOS 50, and verified stack alignment, command tail, both FCBs, BDOS 12 and a sequential read into default DMA. It rejected bad format, tag, load address, oversized image, unaligned and out-of-range entries, truncated and trailing records, and a .COM file containing identical ARM bytes. A valid explicit .ARM command still ran afterward. The disposable read-only card hash was unchanged. See build/native-uart.log.

Ran `make qemu-interactive` in a PTY, entered `HELLO DAVID`, verified the output and prompt, and exited with Ctrl-A then X. The transcript is build/native-interactive-uart.log. Also installed HELLO.ARM into a scratch system image with `cpmcp`, listed it with `cpmls`, and compared the extracted file prefix byte-for-byte with the built app.

Build p08-695bc34eab63 stages a 291,652-byte ELF32 ARM-derived kernel image with SHA-256 `796d50c9f2603cba783a95c695b90fbbb523c550cf0d7863012458bb9ba44648`. Physical Pi execution, CP/M-80 and CP/M-68K reference builds and runs, and cross-system media interchange remain pending. Phase 09 covers PIP and ED.

## 09 — Native file copying and editing

Built original ED and PIP command subsets and a SYNC command using the ARM base page and numbered BDOS calls. The pinned CP/M-M3 tree contains Digital Research's CP/M-8K-derived PIP and ED C sources, with Cortex-M startup and historical data-size assumptions. The apps in apps/arm use the existing Pi ABI and a freestanding startup. The command coverage and compatibility differences are in docs/utilities.md. Updated Makefile, tools/project.py, tools/qemu_ccp.py and README.md to build, stage and run the utilities.

ED creates and reopens text, appends into a 32 KiB buffer, and preserves the original as `.BAK` when saving an edit. PIP copies dense sequential records to a new file, including binary records. Both close and sync a temporary file before renaming it and confirm sync after publishing. The code removes the temporary entry after an ordinary write failure. Added a read-only drive query through BIOS function 24 in bios/m3_bios.c and cpm/arm_abi.h. SYNC calls BIOS function 21 and reports its status. See docs/arm-abi.md and docs/compatibility.md.

Ran `make -j6 apps bootdir`, `make -j6 test qemu qemu-storage qemu-ccp qemu-native qemu-utilities check-disks`, `make -j6 qemu-utilities`, `make check` and `git diff --check`. The host tests and all existing QEMU regressions passed. In the new suite, ED created C:NOTE.TXT from typed input, reopened it, and appended to a separate file while preserving its backup. PIP copied the note to D: and verified a multi-extent binary copy. TYPE displayed the note both immediately and after a cold QEMU restart. cpmtools independently listed and extracted both notes, the edited file and its backup, and both binary files. The complete logical records matched the expected bytes.

Full and FAT-write-protected D: images produced errors from PIP and ED, and their source images were byte-identical before and after the failed copies. A third case ran out of blocks mid-copy, verified removal of the temporary file, and reused the released block to copy the note. The test also compared the existing destination filler records and confirmed that a read-only destination stayed byte-identical. UART evidence is in build/utilities-{success,cold,full,partial,read-only}-uart.log.

Ran the documented ED, PIP, TYPE and SYNC walkthrough through `make qemu-interactive` in a PTY. The transcript is build/utilities-interactive-uart.log.

Build p09-2bb83e5292c4 stages a 291,716-byte kernel image with SHA-256 `e8bc86f0f1fb5ff17842474505c56ec9af9d1f3d03ae15839867c825afdd643a`. Physical Pi utility runs, SD persistence after power-off and historical reference comparisons remain pending. Phase 10 covers local packaging and verification.

## 10 — Local release staging and verification

Added `make release`, `make release-source`, `make verify` and `make qemu-release` in Makefile and implemented them with tools/release.py and tools/qemu_release.py. The versioned private kit contains an `SD` tree with four populated CP/M images, SHA-256 checksums, build metadata, source notices and installation and verification instructions. The source package carries the pinned Circle source archive and excludes the local CP/M-M3 archive, firmware binaries, linked kernels, CP/M images and historical prebuilts. The release path is content-addressed. Rerunning a release reuses identical output and refuses to overwrite a modified version directory.

Updated the QEMU helpers to boot the exact staged kernel and copy the staged drive map to a disposable FAT32 card. Added docs/install-release.md, docs/release-sources.md and docs/release-matrix.md. Ran `make -j6 release release-source test qemu qemu-storage qemu-ccp qemu-native qemu-utilities check-disks`, `make verify qemu-release`, `make check` and `git diff --check`. Ten host tests, the console test and all QEMU regressions passed. The verifier rejected test copies with a checksum change, a wrong-sized image with a recomputed manifest, a missing configuration file and a symlink. Independently verified that the source package omitted restricted payloads and that an isolated copy of it assembled and verified the identical kit after adding the pinned local inputs.

QEMU 11.1.2 reported Raspberry Pi 3 Model B, build `p10-c60cd7447948`, with the kernel SHA-256 `fb833834d806871386627c28446505feaaec8c88dc526e65e8fac40326d23c29`. It ran the Phase 07 CCP checks, HELLO twice, the ARM/Thumb ABI and BIOS tests, ED and PIP, then reported `SYNC: media synced`. A new QEMU process read the exact line from D: using the same card. cpmtools independently verified the complete C: and D: note records. The pristine staged release passed verification again afterward. Initial and final image hashes and separate UART transcripts are in `build/release-evidence/cpm-arm-local-p10-c60cd7447948-6b1858da3696`.

The Mac's mounted `PI` volume already held boot files, a drive map and four CP/M images. No spare was confirmed and no Pi UART adapter was available. The existing card was left untouched. Physical firmware boot, HDMI/USB, power-cycle persistence, serial-only boot and historical reference comparisons remain pending.

## Digital Research ED and PIP on ARM

Added local builds of the original Digital Research C implementations from `apps/dri-8k` in pinned CP/M-M3 revision `88d3425f9fca587e1741565b0a7aac04a0db22e8`. The source lineage is CP/M-8K, through the existing Cortex-M adaptation. Makefile and tools/project.py reuse the checked local archive and apply apps/arm/dr-pip.patch to a build copy. The overlay fits PIP's 16-bit I/O buffer sizes to available TPA space. The new apps/arm/dr_runtime.c, dr_runtime.h and dr_context.S use the Pi AArch32 ABI, preserve ED's zero-valued restart, guard mounted write-protected media before writes, and sync before warm boot. The original archive and extracted sources stay intact.

Ran `make -j6 dr-apps bootdir disks build/entry.bin`, `make -j6 test qemu qemu-utilities qemu-dr-utilities`, `make check` and `git diff --check`. On QEMU raspi3b, the original ED created a note, saved and restarted through H, reopened it and made a backup. The original PIP copied the note, exercised its lowercase option and copied a multi-extent binary. cpmtools compared the resulting records. Full, partially full and read-only cases preserved the source. The partial failure released its temporary allocation and the next copy succeeded. A cold QEMU process reread the copied note. The transcripts are build/dr-{success,cold,full,partial,read-only}-uart.log.

Ran `make qemu-dr-interactive` from a PTY and verified the ED and PIP commands through their original prompts. Also tested the documented installation commands on a scratch image, listed its apps and compared the extracted ED and PIP payloads with the new builds. The ports are opt-in as local binaries in build/dr-apps. The default kit uses the previously verified phase 09 utilities. Physical Pi execution and comparisons against the historic reference OSes remain pending.

## Local STAT, DUMP, COPY and DDT-ARM utilities

Built STAT from the pinned Digital Research CP/M-8K-derived stat.c and qsort.c. Its ARM shim includes FAT image write protection in the BDOS read-only vector. Added native DUMP for hex and ASCII records, whole-image COPY using the Pi record BIOS with a protected A: and a typed destination confirmation, and DDT-ARM for loading, displaying and changing bytes in a private ARM or Thumb image buffer. DDT-ARM displays the declared entry and instruction state. Execution, breakpoints and single-stepping remain pending. The original DUMP, COPY and DDT sources are absent from the pinned CP/M-M3 tree.

Updated apps/arm/utility.c and utility.h for shared console and BIOS operations, reusing the line reader in ED. Added the `dr-disk` target and tools/disks.py staging for build/dr-apps/DRSYS.DSK. The alternate interactive target uses that system image on a disposable FAT32 card. Updated the QEMU runner and added tools/qemu_extra_utilities.py to `qemu-dr-utilities`.

Ran `make -j6 dr-disk test qemu qemu-native qemu-utilities qemu-dr-utilities`, `make check` and `git diff --check`. Under QEMU build `p10-7d2c47257042`, STAT displayed file allocation, known free space and a write-protected drive. DUMP outputs matched all 256 fixture bytes. DDT-ARM displayed and edited image bytes in memory, rejected out-of-range addresses and recognized both ARM and Thumb entry states. COPY rejected copying onto A:, onto the source drive, and onto a write-protected image. A cancelled confirmation preserved the destination directory. The successful COPY produced a byte-identical destination, verified with independent FAT extraction and cpmtools. The system and source images remained byte-identical. Physical Pi testing remains pending. [Usage and installation](utilities.md#stat-dump-copy-and-ddt-arm)

## Digital Research utilities as the release default

`make apps`, `make release` and `make qemu-interactive` now use Digital Research ED, PIP and STAT with native DUMP, COPY, DDT-ARM and SYNC. The phase 09 app binaries and tests remain available through `make phase09-apps` and `make qemu-phase09-utilities`. The release verifier recognizes both the current utility set and the older inventoried kits. Updated the install walkthrough, source notices and release matrix.

Ran `make -j6 release test qemu qemu-utilities qemu-phase09-utilities`, `make -j6 release release-source dr-disk`, `make verify qemu-release`, `make check` and `git diff --check`. The released tools passed the STAT/DUMP/DDT command checks, COPY cancellation, ED save, PIP copy and PIP lowercase option. An independent comparison verified the copied records after a cold restart. A PTY run of the default `make qemu-interactive` exercised STAT, ED and PIP. The earlier phase 09 kit also passed `make verify` and `make qemu-release` with `RELEASE_DIR` set. An isolated build from the source package, using the pinned archive and firmware inputs, reproduced the exact new release identifier.

The verified kit is `build/releases/cpm-arm-local-p10-938fcbaf0811-eea9625fb8f8` with UART and hash evidence under `build/release-evidence`. The existing physical Pi card has not been used for these tests. The physical verification and historical reference runs remain pending.

## Native development tools planning

Added docs/native-tools-plan.md and linked it from docs/plan.md and README.md. Phases 11–13 start with ASARM, LOARM and ARARM. The plan specifies ELF32 ARM relocatable objects, the existing version 1 executable output and ordinary archives, with GNU Arm binutils as an interoperability check. It sequences SIZEARM, RELOC, DDT-ARM, CLIB and CC afterward and gives each phase a native workflow and acceptance gate.

## Additional feature planning

Added docs/feature-plan.md for FEAT-01 (80x25 HDMI text console with switchable VT102, VT52, VT320 and ADM-3A emulations), FEAT-02 (resident configurable-break monitor, CP/M-call entry, memory inspection and safe disk swaps), and FEAT-03 (hot-pluggable USB FAT32 volumes containing CP/M disk images). Linked the new track from docs/plan.md, docs/handoff.md and README.md without renumbering the native toolchain phases. The plan proposes versioned extensions through BDOS 50, keeps the historical interfaces unchanged, coordinates the monitor context mechanism with DDT-ARM, and requires fresh BDOS login state after media changes. Proposed defaults and commands are not implemented.

Ran `git diff --check` and reviewed the documentation links and feature identifiers. Documentation-only update; no new kernel, build, QEMU or physical tests were run. All three feature acceptance gates remain pending. Existing local toolchain work was left intact.

### FEAT-01 configuration refinement

Updated docs/feature-plan.md to define independent terminal personality, columns and rows in an optional CPM.INI [console] section, with defaults VT102 and 80x25. Added backward-compatible parsing, validation/fallback, unchanged geometry on mode switches and cross-geometry acceptance tests. Ran `git diff --check`; documentation only, implementation and hardware checks remain pending.

## BUG-01 — Reported stuck ENTER repeat

Added docs/bugs.md and linked it from README.md, docs/plan.md and docs/handoff.md. Recorded the intermittent ENTER repetition until another key is pressed, proposed investigation and regression/physical acceptance criteria. Root cause and affected hardware/build are unconfirmed. Ran `git diff --check`; documentation only, no fix or reproduction tests performed.

## 11–13 — Native development tools

- Phase 11 added `apps/toolchain/asarm.c` and the shared BDOS and ELF support in `common.*` and `elf.*`. The native assembler handles the documented A32 subset and writes GNU-readable ARM EABI5 ELF objects. The test compared initialized section bytes, sizes, alignments, global symbols and relocations with GNU `as`. GNU `ld` consumed the target objects both in a relocatable link and in a final executable link.
- Phase 12 added `apps/toolchain/loarm.c`. The linker writes version 1 native images and text maps and stages both outputs before publication. CP/M-ARM assembled, linked and ran the two-object-plus-helper demo on QEMU with all-native and mixed native/GNU inputs. Normal ARM return and BDOS 0 both returned to the CCP. The suite rejected missing and duplicate symbols, stack overlap, branch overflow, Thumb and a VFP argument convention. The failed replacement left the previous executable runnable.
- Phase 13 added `apps/toolchain/ararm.c` and `archive.*`. ARARM emitted deterministic GNU-indexed archives. GNU-created archives were consumed on target, and GNU `ar` and `nm` checked target archives and exact member bytes. Target extraction was checked independently with cpmtools. The linked client resolved a dependency across two libraries and excluded an unused object. A malformed archive, a full destination and a write-protected drive produced errors. A second-stage link failure preserved both original outputs and left no temporary file.
- Updated the Makefile, shared utility rename service, disk generator, QEMU suite and release staging/verification. The tools and demonstration sources are now in the default disposable QEMU disk and local SD kit. `BUILD.json` identifies the toolchain package with `native_toolchain: 1`. [Commands, format scope and resource limits](native-tools.md)

Ran `make -j4 test qemu qemu-storage qemu-ccp qemu-native qemu-utilities qemu-toolchain check-disks`, `make qemu-toolchain dr-disk`, `make release verify qemu-release`, and `git diff --check` successfully on Apple Silicon macOS. The host baseline was GCC 16.2.0, GNU Arm binutils 2.47.20260726 and QEMU 11.1.2 on the Pi 3B target. The toolchain UART transcripts are `build/toolchain-uart.log` and `build/toolchain-full-uart.log`. GNU inspection reports are `build/toolchain-*-readelf.log` and `build/toolchain-*-objdump.log`.

The verified kit is `build/releases/cpm-arm-local-p10-ff0b787f1e09-7b75af140fc1`. Its QEMU boot and cold-boot transcripts and image hashes are recorded under `build/release-evidence/cpm-arm-local-p10-ff0b787f1e09-7b75af140fc1`. The QEMU release test built and ran the demo on the staged kit, then ran the same executable after a cold boot. Verification also passed for the older `p10-938fcbaf0811-eea9625fb8f8` kit.

Physical Pi 3B/3B+ execution, SD write persistence and the HDMI/USB and serial-only checks are pending. Next numbered phase is SIZEARM.

## Phase 17 — Shared native and GNU cross-development CLIB planning

Expanded docs/native-tools-plan.md for a common CP/M-target CLIB.A, CRT0.O and headers, native and GNU linking, standalone macOS/Linux/Docker SDK, existing historical BDOS ABI, GNU/native archive and object exchange, compiler helper coverage and executable validation. Distinguished the phase 17 GCC bootstrap from phase 18 native C compilation and kept one target runtime rather than a host-native libc. Updated docs/plan.md, docs/handoff.md and README.md. Ran `git diff --check`; documentation-only change, all new acceptance checks pending.

## Phase 18 — Existing compiler port planning

Updated docs/native-tools-plan.md to require a port of an existing C compiler, with TinyCC the preferred candidate and no new frontend/backend. Added upstream pin/license and footprint audit, GCC bootstrap, CP/M CLIB and 8.3 file adaptation, native ELF object output, LOARM/GNU interoperability, native CLIB recompilation and a follow-on self-hosting gate. Linked the refined plan from README.md, docs/plan.md and docs/handoff.md. Ran `git diff --check`; no compiler sources fetched or ported, no implementation tests performed. Candidate selection/acceptance remains pending.

## BUG-01 — USB keyboard repeat fix

On the previous keyboard code and build `p10-ff0b787f1e09`, ordinary QEMU USB ENTER taps and hold/release worked. A host harness using the actual Circle HID completion, report decoding and repeat callbacks reproduced a stuck ENTER after a recoverable USB report error and after 50 consecutive errors stopped polling. In both cases the old repeat timer kept delivering new carriage returns after the last valid report. The recoverable case left the USB endpoint polling, so another valid report could clear the old state. The source of the original physical report remains unconfirmed.

Updated `vendor/circle-keyboard-repeat.patch` and added `vendor/circle-hid-report-failure.patch` and `vendor/circle-keyboard-release.patch`. Circle reports loss of the last valid key state on transport failure or failed request resubmission. The keyboard processes the event as an all-keys-up report, and the repeat timer discards callbacks for retired handles. Frame overruns still allow normal repeat. Updated `tools/project.py` with verified hashes and support for migrating the previous checksum-verified repeat patch.

Added `tests/keyboard/`, `tools/qemu_keyboard.py` and the Make targets `test-keyboard` and `qemu-keyboard`. The host run passed 100 simulated ENTER taps, held ENTER, keypad ENTER, handover to a printable key, stale timer callbacks, recoverable and terminal HID faults, failed resubmission and removal. The QEMU 11.1.2 raspi3b run passed USB ENTER taps, held ENTER and printable repeat, silence after release and unplug/reconnect while ENTER was held. The serial capture is `build/keyboard-uart.log`. `make -j4 test qemu qemu-keyboard qemu-ccp qemu-native qemu-utilities qemu-toolchain` passed, as did a pristine reapplication of all pinned Circle patches and `git diff --check`.

`make release verify qemu-release` staged and cold-boot tested `build/releases/cpm-arm-local-p10-ee3ba6c2b5e2-2dd6d72be6a5`. Build `p10-ee3ba6c2b5e2` has kernel SHA-256 `636644a50e09f00caeccc1fff6adffb9da2103edb18cc04af1aadda26598fded`. The 100-tap and hold/release checks on the original Pi and keyboard, with idle and active CCP, were pending at this stage.

### BUG-01 physical follow-up

The user reported that the original symptom still occurred on physical hardware with the earlier fix. The release and card-copy transcript identifies kit `p10-ee3ba6c2b5e2-2dd6d72be6a5`. The keyboard model, USB report capture and repeat output were unavailable for that report.

## 14–18 — Native development system

- Phase 14 added SIZEARM in `apps/toolchain/sizearm.c`, reusing the ELF, archive and executable readers. Compared initialized section sizes and BSS against GNU Arm `size`. Checked LOARM map matching, archive member summaries, a truncated image and a malformed map.
- Phase 15 added the shared checked v2 ARM image format in `cpm/arm_image.*`, integrated it with the native loader, and added `LOARM -R` and RELOC. QEMU ran the same A32 program at `0x00400100` and `0x00500100`, ran a rebased Thumb image and rejected a corrupt relocation and invalid placement. The previous executable remained usable after the failed rewrite. The fixed-address loader suite passed.
- Phase 16 extended `apps/arm/ddt.c` and added `cpm/arm_debug.*` with the context and trap entry in `platform/pi3/debug_entry.S`. The resident monitor stopped before A32 and Thumb entry, showed the saved core registers, restored original bytes after clearing and consuming breakpoints, and stepped across the BDOS console call in both modes. The fixture disassembly agreed with GNU `objdump`. Normal exit and BDOS 0 returned to the resident monitor, then Q returned to the CCP.
- Phase 17 added the shared `sdk/` C runtime, its headers, CRT0 and standalone SDK staging. GNU GCC on macOS, direct Linux AArch64 in the Podman VM, and the pinned Debian container built the same sample executable with SHA-256 `914107eac9a0cd58ef0defa7fde95655f8f883a130caeb07d41c40d8424e59d4`. QEMU ran all three. GCC objects and GNU archives passed native linking. Unchanged ASARM and TinyCC objects and ARARM archives passed GNU linking and execution. cpmtools verified text and binary file contents, including record-crossing seek and overwrite. The sample exercised argc/argv, initialized data, BSS, integer helpers, heap failure, text EOF and warm return. The CLIB interface audit used the Digital Research C guide and the pinned M3 application headers. The original DRI library source audit remains pending because the available archive mirrors did not return a verified download. [Runtime and source notes](../sdk/README.md)
- Phase 18 added `vendor/tinycc-0.9.27.tgz`, `vendor/tinycc-cpm.patch`, and the compile-only native adapter in `sdk/tccport/`. The archive SHA-256 is `439760025dcb2df0281566bb2b98fead52cb6bafa697f2147d94d2222ef71363`. The GCC bootstrap used the shared CLIB and selected GNU compiler helpers. The port corrects an A32 CMP encoding rejected by Cortex-A53 and emits EABI5 objects with the base calling convention. The `CC.ARM` image is 138,036 bytes with 76,004 bytes of BSS. The largest successfully observed heap reservation in the suite was 1,908,384 bytes. Invalid source, missing includes, malformed arguments, heap exhaustion, a full disk and write protection all returned to the CCP. The original object was preserved on failed output. The suite reassembled CRT0 in ASARM, rebuilt all seven CLIB C modules with TinyCC, and archived them with the shared AEABI helper object. Both LOARM and GNU ld linked and ran clients with the rebuilt library. Native reassembly of AEABI and a second-generation compiler bootstrap remain follow-on work.

Automated checks passed with `make -j4 test qemu qemu-keyboard qemu-storage qemu-ccp qemu-native qemu-utilities qemu-toolchain qemu-devtools qemu-sdk check-disks` and the subsequent targeted `make -j4 qemu-devtools qemu-sdk test qemu-native qemu-utilities check-disks`. The QEMU transcripts are `build/devtools-uart.log` and `build/sdk-*-uart.log`. GNU object inspection is recorded in `build/sdk-tinycc-readelf.log`.

Physical Pi acceptance remains pending for the development tools.

The staged SDK is `build/releases/cpm-arm-sdk-v1-16d117e0d464`. `make sdk-container CONTAINER=podman` passed end to end. The verified SD kit is `build/releases/cpm-arm-local-p10-960dfc162ef8-e2db6c9f8872`, with kernel SHA-256 `562f1bae6c6bb6be3857ffd21e96c30fa413282b02f7d24b844da57ff647601f`. `make release verify qemu-release release-source dr-disk` passed. The staged-kit QEMU suite built the native C demo, ran it, cold-booted the same card, ran it again and independently compared its saved text record. See `build/release-evidence/cpm-arm-local-p10-960dfc162ef8-e2db6c9f8872` for the transcripts and disk hashes.

## FEAT-01 — Configurable HDMI terminal

`bios/terminal.*` implements the VT102, VT52, VT320 and ADM3A modes. `bios/terminal_config.c` and the record-disk configuration parser read the terminal mode and grid independently from `CPM.INI`. `platform/pi3/terminal_display.*` renders the grid on the Circle framebuffer. The Pi console, Circle keyboard patch and `cpm/m3-conbdos.patch` route USB keys and local terminal replies through BDOS while preserving UART operation. `apps/arm/term.c` and `cpm/terminal_abi.h` add native mode reporting and switching. The Makefile and staging tools include TERM, the native test probe and the terminal guide in the local SD kit.

`make -j4 test qemu qemu-keyboard qemu-storage qemu-ccp qemu-native qemu-utilities qemu-terminal check-disks` passed. Host tests covered four terminal modes across five grid sizes, parser recovery and configuration fallback. QEMU 11.1.2 on `raspi3b` checked the native screen probe, UART fallback and reply ownership, mode-specific USB arrow and keypad input, and the rendered inverse cell. Captures are in `build/terminal-*-uart.log` and `build/terminal-demo.ppm`.

`make release verify qemu-release release-source dr-disk` passed. The verified local kit is `build/releases/cpm-arm-local-p10-8cba5dafed21-b302442784d5`, with kernel SHA-256 `0e27305dd683c1b185dd52508b813e4d0fe497148d36db503198d06ab4bc7e10`. The staged-kit QEMU test checked the default terminal, switched modes and verified disk writes after a cold boot. The source kit is `build/releases/cpm-arm-source-35a8c25cdb49`. Physical HDMI, USB and serial acceptance on a Pi 3 remains pending. [Terminal guide](terminal.md)

## Digital Research ED command verification

Compared the default ARM editor with the CP/M 2.2 manual's text transfer and display commands. The baseline QEMU run reproduced rejection of `+3T`. The overlay `apps/arm/dr-ed.patch` adds explicit `+` syntax, fixes signed buffer indexing beyond 32 KiB and stops repeat paging at the correct end of the buffer. `T` accepts any key to stop output. Under `U`, uppercase `A` converts loaded text to uppercase and lowercase `a` preserves input case. The Makefile and `tools/project.py` apply the overlay to a private build copy of the pinned Digital Research source. [CP/M 2.2 manual, Chapter 2](https://ftpmirror.infania.net/sites/www.gaby.de/cpm/manuals/archive/cpm22htm/ch2.htm)

`tools/qemu_dr_utilities.py` compares exact output for counted, backward and partial-line `T`, moving and stationary `P`, and `A`, `nA`, `0A` and `#A`. It exercises full-buffer recovery with `#W` and `#A`, saves new text at the end of a file, and uses cpmtools to compare `.TXT` and `.BAK` records independently. `tools/qemu_release.py` also tests `A`, `T` and `0P` on the packaged ED. The command transcript is `build/ed-cpm22-uart.log`. The operator guide, handoff and release matrix record the scope of the check.

`make -j4 test qemu-utilities qemu-phase09-utilities qemu-ccp qemu-native qemu-terminal check-disks` and `make release verify qemu-release release-source` passed on macOS with QEMU 11.1.2 on `raspi3b`. The verified SD kit is `build/releases/cpm-arm-local-p10-83243e439f4b-2965c5565ad6`, with kernel SHA-256 `e263f15307c54a760a8fc9a80575f81d01f1dbbcdfea1f53aca8d082d294376e`. Physical Pi and historical reference OS runs are pending.

## ADDON-01 — Games disk specification

Added docs/addon-plan.md and linked the planned work from docs/plan.md, docs/handoff.md and README.md. Defined optional E: drive expansion, native Frotz/CLIB port, original authorized Zork I/II story inputs, binary record handling, save persistence and host/QEMU/Pi acceptance. Checked the current A–D drive definitions and upstream Frotz, Z-machine/Quetzal standards and Microsoft Zork source release references. Documentation only: no binaries, game payloads, drive images, build rules or running system were changed. Ran `git diff --check` and a Python local-link check over the new specification and its roadmap references; both passed. No build or runtime tests were run; all ADDON-01 implementation and physical acceptance remain pending.

## BUG-01 — Closure after FEAT-01

Closed BUG-01 at the user's request after they reported that ENTER repeat appears corrected with the FEAT-01 terminal emulator. Updated the bug register, README and handoff. The exact build used for the observation and the full physical test procedure are unrecorded. The earlier HID fault-injection result and the separate physical symptom remain documented. [Bug register](bugs.md#bug-01--stuck-enter-key-repeat)

## ADDON-01 — Native Frotz and optional Games disk

Extended the record disk and BIOS drive capacity through the shared ARM ABI, and updated the native utilities, Digital Research shim and TinyCC drive parsing. The DPH and allocation vectors now include E:. CP/M-M3 already accepts the drive in its CCP and 16-bit BDOS vectors. The host BIOS probe checks independent A: and E: scratch records. `make qemu-storage` passed absent, truncated, read-only and writable E: cases. Reading and renaming on E: preserved A–D byte for byte.

Added `apps/frotz/cpm.c` and `apps/frotz/upstream.patch` for the pinned Frotz 2.55 archive. The port uses CLIB for binary records, transactional saves and console I/O. `sdk/files.c` can discard an unfinished output stream and `sdk/strings.c` supplies `strncat`. Readelf reported ELF32 ARM with entry `0x00400118`. The two Zork builds were regenerated from the pinned MIT source with ZILF/ZAPF 0.10. The assembly step on the pinned Zork II tree used its historical ZAP source. `make check-games` independently extracted and compared the exact payloads and record padding. The standalone E: image is `build/games/games-61bd26f7ffb8/GAMES.DSK`.

`make -j4 test qemu-storage qemu-games check-games qemu-ccp qemu-native qemu-utilities qemu-terminal` passed on QEMU 11.1.2. `make qemu-keyboard qemu-sdk` also passed. With `FROTZ_REFERENCE` set to a macOS build of upstream `dfrotz`, `make qemu-games` compared opening rooms and first movement for the exact same story files. The native tests cover both titles, backward editing of input with Backspace, save confirmation and replacement, restart, cold restore, corrupt stories, mismatched and truncated saves, full and protected media, and ANSI status output at 80×25, 80×24 and 40×20. UART captures are `build/games-*-uart.log`.

`make BASE_ONLY=1 release verify qemu-release` passed with the A–D kit. The Games kit is `build/releases/cpm-arm-local-p10-0d2349fc0f69-341369f5f3e7`, with kernel SHA-256 `422e57e6383daebb61d283dc8e45ad027c2c35f6c9bd52f020b8113de5d8f10a`. The packaged test boots the staged kernel, saves both stories, restores both after cold boot, and independently checks the note and save records. Hardware play and power-cycle acceptance remain pending. [Games instructions and source pins](games.md)

The private `make games-hitch` importer validates the version 3 header, release and serial, binary length, padding and checksum, then copies the story into a new E: image. A scratch test using a project diagnostic fixture verified wrong-header and checksum rejection, exact extraction, repeated import and preservation of the input disk and its saves. The standard and source packages contain the two Zork builds. No authorized Hitchhiker’s story file was available for title-specific acceptance. [Private import instructions](games.md#the-hitchhikers-guide-to-the-galaxy)

## ADDON-02 — Applications disk and MicroEMACS planning

Extended docs/addon-plan.md with the native MicroEMACS port on existing B: (APPS.DSK), preferred historical 3.6 source and licence audit, four FEAT-01 terminal drivers, raw key handling, independent geometry, CP/M text/save semantics, safe disk staging and host/QEMU/Pi acceptance steps. Updated README.md, docs/plan.md and docs/handoff.md. Reused the existing B: mapping, retained ED on A:, and kept ADDON-02 independent of the proposed games disk. Ran `git diff --check` and a Python relative-link check over the add-on roadmap and its references; both passed. Documentation only; no source downloaded, editor built, disk image changed or runtime tests executed. All implementation and hardware checks remain pending.

## ADDON-02A — Kermit over UART planning

Added the native Kermit plan to `docs/addon-plan.md` and linked it from `README.md`, `docs/plan.md` and `docs/handoff.md`. It uses the existing B: applications image and proposes E-Kermit for both transfer directions. Checked the upstream E-Kermit interface and Pi UART documentation. The design assigns PL011 to Kermit in an opt-in boot profile, with HDMI/USB for the operator and testable binary, timeout and cancellation semantics. `git diff --check` and a Python check of the new local links passed. This was a documentation change. Host interoperability, QEMU and physical Pi checks are pending implementation.

## ADDON-02B — Native Microsoft BASIC planning

Added the BASIC port specification to `docs/addon-plan.md` and linked it from `README.md`, `docs/plan.md` and `docs/handoff.md`. Checked Microsoft's published GW-BASIC source and MIT licence, and the BASIC-80 reference manual. The plan uses the original Microsoft source for a native ARM interpreter on B: and defines ASCII program interchange, sequential file I/O, and reference, QEMU and Pi acceptance. `git diff --check` and a Python check of the new local links passed. This was a documentation change. Implementation and runtime checks are pending.

## ADDON-02 — Native MicroEMACS

Ported the public-domain MicroEMACS 3.6 editor from revision
`59db2c63d1c9b9286a787cd8592698e7df6651b5`. The pinned archive is
`vendor/microemacs-3.6.tar.gz` with SHA-256
`199199e9791124d5d2ac9b2de53653cc60e64fd21fb90a692ee5228f215d0974`.
`apps/microemacs/` contains the upstream patch, terminal and file adapters,
and CP/M help. The ELF uses AArch32 EABI with soft-float, entry `0x00400118`
and no unresolved symbols. The application links CRT0 and CLIB statically.
The kernel changes in `bios/`, `cpm/` and `platform/pi3/console.cpp` add
scoped raw physical input, a monotonic clock and release on warm boot.

`Makefile`, `tools/microemacs.py`, `tools/qemu_ccp.py` and
`tools/release.py` build and stage the application, support cloned B:
upgrades and verify the released payload. `tools/qemu_microemacs.py`,
`tools/qemu_release.py` and `tests/test_microemacs_keys.c` check native editor
execution. The README, handoff, add-on roadmap, terminal ABI guide, release
instructions and source notices link to the [operator guide](microemacs.md).

- `make check-microemacs` passed terminal byte and timeout checks and cpmtools inventory, record, filename collision and upgrade preservation checks. The upgrade test verifies that an unrelated read-only file in user 3 and the original disk image survive.
- `make qemu-microemacs` passed UART editing, search and replacement, no-final-newline round trip, rejection of embedded EOF data, save-as of a multi-extent file over 64 KiB, and write protection, full disk and backup collision tests. A read-only B: supported editing on C:. QEMU USB arrows and Ctrl-X Ctrl-C worked in all four modes. The HDMI first-two-row regions, including the cursor, matched across the four modes. A USB save in ADM-3A mode also matched independent extraction. UART covered 80×25 in all four modes as well as 40×12, 132×25 and 132×40. The USB framebuffer comparisons used 80×24.
- `make -j4 test qemu-terminal qemu-keyboard qemu-native qemu-utilities check-disks` and `make qemu-ccp` passed on QEMU 11.1.2 and macOS. This includes normal Ctrl-C warm boot in the CCP, terminal reply ownership, native loader rejection, USB Enter repeat and independent disk and utility checks.
- `make release`, `make verify`, `make qemu-release` and `make release-source` passed. The staged kit `cpm-arm-local-p10-c9bc40d866f0-b32a51b5bd30` passed text exchange in both directions with Digital Research ED. A second QEMU process read the MicroEMACS file via TYPE after cold boot. cpmtools extracted matching complete records and the A: and B: hashes stayed identical. The kernel build is `p10-c9bc40d866f0`. Logs and image hashes are under `build/release-evidence/`. Standalone editor captures and framebuffer dumps are under `build/microemacs-*`.
- `make BASE_ONLY=1 release` followed by `make verify` passed with the base B: image. The earlier kit `cpm-arm-local-p10-ee3ba6c2b5e2-2dd6d72be6a5` also verified.
- Physical Pi 3B/3B+, firmware boot, HDMI and USB, serial-only historical terminals and power-cycle acceptance remain pending. QEMU coverage does not include forced heap exhaustion or power loss during publication.

## UART READER/PUNCH and monitor routing

Added the opt-in `[console]` setting `uart=transfer` in `CPM.INI`, with
the PL011 assigned to the auxiliary device and USB/HDMI carrying the
console. `platform/pi3/{main,console,storage}.cpp` route diagnostics
after the profile has been read. `bios/m3_bios.c` wires BIOS 6/7 and
BDOS 4/3. `cpm/aux_abi.h` defines raw poll/write operations for an
application such as Kermit. The Digital Research PIP port accepts
`RDR:` and `PUN:` as aliases for `AXI:` and `AXO:`, and refuses
their use in the serial-console profile. Updated the add-on roadmap,
`docs/utilities.md`, the install guide, and `docs/aux-abi.md`.

`make qemu-aux` drove PIP over emulated USB, exercised both name pairs
on PL011, confirmed a clean data stream, and extracted matching C:
records with cpmtools. It also checked that PIP refuses auxiliary I/O
and leaves the destination disk unchanged in the default profile.
The UART captures are `build/aux-console-uart.log` and
`build/aux-transfer-wire.bin`. The host BIOS test checks unbound
behavior, empty versus byte status, invalid write parameters and
high-bit byte preservation. Host and QEMU storage, USB keyboard, CCP and
DR utility regressions also passed.

`docs/feature-plan.md` specifies a common monitor-selected UART or TCP
route for READER/PUNCH and Kermit. The TCP backend, monitor commands,
Kermit protocol engine and physical Pi acceptance remain pending.

## ADDON-02C — Native BASIC

Added the BASIC interpreter under `apps/basic/`, including its sample
program, in-disk guide and Microsoft MIT notice. The 1983 source reference
in `vendor/gwbasic-1983.tgz` is revision
`edf82c2ebf6bfe099c2054e0ae125c3efe5769c4` and SHA-256
`5826552b79ec7da08249af32386f342df850606aa9fd5673e209f2a98a380df7`.
The C implementation follows the original line lookup, execution loop,
operator precedence and FOR/GOSUB structure. It builds with GNU Arm GCC
16.2.0 and links CRT0, CLIB and the required soft-float helpers statically.
The ELF has an ARM entry of `0x00400118`; the map reports about 29 KiB of
initialized data and code and 119 KiB of BSS. Expression recursion is
bounded for the native stack.

Updated B: staging, interactive QEMU, release verification and the staged
release boot test in the Makefile and `tools/`. `make check-basic` passed
the archive, licence and exact-record checks. `make qemu-basic` passed
arithmetic, nested control flow, sequential file I/O, Ctrl-C, listing,
save/reopen, malformed source with the previous program retained, expression
depth, write protection, full disk and backup collision. Emulated USB ran
the bundled program and returned to the CCP. An independent cpmtools
extraction matched the files after cold boot. Logs are `build/basic-*-uart.log`
and `build/basic-uart.log`. `make apps-disk APPS_DISK=<earlier staged B image>`
created a distinct B: image and the earlier kit still passed `make verify`.

`make release`, `make verify`, `make qemu-release` and `make release-source` passed. The base-only kit also passed verification. The local kernel build is `p10-025769930549`. Evidence for the staged
kit is under `build/release-evidence/cpm-arm-local-p10-025769930549-9b8cea769154`.
QEMU has no physical firmware boot coverage. The authorized BASIC-80 5.21
reference, physical Pi console and UART, and physical cold-boot persistence
remain pending. The [BASIC guide](basic.md) lists the implemented subset
and format differences.

## FEAT-04 — Network, clock and auxiliary TCP specification

Added `docs/network-plan.md` with Ethernet and conditional Pi WLAN,
static IPv4 and DHCP, DNS and NTP, background startup, monitor status and
persistent configuration, and an outbound TCP endpoint for READER/PUNCH
and Kermit. Specified silent drops while disconnected, virtual CTS/RTS
and no replay after reconnect. Updated the base plan, feature and add-on
roadmaps, auxiliary ABI notes, README and handoff. Preserved CP/M BIOS and
BDOS calling conventions as the device boundary. Checked the pinned
Circle Ethernet, WLAN and NTP interfaces, the current CP/M-M3 BIOS
numbering, and the Digital Research CP/M Plus TIME and BDOS formats.
Implementation and runtime acceptance remain pending.

## FEAT-02 and FEAT-03 — Resident monitor and USB/SD mappings

Added the resident CCP `MON` command, guarded TPA examination, register
display, sync, and the mount commands under `platform/pi3/monitor.*`.
The pinned Circle IRQ patch and `monitor_entry.S` preserve AArch32 and
VFP state on a USB Ctrl+Alt+Pause stop. The saved frame and monitor stack
are resident. Disk and configuration mutations require the idle CCP
boundary. A media change returns through a BDOS reset and fresh CCP.
PiStorage uses Circle USB device registration and FatFs for optional
drive attachment, identity checks, planned eject and removal invalidation.
A: remains pinned. Runtime drive bindings are session-only.

`make qemu-monitor` exercised a resident CCP session, an SD swap, USB
FAT32 listing, attach and eject, hotplug reattach and surprise removal,
and register-preserving ARM/Thumb continue and warm-boot abort. It also
exercised the native BIOS monitor request. Logs are `build/monitor-uart.log`,
`build/monitor-cold-uart.log` and `build/monitor-usb-uart.log`.
Physical USB hotplug, power-loss recovery and the hardware keyboard chord
remain to be checked on spare media.

## FEAT-04 — Ethernet, CP/M clock and AUX TCP

Added the bounded configuration parser and network tasks in
`platform/pi3/network.*`, and the standard clock format and NTP validation
in `cpm/clock.*`. UART and TCP share BIOS READER/PUNCH and BDOS 3/4.
An explicitly selected Plus compatibility bank exposes standard AUXIST
and AUXOST semantics while preserving the M3 assignments of those slots.
Monitor settings are staged independently from active settings and saved
to `CPM.INI` with a recovery copy. A change to an already-running
Ethernet addressing configuration requires a cold boot after saving.
Wi-Fi credentials can be stored. Wi-Fi association is pending the
supplicant and board firmware integration.

`make test` passed host checks for CP/M time conversion, invalid BCD,
NTP reply validation and auxiliary readiness. The QEMU CCP, native
loader, terminal, DR utilities and physical-UART emulation regressions
passed. `make qemu-network` passed static IPv4 and DHCP, DNS, NTP by
address and name, high-bit and embedded EOF bytes through BDOS 3/4,
disconnected drop and EOF, virtual CTS/RTS and reconnect without replay.
It used a local QEMU 11.1.2 build with Circle's documented DWC2 fix
and a socket-pair peer. Stock QEMU did not deliver incoming Ethernet
frames to Circle. TCP and DHCP transcripts and packet captures are
`build/network-{static,dhcp}-uart.log` and
`build/network-{static,dhcp}.pcap`.

The verified kit is
`build/releases/cpm-arm-local-p10-aa1839ea34df-5b94a2a850f2`.
`make qemu-release` booted that staged kernel and images, exercised
`MON` and the network-off/clock-unset defaults, then passed the existing
cold-boot and file checks. The [operator guide](monitor.md) and network
specification ship with the kit. Physical Pi 3B/3B+ checks, Wi-Fi and
Kermit protocol interoperability remain pending.

## FEAT-04 — User-reported hardware results

The user confirmed that the Pi learned its network settings through DHCP
and that NTP set the clock correctly. Files sent from CP/M using PIP and
PUNCH reached a remote TCP socket monitored with Netcat. Saving changes
from the monitor updated the configuration on the SD card. The user
also confirmed that the Pi cold-booted successfully and retained the
saved network settings.

The report did not include the Pi model, build ID, transcript or file
hashes. Hardware verification of TCP input through READER remains
pending, along with Wi-Fi and Kermit protocol interoperability.

## BUG-02 — Monitor break chord report

The user confirmed that Ctrl+Alt+Pause opens the monitor from BASIC with
`BREAK ON` enabled, but leaves the idle CCP at its prompt. Updated BUG-02
and the FEAT-02 specification to require the same shortcut at the CCP.
`CONT` should return to the same drive and user area from the CCP when
no reset is required, and resume the existing session from BASIC. The
current CCP entry command is `MON`.
[BUG-02](bugs.md#bug-02--monitor-break-chord-does-not-open-the-monitor)

## BUG-03 — Intermittent monitor entry report

Logged the user's report that the monitor does not always appear. The
entry method and foreground context are unconfirmed. Added separate
reproduction steps for the CCP command and the native break chord to the
[bug register](bugs.md#bug-03--intermittent-monitor-entry). No reproduction
or fix was attempted.

## BUG-04 — IMAGES and MEM command dispatch report

Logged the report that `IMAGES` and `MEM` are reported as unknown monitor
commands. Source inspection confirmed that bare commands fall through
because the dispatcher requires a space followed by arguments. The
report did not specify whether arguments were supplied. Added usage,
reproduction and acceptance criteria to the
[bug register](bugs.md#bug-04--images-and-mem-are-reported-as-unknown).
No code or runtime tests were changed.

## BUG-05 — Monitor command help layout

Reformatted `HELP` in `platform/pi3/monitor.cpp` and `NET CONFIG` in
`platform/pi3/network.cpp` as one command per line, with examples for
commands that take arguments. `make qemu-monitor` passed, including new
checks in `tools/qemu_monitor.py` for standalone examples and lines
shorter than 40 columns. `make release` and `make verify` passed for
`cpm-arm-local-p10-2f00489b3fd0-2fba9f1d5d75`. Physical display verification
remains pending. [BUG-05](bugs.md#bug-05--monitor-command-list-is-hard-to-read)

## FEAT-05 — CP/M-80 compatibility plan

Added `docs/z80-plan.md` and linked it from the feature roadmap, base plan
and handoff. Reviewed CPMemu's public sources and CPU core notes through
GitHub because the local clone could not resolve GitHub. Compared its
entry points with the current CCP overlay, ARM loader, M3 BDOS and numbered
BIOS. The plan specifies direct .COM launch with native command priority,
host BDOS/BIOS translation, and WordStar and SuperCalc acceptance. This was
a documentation change. `git diff --check` and the relative-link check
passed. Build, runtime and physical Pi tests are pending.

## FEAT-05 — On-demand CP/M-80 execution

Linked Lin Ke-Fong's z80emu at `1c418fa0d719abab9273131113defbe276101d95`
into the Pi 3 AArch32 kernel. `cpm/z80_guest.c` and the M3 CCP overlays
start the interpreter only after dispatch selects a .COM file. Guest
memory is allocated within the TPA at launch. .ARM retains bare-name
priority and a separate checked loader. The bridge marshals CP/M-80
registers, FCBs, DMA and disk tables to the mounted CP/M-ARM drives and
console. Direct BIOS sector reads reuse the native checked record path.
Direct BIOS sector writes return a BIOS error. Guest writes via BDOS
persist on the ordinary drive images. The resident monitor services a
guest at interpreter and console wait boundaries. All exit paths use
the native CCP, including monitor abort.

`make test`, `make qemu-z80`, `make qemu-monitor`, `make qemu-native`,
`make qemu-storage`, `make release`, `make verify` and `make qemu-release`
passed. The COM suite exercised default FCBs and command tail, warm
return, malformed/oversized/empty images, unsupported hardware I/O,
direct BIOS media checks, a 132-record copy across drives in user area 1,
random read, full media and FAT-marked read-only media. Both A: source and
B: copy matched via cpmtools. Guest monitor tests resumed programs
spinning or waiting for input and verified that native commands worked
after guest abort.

`./build/test-z80 <zexdoc.com> <zexall.com>` completed both upstream
exercisers without failures. `tools/z80_reference.py` ran the same two
entry and file COM fixtures under Digital Research CP/M 2.2 using
CPMemu `13ab76ce9c9d675b71132bd7c0b8ceb479c8efd0`. Its console wrapper
was adapted to POSIX termios in the temporary reference checkout.
CPMemu's disk tool extracted the exact 132-record copy. Logs are
`build/z80-uart.log`, `build/z80-exercisers.log`,
`build/z80-cpmemu-reference.log` and `build/monitor-usb-uart.log`.

The new local release stages ZHELLO.COM, the operator guide and CPU source
notice. Pi 3 build `p10-11f69cbcb05e`, kernel SHA-256
`c3712a421fcfbf847996efc929496c700b8caa4b90748b20377f9ad677c54755`.
Physical Pi boot and authorized WordStar and SuperCalc workflows remain
pending. No user SD images were changed. [Compatibility results](release-matrix.md)

## FEAT-05 — Optional WordStar and SuperCalc2 install

The user reported that ZHELLO works on Raspberry Pi. The hardware build ID,
board model and transcript were not supplied.

Added `tools/z80_office.py` and documented the optional installation. Ran it
with the Schorn `ws33.zip` and `supercalc.zip` archives from the
[emuStudio office application references](https://www.emustudio.net/documentation/user/altair8800/software#office-applications)
and the verified kit `cpm-arm-local-p10-11f69cbcb05e-d37619b8444b`.
Archive SHA-256 values in that order were
`a4c5ea2637e7ee555480e536ea39f687498b996768cfd70eccf7f25093e8117a` and
`b2970ffb6ecd44a085ff3a147756f39f15a8d7254ec4e6e4b636f5df9e94ffd7`.
The installer unpacked the 137-byte Altair sectors, used cpmtools to
extract the files, and compared every imported logical record from the
private B: image.

QEMU 11.1.2 booted build `p10-11f69cbcb05e`. WordStar 3.30 created and saved
an ASCII file. SuperCalc2 1.00 saved a worksheet with values 2 and 3 and
formula `+A1+B1`, displaying 5. SYNC confirmed completion. A fresh QEMU
process reopened the WordStar text and SuperCalc2 worksheet and displayed
the same contents. cpmtools independently extracted both files and
matched the exact WordStar text. Logs are in `build-local/z80-office/verified/`.
No kernel code was changed.

The private `build-local/z80-office/verified/APPS.DSK` has SHA-256
`0976dd6a7ee6df23b19497f1d6f68fc782eecbbb375b3b329f2a8d887b7435fc`.
The archives and disk are Git-ignored, and the installer is separate
from release staging. The input kit and user media were left intact.
Physical Pi save and reboot checks for both applications remain pending.

Moved the private WordStar copies from `local/` and the WordStar/SuperCalc2
archives, applications image and logs into Git-ignored `build-local/`.
Updated the installer and operator documentation to use that directory.
Verified file hashes during the move and reran both QEMU save and cold
reopen tests from the new location. The applications image hash matched.

### WordStar VT102 profile

The private WordStar 3.30 image already selects the DEC VT-100 driver.
`tools/z80_office.py` now generates
`build-local/z80-office/verified/wordstar/CPM.INI` with VT102 at 80×24 and
B: mapped to `/DISKS/OFFICE.DSK`. The documented installation uses a
separate FAT filename for the private applications image.

Reran `tools/z80_office.py` with the two local archives and kit
`p10-11f69cbcb05e`. The CCP reported VT102 80×24 on both boots, and
WordStar reported DEC VT-100. QEMU exercised Ctrl+S cursor movement,
insertion, Ctrl+G deletion, save and cold reopen. cpmtools verified the
edited text byte for byte. SuperCalc2 also passed its save and cold-reopen
checks. The private applications image hash matched the previous image,
and the generated configuration remains Git-ignored. Physical Pi display
and keyboard checks for WordStar are pending.

### SuperCalc2 VT102 at 80×24

Ran SuperCalc2 INSTALL on a scratch copy to confirm that the 1.00 screen
width setting changes one byte of SC2.COM from 132 to 80. That setting
alone still sent DEC's 132-column startup command. The private installer
now verifies the archived DEC terminal profile before setting the width
and changing its startup command to select 80 columns. The application
already uses 24 rows.

QEMU confirmed VT102 80×24, the 80-column startup sequence, the A–H
worksheet headings, calculation, save and cold reopen. The WordStar
regression also passed. Logs are in `build-local/z80-office/vt102-80/`.
The updated private `verified/APPS.DSK` has SHA-256
`d8fa55489fc1f0e5f154ba11ac094be298984c2690cf0f07e080bccee2a48258`.
A bytewise comparison found exactly two changes, both in SC2.COM. The
previous image is preserved as `verified/APPS-132.DSK`. No card was modified.

## FEAT-06 — HDMI text color plan

Added the plan to `docs/feature-plan.md` and linked it from the base
roadmap and handoff. The plan specifies `TERM COLOR WHITE|AMBER|GREEN`,
a `[console]` boot default in `CPM.INI`, framebuffer redraw and attribute
semantics, and host, QEMU and Pi acceptance. `git diff --check` passed.
This is a documentation change. Implementation and runtime tests are
pending.

### FEAT-06 implementation

Added console color configuration, the numbered color service at BIOS
`0x109`, and live selection through `TERM COLOR`. The display redraws
using the current palette while retaining the existing terminal state.
The Pi renderer uses the mailbox pixel order and the firmware swap
flag. Release staging adds `color=WHITE`. Version 1 terminal kits still
verify.

`make -j6 test qemu-terminal qemu-native qemu-ccp` passed. QEMU compared
normal text, bold, underline, reverse video, hidden text, black
background and cursor pixels for all three palettes. It exercised RGB
at 80×24 and BGR at 80×25. The snapshots in `build/terminal-*.ppm`
matched the same glyph masks across palette switches. UART tested all
three boot colors, invalid selections, duplicate configuration and
color retention across each terminal personality without emitting
palette escape sequences.

`make release`, `make verify`, `make qemu-release`, `make qemu-storage`
and `make qemu-z80` passed. The staged kit
`cpm-arm-local-p10-052861354ff2-22bb0fd51898` switched to amber and
restored the configured white after a cold boot. The release test also
waits for ED's full quit prompt, including its trailing space.
Physical HDMI display and serial-only acceptance on Raspberry Pi remain
pending.

### BUG-06 — Amber rendered light blue

The preceding kit reproduced the report in QEMU on a blue-first
framebuffer with the firmware boot hint `bcm2708_fb.fbswap=1`. Its
amber sample was RGB (48, 150, 224). The Pi renderer now gives that hint
precedence for Circle's legacy framebuffer allocation, uses the mailbox
as a fallback, and supports the explicit `fborder=rgb` and
`fborder=bgr` boot overrides.

`make -j6 test qemu-terminal release` and `make verify` passed. The
corrected firmware-hint and override cases both produced RGB
(224, 150, 48). The staged kit is
`cpm-arm-local-p10-75fea9bd795f-1191a47de95a`. The affected physical Pi
still needs confirmation. No SD card was changed.

### BUG-07 — MBASIC-80 filenames

Logged the user's MBASIC-80 `SAVE "hello"` report in `docs/bugs.md` and
added the reference comparison to the handoff. A small original COM
probe called BDOS MAKE and CLOSE with the FCB name `hello   BAS`.
QEMU on `p10-75fea9bd795f` and Digital Research CP/M 2.2 under CPMemu
both wrote the same raw directory name. CP/M-ARM `DIR` showed the original
case. Logs are `build/fcb-case-arm.log` and `build/fcb-case-cpm22.log`.
`git diff --check` passed. The reported MBASIC edition remains to be
tested. No filename behavior was changed.

### BUG-07 follow-up — Native BASIC lookup

Updated the bug report and handoff after the user confirmed MBASIC
reopens its file and native BASIC reports `File not found`. Ran the
local `basic-case.py` probe against a disposable QEMU card with an ASCII
`hello.BAS` entry and an uppercase control. Native BASIC failed both
mixed-case load attempts and the uppercase stem without an extension.
It opened the uppercase file when given a complete name and ran its
marker program. The transcript is
`build-local/wordstar-compare/basic-case.uart`. The MBASIC edition and
the format of the user's saved file remain to be verified.

### BUG-08 — WordStar scroll comparison

Updated this record, `docs/bugs.md` and `docs/handoff.md`. Booted
Digital Research CP/M 2.2 in CPMemu at
`13ab76ce9c9d675b71132bd7c0b8ceb479c8efd0` inside a Debian 13
AArch64 QEMU `virt` VM. Ran the same private WordStar 3.30 files and
`MACHINES.TXT` on CP/M-ARM QEMU raspi3b with the staged
`p10-75fea9bd795f-1191a47de95a` kit. The local
`capture-paced.py vm D` and `capture-paced.py 24 D` runs matched
screen text and cursor positions at all 14 document-mode checkpoints.
Repeating the same commands with `N` matched all 14 non-document
checkpoints as well.
Replaying the UART streams into the firmware terminal model and pyte
0.8.2 also matched text and cursor positions. The separate
`capture-hdmi.py 24 D` run captured QEMU framebuffers at six points
during scrolling and paging. Occupied cells in the final four columns
of the editing area agreed with the UART model in all six captures.
Captures and fixture extracts are under
`build-local/wordstar-compare/`.

Both systems handled the VT100 arrow sequences identically with this
WordStar mapping. The open bug is the reported scroll rendering on the
physical Pi. The affected Pi viewport, build ID and settings are still
pending. `git diff --check` passed. No application binary, system code
or physical SD card was changed.

### BUG-09 — MicroEMACS overwrite error

Logged the report in `docs/bugs.md` and added a follow-up in
`docs/handoff.md`. Ran `tools/qemu_microemacs.py`'s `basic` case
at VT102 80×24 and `faults` case with `backup` on disposable cards
under QEMU build `p10-75fea9bd795f`. Normal overwrites and cold reopen
passed. The backup case displayed `Cannot write C:NOTE.TXT: CP/M I/O
error`, retained the modified buffer, and preserved the disk image.
See `build/microemacs-vt102-uart.log` and
`build/microemacs-backup-uart.log`. Confirm the exact diagnostic
and backup state on the affected disk. No source code or physical
SD card was changed. `git diff --check` passed.

### CLIB — fgets end-of-file handling

Updated `sdk/files.c` so a read error returns null and immediate EOF
leaves the destination unchanged. Documented the existing one-byte
buffer behavior in `sdk/README.md` and updated the handoff. A temporary
Clang harness with address and undefined behavior sanitizers passed
the bounds, newline, binary byte, EOF and injected read-error checks.
`make qemu-sdk` and `git diff --check` passed. Physical Pi validation
was not run.

### CLIB — atoi range handling

Updated `sdk/number.c` and documented the behavior in `sdk/README.md`
and the handoff. `atoi` checks the signed 32-bit range using
`strtoll` before narrowing. A temporary AArch32 probe linked with
`arm-none-eabi-gcc`, `ld` and the rebuilt `CLIB.A` ran under QEMU and
passed all 12 cases, including prefix parsing, both bounds and both
overflow directions. The transcript is `build/sdk-atoi-uart.log`.
`make qemu-sdk` and `git diff --check` passed. Physical Pi validation
was not run.

### CLIB — Numeric, string, stream and heap review

Added `sdk/float.c` with shared binary64 `strtod` and `atof`, wired
it into the GNU and TinyCC SDK builds, and removed TinyCC's private
`strtod`. Corrected negative overflow in the unsigned conversions
and preserved the initial zero when a hexadecimal prefix lacks a
digit. Tested the existing heapsort across both odd and even lengths.

Extended `sdk/strings.c` and the public headers with bounded copy and
append functions, string duplication, character-set searches, C
locale collation, KMP substring search and messages for existing
CLIB error codes. The staging build continues to identify SDK
archives by version and content. `CPM_STDLIB_VERSION` identifies
the API revision.

Updated `sdk/files.c` and `sdk/start.c` to preserve stream write
errors through cleanup, report invalid transfer sizes before I/O,
and report media sync errors. Tests cover rejected names, exhausted
and reused stream slots, record-boundary I/O and EOF. The allocator
uses the stack boundary shared with the loader and exposes live
payload capacity alongside its reserved high-water mark.

Added `tests/sdk/clib.c`, expanded `tests/sdk/streams.c`, and
updated `tools/qemu_sdk.py` to link and exercise both programs
against the original archive and the one rebuilt on the CCP. A
host differential check matched the system libc on 20,056
floating-point conversions and Python's search on 5,000 substring
cases. `make qemu-sdk qemu-basic qemu-microemacs` passed on
`p10-e2f5a192dbfd`. The SDK archive was staged as
`cpm-arm-sdk-v1-59146a92fa33`. `git diff --check` passed.
Physical Pi validation is pending.

### CLIB — Formatted output

Updated `sdk/format.c` and the public stdio header. Bounded string
precision now limits reads as well as output. Buffer truncation
preserves the full return count. Large fields are checked against
the signed return range and truncated padding is counted without
printing it. Added diagnostics for invalid arguments, malformed and
unsupported directives, and count overflow. Stream errors retain
their original diagnostic. Fixed promoted integer lengths and
alternate-form octal precision.

Expanded `tests/sdk/clib.c` and `tools/qemu_sdk.py` so the new cases
run with both the GNU-built archive and the archive rebuilt in CP/M.
A temporary Clang sanitizer harness passed boundary cases and
4,704 comparisons with host libc. An ARM GCC negative compile check
diagnosed a mismatched literal format argument.
`make qemu-sdk qemu-basic qemu-microemacs qemu-games` passed. Physical Pi
validation is pending.

### CLIB — Startup and BDOS entry validation

Updated `sdk/start.c` to validate the fixed base-page address and
check the loaded BDOS entry before calling the runtime services or
reading the command tail. The address is shared with the native
image definitions. Added explicit argument-buffer checks, made
`argv[0]` writable and validated `_bdos` function numbers while
preserving the 32-bit parameter. The sync wrapper maps the media sync error
string to the stdio return convention. Exit closes streams, syncs
and invokes BDOS 0 using the documented CCP return path.

Added `tests/sdk/startup.c` and wired it into the SDK QEMU test to
exercise startup validation, quoted arguments, the 30-argument
limit, a successful sync and return to the prompt after a nonzero
`main` return. A temporary Clang sanitizer harness exercised a
127-byte tail, attempted buffer overflow, missing BDOS entry,
failed sync and preservation of the full BDOS parameter.
`make qemu-sdk qemu-basic qemu-microemacs qemu-games` and
`git diff --check` passed. Physical Pi validation is pending.

### CLIB — Shared runtime configuration and initialization

Added `sdk/runtime.h` for private runtime declarations, stream
capacity and heap alignment. SDK file I/O now uses the generated disk
image bound and checks record-size agreement at compile time. Updated
the Makefile and SDK staging so the GNU and CCP build paths use the
same geometry.

Startup publishes BDOS readiness after preparing the command tail.
Disk and console entry points fail with `EIO` before startup.
Heap allocation and buffer-only formatting work once CRT0 has
prepared application memory. Stream storage remains static and each
formatter call keeps its own output state.

The shared ARM utility code now returns distinct drive and temporary
file results. The SDK maps those results to `errno` and the existing
utility commands retain their operator diagnostics. Extended
`tests/sdk/streams.c` for unavailable and read-only drives, reserved
names and temporary-file collisions. Added a pre-start probe using
`tests/sdk/preinit.s` and `tests/sdk/startup.c`. The SDK test rebuilds
the archive in a different member order and verifies both native
and host linking. `make test qemu-sdk qemu-basic qemu-microemacs
qemu-utilities` passed, followed by a `make qemu-sdk` run that verified
the reordered archive. The SDK's packaged file runtime compiled using
its staged headers. `git diff --check` passed. Physical Pi validation
is pending.

### CLIB — Standard C and POSIX parity

Added `sdk/locale.c`, `locale.h` and `ctype.h` with C and POSIX
locale selection, numeric conventions and ASCII character operations.
Staged the headers with the standalone and SD SDKs and incremented
the CLIB API revision. The runtime maps every exposed errno to a
C-locale diagnostic and provides `perror`. Formatted counts that
exceed the signed return type report `EOVERFLOW`, and writes to
read-only drives report `EROFS`. BASIC retains its operator-facing
diagnostics. Fixed text-mode `fputc` to convert its argument to an
unsigned byte before checking for a newline.

Added `tests/sdk/parity.c` and integrated it into `make qemu-sdk`.
The same probe exercises formatting, allocation and failure,
stream lifecycle and EOF, conversion and classification of every
byte and EOF. The test compares the host libc with the GNU-built
archive and the archive rebuilt inside CP/M. It can also compare
C-locale error text with a glibc reference transcript.

`make qemu-sdk qemu-basic qemu-microemacs qemu-games` passed.
The parity probe also ran in a Debian 13 AArch64 QEMU VM linked
against glibc. Its transcript is `build/sdk-glibc-parity.log`.
`CPM_GLIBC_REFERENCE="$PWD/build/sdk-glibc-parity.log" make qemu-sdk`
matched the glibc behavior and all 16 diagnostic lines, on both
CLIB builds. `make release verify` passed, and `cpmls` found
`CTYPE.H` and `LOCALE.H` on the staged system disk.
`git diff --check` passed. Physical Pi validation is pending.

### CLIB — Floating formatted output and scanning

Added `vprintf` and binary64 floating-point output to the existing
formatter. `sdk/fmtfloat.c` rounds exact decimal digits and hexadecimal
mantissas to nearest with ties to even. Width, precision and truncated
output counts share the existing formatter. `sdk/scan.c` adds
`scanf`, `fscanf`, `sscanf` and the corresponding variadic interfaces.
Shared float parsing rounds `strtof` directly to binary32 and handles
binary64 `strtod` and `strtold`. TinyCC uses those same functions.

Updated the SDK build, staged sources and public headers. Extended
the libc parity probe to compare floating formatting, scanning,
file lookahead and interactive console input. Split the on-target
archive rebuild into commands within the CCP tail limit.
The probe matched macOS libc and glibc in the Debian QEMU VM,
including the direct binary32 rounding case. A temporary host
check covered 7,000 float outputs against host libc or exact
rational rounding; macOS differs on some hexadecimal ties and
on signed NaN display. The binary32 and binary64 conversion checks
matched the host on 12,008 inputs and end pointers. A Clang sanitizer
probe passed width, lookahead, EOF and token growth cases.
`make qemu-sdk qemu-basic qemu-microemacs qemu-games` passed with the
glibc parity reference. `make qemu-sdk release verify` passed again
with the final scanner build, and `git diff --check` passed.
Physical Pi validation is pending.

### CLIB — Console scanf echo

The temperature program needed `scanf("%f", &c)` to write to the
`float` variable. Separately, the previous console scanner read single
keys without echo. Updated `sdk/scan.c` and `sdk/files.c` so console
scans read from the echoing BDOS 10 line editor and preserve unconsumed
bytes for subsequent stdio reads. File and string scans keep their
existing input paths. Frotz and other raw `getchar` users retain
single-key input when no scanned line is pending.

Extended the SDK parity test to check that typed digits echo before
Enter, `100` converts to `212.000000`, Backspace edits the input,
nonnumeric input fails cleanly, and a subsequent `getchar` can
consume the buffered newline. The changes are statically linked.
Programs need to be relinked with the updated archive.
`make qemu-sdk qemu-games release verify` passed. The SDK test
passed with both the packaged archive and the archive rebuilt
on the CCP. The release kit is
`cpm-arm-local-p10-55938d4247f5-6d2eef7f7cf2`. An ARM GCC format
check rejected the missing address operator and accepted the
corrected call. `git diff --check` passed. Physical Pi validation
is pending.
