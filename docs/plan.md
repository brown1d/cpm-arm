# CP/M-ARM | First ten Codex tasks

**Milestone 1** — A Raspberry Pi 3B or 3B+ cold-boots from microSD directly into a 32-bit CP/M system. At the HDMI display, a USB keyboard operator can list four drives, read a file, run a native ARM program, edit a file and copy it to another drive. The copy survives power loss after a completed flush. Trace the Digital Research-derived BDOS and CCP, show native ARM assembly invoking classic numbered BDOS and BIOS services, and compare the results against CP/M-80 and CP/M-68K reference systems.

The goal is a native 32-bit ARM port of CP/M descended from Digital Research CP/M-68K through CP/M-M3. The port will run the BDOS, CCP and ARM applications directly on Raspberry Pi hardware without Linux. CP/M-80 guest compatibility is a later milestone. At console bring-up the BDOS and CCP are pending, and no native BDOS assembly examples have run.

## Working agreement for Codex

Execute one numbered task at a time. Read the repository instructions and inspect existing work first. Keep each change independently reviewable. For each task record the changed files, exact build and test commands, results and remaining hardware checks in docs/progress.md. Retain earlier tests. Mark unrun Pi checks pending and continue independent host work. Only a physical Pi run closes the milestone.

Use the proposed Circle and CP/M-M3 baseline. Keep Circle types in the Pi adapter and expose C interfaces to the CP/M core. Keep FAT32 access below the virtual drive interface. CP/M owns directories and files inside each image. Reserve the native .ARM suffix and leave .COM for a subsequent Z80 compatibility milestone.

### Compatibility contract

Use CP/M-80 2.2 (Z80) and CP/M-68K 1.x as independent reference systems. Target the documented common BDOS function numbers and semantics, CP/M file control blocks (FCBs), 128-byte logical records, directory/extent handling, user areas and numbered BIOS operations. Account explicitly for different register conventions, byte order, pointer sizes, version identifiers and architecture-specific calls. Preserve the CP/M-M3 base-page BDOS entry convention for native ARM applications, subject to verification in phase 08. Do not claim instruction-level or binary compatibility with a different CPU.

[Compatibility specification, assembly examples and test matrix](compatibility.md) is part of this roadmap. Run reference programs on genuine CP/M systems or emulators hosting the original operating systems, not just a mock BDOS. Record reference OS, version, emulator/hardware, assembler version, command, transcript and disk evidence. Keep external reference dependencies separate from the ordinary offline ARM build. No guest CPU emulator is required on the Pi for milestone 1.

## 01 — Establish the build and audit the port

Create platform/pi3, cpm, bios, apps, tools, tests and docs as needed. Pin Circle, the CP/M-M3 source and the GNU Arm Embedded toolchain. Record origins, licences and redistribution limits. Identify the actual CCP, BDOS, BIOS, executable loader, utility sources and Cortex-M3-specific startup, exception and assembly dependencies. Document replacement points and missing utility sources before integration.

**Pass** — From a fresh checkout, make doctor reports the tool versions and revisions, make test runs a host smoke test, and make kernel cross-builds a minimal Circle target with RASPPI=3 and AARCH=32. Inspect the ELF header and link map.

## 02 — Boot the board and capture failures

Implement make bootdir to stage matching Pi firmware, config.txt and the kernel in a disposable FAT32 directory. Set arm_64bit=0 and match the kernel setting to the actual output filename. Initialise serial diagnostics before higher-level services. Log build ID, board, memory and startup failures. Document UART selection and capture settings for the Pi 3.

**Pass** — A host check rejects missing boot files or a mismatched kernel name. A cold boot prints the build ID and READY over UART without an operating system on the card.

## 03 — Build the console interface

Implement status, blocking input and character output through a C interface. Add HDMI text output and USB keyboard input with UART fallback. Cover CR/LF, backspace, Ctrl-C, key repeats and scrolling. Keep diagnostic logs separate from application output.

**Pass** — Feed scripted input to a host test and verify the character stream. On the Pi, type and correct a line, scroll past one screen and repeat with only the serial console. Use an echo test until the CCP is integrated.

## 04 — Define the disk format and create fixtures

Use one geometry definition to generate the CP/M disk parameter block and cpmtools diskdefs. Start with 8 MiB per image, 512 tracks, 128 logical records per track, 128 bytes per record, 4 KiB allocation blocks, 1,024 directory entries and zero reserved tracks. Verify the selected core's directory and extent conventions. Generate four images under /DISKS and a CPM.INI mapping A to SYSTEM.DSK, B to APPS.DSK, C to USER.DSK and D to DEV.DSK. Seed A with README.TXT and each drive with a unique marker.

**Pass** — make disks creates four 8,388,608-byte images. An independent cpmtools listing and extraction verifies each marker and README content. Round-trip a multi-extent file and check its logical contents.

