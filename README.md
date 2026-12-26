# CP/M-ARM | Raspberry Pi 3 bring-up

CP/M-ARM is being developed as a native 32-bit ARM port of CP/M for bare-metal Raspberry Pi 3, descended from Digital Research CP/M-68K through CP/M-M3. The current kernel boots Circle in AArch32, mounts FAT32 disk images, initializes the numbered CP/M-M3 BIOS, and starts a temporary echo console. The BIOS exposes a reserved 16 MiB TPA. BDOS, CCP and native application execution are upcoming phases. [BIOS and memory map](docs/compatibility.md#bios-interface)

## Rebuild and run

Use arm-none-eabi-gcc and arm-none-eabi-g++ **16.2.0**. Both are checked before compilation. On Apple Silicon, Homebrew's arm-none-eabi-gcc formula supplies both drivers. Check the installed versions with -dumpfullversion. If switching from a previous checkout run make clean first. The historical prebuilt/ directory retains the original GCC 14.2.1 reference. Use build/boot for the 16.2.0 build.

The build uses Python 3.12 or newer, GNU Make, patch, and Arm binutils. Host tests also use the native C compiler. On macOS, the QEMU stub uses Apple Clang from the Xcode Command Line Tools and GNU objcopy from Homebrew's binutils formula. On Linux it uses aarch64-linux-gnu-as and aarch64-linux-gnu-objcopy. Install QEMU with the raspi3b machine available. Circle and firmware are bundled.

    make doctor
    make -j4 kernel
    make bootdir
    make test
    make qemu

The QEMU tests select raspi3b under qemu-system-aarch64. The EL3 stub parks secondary CPUs and enters AArch32 supervisor mode at 0x8000. `make qemu` runs two separate tests. `make qemu-boot` checks the build ID, Circle banner, board, memory and READY. `make qemu-console` waits for the echo banner, sends scripted serial input and compares the returned bytes. The transcripts are build/uart.log and build/console-uart.log. A signal 15 shutdown message is expected. QEMU bypasses the VideoCore firmware boot. The stub is excluded from the Pi card.

Run `make qemu-interactive` from a terminal to try the UART console. At `Echo console`, type a line, correct it with Backspace, press Enter, and try Ctrl-C. To exit QEMU, press Ctrl-A followed by X. The echo example accepts up to 63 printable characters per line and ignores other control characters. The C console API in bios/console.h reports input status, reads bytes, and writes bytes. It normalizes CR, LF and CRLF to CR and DEL to backspace. Output bytes pass through as supplied.

Use make check to inspect the staged files without regenerating them. make clean removes generated build outputs. Optional make audit retrieves the checksum-pinned CP/M-M3 archive from GitHub and verifies the source inventory. It can also use a locally supplied vendor/cpm-m3.tgz. See docs/progress.md.

## CP/M disk fixtures

Run `make disks` to generate four raw 8 MiB images in `build/disks/DISKS` and their drive map in `build/disks/CPM.INI`. Copy the `DISKS` directory and `CPM.INI` to the root of the FAT32 card alongside the boot files. The generator preserves differing existing files. Use a copy of an image for write tests and keep working disks outside the disposable build tree.

The card's `CPM.INI` uses a `[drives]` section with entries such as `A=/DISKS/SYSTEM.DSK`. It accepts blank lines, full-line comments starting with `#` or `;`, and whitespace around assignments. Use absolute FAT paths, one distinct image per drive. The system image on A is required. If B, C or D fails to open or is absent, the available drives remain accessible. A FAT read-only file attribute prevents writes to that image.

The shared C API in `bios/record_disk.h` reads and writes exactly one 128-byte record at a time. It uses zero-based drive, track and record numbers. The CP/M-M3 translation path already uses zero-based sectors with an identity table. Call the flush operation before reporting saved data. Keep each mounted image under one owner's control.

Run `make qemu-storage` with GNU mtools on PATH or in `deps/mtools/bin`. It attaches disposable SD images and compares the kernel's four-record fingerprints against host reads, including a track crossing and the last record. It also checks missing A, an optional truncated image, a read-only image and FAT16 rejection. It verifies that startup leaves each test card byte-identical. The transcripts are `build/storage-*-uart.log`.

Run `make check-disks` with cpmtools on PATH or in `deps/cpmtools/bin`. The check lists and extracts all five seed files and verifies a multi-extent binary round-trip on a scratch copy. The tested macOS and Linux builds use upstream cpmtools 2.23 with its POSIX device backend. The generated `build/disks/diskdefs` lets cpmtools identify the format as `cpm-arm`. Run the tools from that directory because cpmtools reads the local diskdefs file. The generated `disk_geometry.h` contains the constants and initializer for the CP/M-M3 disk parameter block.

For cross-host testing, copy a scratch image and `diskdefs` into a working directory on each host. On the first host, use `cpmcp -f cpm-arm exchange.dsk source.bin 0:SOURCE.BIN`. Move the raw image to the second host, use `cpmls -f cpm-arm exchange.dsk` and `cpmcp -f cpm-arm exchange.dsk 0:SOURCE.BIN extracted.bin`, then compare the two binaries. Add a second binary there and return the image for the reciprocal check. Use binary files whose sizes are multiples of 128 bytes so the comparison covers exactly the same CP/M records. See [the compatibility plan](docs/compatibility.md) for the later reference-system tests.

## Physical Pi 3B or 3B+ check

Copy the contents of build/boot to the root of a spare FAT32 microSD card. Use the files directly, without a parent boot folder. Power off before connecting a 3.3 V TTL USB serial adapter. Connect GPIO14 TX (physical pin 8) to adapter RX, GPIO15 RX (pin 10) to adapter TX, and common ground (pin 6). Leave adapter power disconnected. Use UART0 PL011 at 115200 baud, 8N1, with no flow control. Disable local echo in the serial terminal. Start capture before power-on, for example with `screen /dev/ttyUSB0 115200`.

Confirm the build ID, board and nonzero memory followed by READY and the four storage diagnoses on UART. With the generated fixtures, compare the reported fingerprints to `build/storage-full-uart.log` from `make qemu-storage`. At `Echo console` on HDMI, use the USB keyboard to correct a line, hold a printable key to check repeat, press Ctrl-C, and enter lines until the screen scrolls. Unplug the keyboard and repeat the input checks over UART. Cold boot again with only the serial console and record the model and transcript. The memory split may vary. Boot diagnostics go to UART and post-boot Circle logs stay in its memory buffer.

## Distribution

Project code is GPL-3.0-or-later. See LICENSE and the original notices in the complete Circle source archive. Raspberry Pi firmware is separately licensed, supplied unmodified for Raspberry Pi use under vendor/firmware/LICENCE.broadcom. Preserve that notice. CP/M-M3 is excluded from the package. Prebuilt contains the matching kernel, symbols, map and captured serial log.
