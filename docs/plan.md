# CP/M-ARM | First ten Codex tasks

**Milestone 1** — A Raspberry Pi 3B or 3B+ cold-boots from microSD directly into a 32-bit CP/M system. At the HDMI display, a USB keyboard operator can list four drives, read a file, run a native ARM program, edit a file and copy it to another drive. The copy survives power loss after a completed flush. Linux is absent from the target.

## Working agreement for Codex

Execute one numbered task at a time. Read the repository instructions and inspect existing work first. Keep each change independently reviewable. For each task record the changed files, exact build and test commands, results and remaining hardware checks in docs/progress.md. Retain earlier tests. Mark unrun Pi checks pending and continue independent host work. Only a physical Pi run closes the milestone.

Use the proposed Circle and CP/M-M3 baseline. Keep Circle types in the Pi adapter and expose C interfaces to the CP/M core. Keep FAT32 access below the virtual drive interface. CP/M owns directories and files inside each image. Reserve the native .ARM suffix and leave .COM for a subsequent Z80 compatibility milestone.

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

## 05 — Mount the images and implement record I/O

Mount FAT32 using Circle and FatFs. Parse CPM.INI and open fixed-size images. Use the same record interface with host files and Pi storage. For zero-based coordinates use offset = (track × 128 + record) × 128. Convert BIOS numbering once at the boundary. Implement bounds checks, read-only mode, flush and meaningful error returns. Never auto-format a failed mount.

**Pass** — Test the first and last records, track crossings, adjacent record preservation, flush and reopen, a truncated image and a write-protected disk. Missing A must produce a diagnostic. Missing B–D must leave A usable. Verify the Pi reads the same fixture bytes as the host.

## 06 — Port the BIOS and establish the memory map

Connect the actual CP/M-M3 BIOS entry points to console and drive services. Implement drive selection, track, sector, DMA buffer, read, write, cold boot and warm boot. Replace Cortex-M startup and exception assumptions with Pi-compatible interfaces. Reserve a contiguous 16 MiB transient program area (TPA) and document its addresses from the linker map. Exclude kernel, heap, stacks, framebuffer and device buffers.

**Pass** — Link-time or startup checks reject overlapping regions. A BIOS-level test selects each drive, reads its marker directory data and writes a scratch record through DMA. Verify invalid drive and out-of-range accesses fail without modifying other data.

## 07 — Start BDOS and the real command processor

Initialise the CP/M disk and console services, select user 0 and drive A, then enter the command processor. Use the port's BDOS for directory searches and sequential reads. Bring up DIR and TYPE. Implement warm boot so the prompt returns without resetting the board.

**Pass** — Capture a transcript of A>, DIR, TYPE README.TXT, B:, DIR and A:. Compare filenames with the independent host listings. Test a missing file, an unknown command and a warm boot. Change the fixture and repeat to prove output comes from disk.

## 08 — Run a native ARM transient program

Document the application ABI, including instruction state, entry point, stack, command tail, BDOS calls and return path. Reuse compatible loader conventions where possible. For the first program use a fixed TPA load address and a checked .ARM header. Build HELLO.ARM with a minimal startup stub. Load through BDOS, validate bounds and entry alignment, synchronise instruction and data caches as required, then execute.

**Pass** — HELLO DAVID prints the supplied argument through BDOS and returns to A> twice. A malformed header, an oversized payload and an invalid entry point each return an error without executing. Verify a .COM file cannot enter the native loader.

## 09 — Deliver file copying and editing

Port PIP and ED from compatible sources identified in task 01, or implement and document the minimum compatible command subsets needed for this demonstration. Build them as native utilities. Support creating, saving and reopening a text file and copying it between drives. Flush writes on successful save and provide a way to confirm media sync.

**Pass** — Use ED to create C:NOTE.TXT containing a unique line. Run PIP D:NOTE.TXT=C:NOTE.TXT and TYPE D:NOTE.TXT. Verify the original and copy independently. Exercise a full destination and a read-only drive. Both failures must preserve the source and report an error.

## 10 — Package and verify the bootable system

Add make release to assemble a versioned SD-card directory, checksums, configuration, populated images, source notices and installation instructions. Keep restricted components out of redistributed bundles and supply local assembly instructions where needed. Add make verify to run host checks against the staged release. Use a spare card and preserve existing user images.

**Pass** — Boot a freshly staged card with HDMI and USB. Repeat tasks 07–09, wait for confirmed sync, power off and cold-boot again. TYPE D:NOTE.TXT must display the unique line. Record board model, build ID, image hashes and transcript. Repeat the boot with serial only. Record any pending checks explicitly.

## Next milestone

Add a Z80 execution environment with separate 64 KiB guest memory, CP/M-80 BDOS translation and .COM loading. Use a small console program and a cross-drive file test before testing larger applications. Additional drives, RAM disk, terminal emulation and networking can follow.

## Starting references

- [Circle build instructions](https://github.com/rsta2/circle)
- [Circle boot files](https://github.com/rsta2/circle/blob/master/boot/README)
- [CP/M-M3 source candidate](https://github.com/johnsonjh/cpm-m3)