**Compatibility** — Document the equivalent geometry and extent/allocation conventions for CP/M-80 and CP/M-68K. Use cpmtools to list and extract the fixtures on macOS and Linux. Move the same raw image between the environments in both directions, add a file in each environment, and verify the other environment can recover its exact bytes. Include a multi-extent file that crosses an extent-number rollover and uses 16-bit allocation entries. Document the equivalent geometry for historical CP/M-80 and CP/M-68K systems and use mutually supported media for their phase 08 round-trip.

## 05 — Mount the images and implement record I/O

Mount FAT32 using Circle and FatFs. Parse CPM.INI and open fixed-size images. Use the same record interface with host files and Pi storage. For zero-based coordinates use offset = (track × 128 + record) × 128. Convert BIOS numbering once at the boundary. Implement bounds checks, read-only mode, flush and meaningful error returns. Never auto-format a failed mount.

**Pass** — Test the first and last records, track crossings, adjacent record preservation, flush and reopen, a truncated image and a write-protected disk. Missing A must produce a diagnostic. Missing B–D must leave A usable. Verify the Pi reads the same fixture bytes as the host.

## 06 — Port the BIOS and establish the memory map

Connect the actual CP/M-M3 BIOS entry points to console and drive services. Implement drive selection, track, sector, DMA buffer, read, write, cold boot and warm boot. Replace Cortex-M startup and exception assumptions with Pi-compatible interfaces. Reserve a contiguous 16 MiB transient program area (TPA) and document its addresses from the linker map. Exclude kernel, heap, stacks, framebuffer and device buffers.

**Pass** — Link-time or startup checks reject overlapping regions. A BIOS-level test selects each drive, reads its marker directory data and writes a scratch record through DMA. Verify invalid drive and out-of-range accesses fail without modifying other data.

**Compatibility** — Publish the CP/M-M3 BIOS function numbers, inputs, results, side effects and implementation status, with a mapping to the CP/M-80 jump table and CP/M-68K BIOS. Test console status, input and output, drive selection, track, sector and DMA setup, record reads and writes, sector translation and errors through the numbered dispatch entry point. Define and verify the 10-byte packed direct-BIOS parameter block for BDOS 50 before exposing it to applications in phase 07.

## 07 — Start BDOS and the real command processor

Initialise the CP/M disk and console services, select user 0 and drive A, then enter the command processor. Use the port's BDOS for directory searches and sequential reads. Bring up DIR and TYPE. Implement warm boot so the prompt returns without resetting the board.

**Pass** — Capture a transcript of A>, DIR, TYPE README.TXT, B:, DIR and A:. Compare filenames with the independent host listings. Test a missing file, an unknown command and a warm boot. Change the fixture and repeat to prove output comes from disk.

**Compatibility** — Test the actual BDOS dispatcher for the shared console, version, file/FCB, DMA, drive and user-area operations in [the matrix](compatibility.md). Test BDOS 50 against numbered BIOS services, including CONOUT. Cite Digital Research's CP/M-68K documentation by revision and section for function numbers, FCB behavior, return values and CCP commands. Verify status codes, EOF, missing files and boundary records against those expectations and the reference programs. Record the ARM version identifier, other architecture-specific differences, CP/M-M3 extensions and Digital Research source lineage.

## 08 — Run a native ARM transient program

Document the application ABI, including instruction state, entry point, stack, command tail, BDOS calls and return path. Preserve the CP/M-M3 base-page convention: on entry R0 points to the 256-byte base page, with the BDOS callable pointer at offset 0x28; calls pass function in R0, parameter in R1 and return in R0. Verify the structure, alignment and ARM/Thumb interworking with compile-time assertions and execution tests. Include the default FCBs, command tail/DMA, and packed BIOS parameter block. An optional SVC interface is not required. Reuse compatible loader conventions where possible. For the first program use a fixed TPA load address and a checked .ARM header. Build HELLO.ARM with a minimal startup stub. Load through BDOS, validate bounds and entry alignment, synchronise instruction and data caches as required, then execute.

**Pass** — HELLO DAVID prints the supplied argument through BDOS and returns to A> twice. A malformed header, an oversized payload and an invalid entry point each return an error without executing. Verify a .COM file cannot enter the native loader.

**Compatibility** — Deliver separate original assembly implementations for Z80, 68000 and ARM using the same numbered BDOS functions (start with the HELLO and BIOSTEST examples in [compatibility.md](compatibility.md)). Build and run the test suite on actual CP/M-80, CP/M-68K and native CP/M-ARM (QEMU first, Pi in phase 10). Compare the output, return codes, FCB/record contents and warm-boot behavior, allowing only documented platform differences. Add automated ARM regression tests alongside existing host/QEMU checks, plus a reproducible external-reference test procedure. Create a file on CP/M-80, read/modify it on CP/M-ARM, read it on CP/M-68K, and independently verify it with cpmtools. Use a mutually supported geometry and flush/unmount between systems. Publish the native ARM ABI in the repository and record toolchains, reference versions and the execution environment for each case. Mark unavailable reference environments as pending.

## 09 — Deliver file copying and editing

Port PIP and ED from compatible sources identified in task 01, or implement and document the minimum compatible command subsets needed for this demonstration. Build them as native utilities. Support creating, saving and reopening a text file and copying it between drives. Flush writes on successful save and provide a way to confirm media sync.

**Pass** — Use ED to create C:NOTE.TXT containing a unique line. Run PIP D:NOTE.TXT=C:NOTE.TXT and TYPE D:NOTE.TXT. Verify the original and copy independently. Exercise a full destination and a read-only drive. Both failures must preserve the source and report an error.

**Compatibility** — Prefer recompiling the audited Digital Research utility sources where feasible and permitted. Record original source revisions, ARM-specific adaptations and any commands implemented as substitutes. Run the ports and compare demonstrated workflows and resulting file records against the reference systems. Document the executed cases and any behavioral gaps in replacements.

## 10 — Package and verify the bootable system

Add make release to assemble a versioned SD-card directory, checksums, configuration, populated images, source notices and installation instructions. Keep restricted components out of redistributed bundles and supply local assembly instructions where needed. Add make verify to run host checks against the staged release. Use a spare card and preserve existing user images.

**Pass** — Boot a freshly staged card with HDMI and USB. Repeat tasks 07–09, wait for confirmed sync, power off and cold-boot again. TYPE D:NOTE.TXT must display the unique line. Record board model, build ID, image hashes and transcript. Repeat the boot with serial only. Record any pending checks explicitly.

**Compatibility** — Include the published ARM ABI, assembly source examples, reproducible test instructions, and completed per-function/test compatibility matrix in the release documentation. Re-run the native assembly suite on the physical Pi and retain transcripts and independently verified disk contents. The matrix covers disk exchange, numbered BIOS functions, BDOS and CCP behavior, the ARM ABI and assembly suite, and ED/PIP; include build ID, reference version, test environment and evidence for each row. Distinguish pass, fail, unsupported and unrun results for reference, QEMU ARM and physical Pi runs.

## Next milestone

Phases 11–13 deliver [ASARM, LOARM and ARARM](native-tools.md), verified on QEMU and against GNU Arm binutils. Phases 14–18 deliver [SIZEARM, RELOC, resident DDT-ARM, CLIB and TinyCC](development.md). Physical Pi acceptance and compiler self-hosting remain pending. [Native development tools roadmap](native-tools-plan.md)

The guest compatibility track adds a Z80 execution environment with separate 64 KiB guest memory, CP/M-80 BDOS translation and .COM loading. Begin with a console program and cross-drive file test, then compare the same unmodified assembly binaries against the independent CP/M-80 reference. The [FEAT-05 plan](z80-plan.md) specifies direct .COM dispatch from the CCP and translation to the native BIOS and BDOS. A native 68000 guest execution environment and its binary tests may follow separately.

## Additional features

Use the applicable CP/M BIOS and BDOS calling conventions for custom
hardware and virtual devices. Keep transport and platform details behind
the BIOS. Where CP/M variants assign different meanings to a function
number, preserve the existing CP/M-M3 interface and use an explicit
compatibility mapping for the other variant.

[Feature roadmap](feature-plan.md): FEAT-01 (configurable multi-emulation console, default 80x25), FEAT-02 (resident break monitor and disk swapping), FEAT-03 (hot-pluggable USB disk images), [FEAT-04 (network, clock and auxiliary TCP)](network-plan.md), [FEAT-05 (CP/M-80 applications)](z80-plan.md), and [FEAT-06 (HDMI text colors)](feature-plan.md#feat-06--switchable-hdmi-text-colors). These are independently reviewable feature workstreams alongside the native development tools.

## Optional add-ons

The [add-on roadmap](addon-plan.md) covers ADDON-01 for native Frotz and Zork on E:, ADDON-02 for native MicroEMACS on B:, [ADDON-02A for native Kermit file transfers over UART](addon-plan.md#addon-02a--kermit-file-transfers-over-uart), and [ADDON-02B for native Microsoft BASIC](addon-plan.md#addon-02b--native-microsoft-basic). ADDON-02C ships the first [native BASIC interpreter](basic.md). PIP uses the auxiliary UART transfer profile planned for Kermit, with future [monitor routing](feature-plan.md#auxiliary-transport-routing).

## Defect tracking

[Bug register](bugs.md) tracks open defects independently of numbered tasks and features.

## Starting references

- [Circle build instructions](https://github.com/rsta2/circle)
- [Circle boot files](https://github.com/rsta2/circle/blob/master/boot/README)
- [CP/M-M3 source candidate](https://github.com/johnsonjh/cpm-m3)
