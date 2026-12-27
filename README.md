# CP/M-ARM | Raspberry Pi 3 bring-up

CP/M-ARM is a native 32-bit ARM port in development for bare-metal Raspberry Pi 3, descended from Digital Research CP/M-68K through CP/M-M3. The current kernel boots Circle in AArch32, mounts the disk images through FAT32, and starts the original BDOS and command processor at `A>` as user 0. The CCP loads native AArch32 applications from CP/M disk images. [ARM application ABI](docs/arm-abi.md) · [BIOS and memory map](docs/compatibility.md#bios-interface)

## Rebuild and run

Use arm-none-eabi-gcc and arm-none-eabi-g++ **16.2.0**. Both are checked before compilation. On Apple Silicon, Homebrew's arm-none-eabi-gcc formula supplies both drivers. Check the installed versions with -dumpfullversion. If switching from a previous checkout run make clean first. The historical prebuilt/ directory retains the original GCC 14.2.1 reference. The current kernel and firmware are staged in build/boot during the build.

The build uses Python 3.12 or newer, GNU Make, patch, and Arm binutils. Host tests also use the native C compiler. On macOS, the QEMU stub uses Apple Clang from the Xcode Command Line Tools and GNU objcopy from Homebrew's binutils formula. On Linux it uses aarch64-linux-gnu-as and aarch64-linux-gnu-objcopy. Install QEMU with the raspi3b machine available. Circle and firmware are bundled.

Run `make audit` once to fetch and verify the pinned CP/M-M3 archive, or place that exact archive at `vendor/cpm-m3.tgz` for an offline build. Normal builds use the local archive and leave its original sources intact.

    make doctor
    make -j4 kernel
    make bootdir
    make test
    make qemu

The QEMU tests select raspi3b under qemu-system-aarch64. The EL3 stub parks secondary CPUs and enters AArch32 supervisor mode at 0x8000. `make qemu` checks the boot transcript and the serial echo fallback without an SD card. The transcripts are `build/uart.log` and `build/console-uart.log`. A signal 15 shutdown message is expected. QEMU bypasses the VideoCore firmware boot. The stub is excluded from the Pi card.

Run `make qemu-interactive` from a terminal with GNU mtools available. It attaches a disposable FAT32 card populated from the fixtures. At `A>`, try `HELLO DAVID`, `DIR` or `TYPE README.TXT`. Ctrl-C at an empty prompt warm-boots to the CCP. To exit QEMU, press Ctrl-A followed by X.

Run `make qemu-ccp` with mtools and cpmtools available for the scripted acceptance test. The suite compares both drives' listings and the README bytes to cpmtools, tests an absent file and an unknown command, and repeats with changed disk contents. Transcripts are `build/ccp-original-uart.log` and `build/ccp-changed-uart.log`.

Run `make qemu-native` for the ARM and Thumb loader, command-tail, default DMA and malformed-file tests. The transcript is `build/native-uart.log`. Run `make apps` to build `build/apps/HELLO.ARM` and `build/apps/BIOSTEST.ARM`.

To try HELLO on the Pi, install it inside a copy of your CP/M A: image before putting that image on the FAT32 card. Run from the repository root after `make disks apps`, with cpmtools on PATH.

```sh
test ! -e build/disks/TESTSYS.DSK &&
cp build/disks/DISKS/SYSTEM.DSK build/disks/TESTSYS.DSK &&
(cd build/disks && cpmcp -f cpm-arm TESTSYS.DSK ../apps/HELLO.ARM 0:HELLO.ARM)
```

Copy `TESTSYS.DSK` into the card's `DISKS` folder, point the A entry in `CPM.INI` to `/DISKS/TESTSYS.DSK` and boot the rebuilt kernel. At the CCP prompt, enter `HELLO DAVID`.

`make apps` builds the Digital Research ED, PIP and STAT ports, plus DUMP, COPY, DDT-ARM and SYNC. The default interactive QEMU disk and local SD release include them. Run `make qemu-utilities` for the suite checks. [Commands and installation](docs/utilities.md)

Use `make check` to inspect the staged files without regenerating them. `make clean` removes generated build outputs. See [progress.md](docs/progress.md) for test results.

## CP/M disk fixtures

Run `make disks` to generate four raw 8 MiB images in `build/disks/DISKS` and their drive map in `build/disks/CPM.INI`. Copy the `DISKS` directory and `CPM.INI` to the root of the FAT32 card alongside the boot files. The generator preserves differing existing files. Use a copy of an image for write tests and keep working disks outside the disposable build tree.

The card's `CPM.INI` uses a `[drives]` section with entries such as `A=/DISKS/SYSTEM.DSK`. It accepts blank lines, full-line comments starting with `#` or `;`, and whitespace around assignments. Use absolute FAT paths, one distinct image per drive. The system image on A is required. If B, C or D fails to open or is absent, the available drives remain accessible. A FAT read-only file attribute prevents writes to that image.

The shared C API in `bios/record_disk.h` reads and writes exactly one 128-byte record at a time. It uses zero-based drive, track and record numbers. The CP/M-M3 translation path already uses zero-based sectors with an identity table. Call the flush operation before reporting saved data. Keep each mounted image under one owner's control.

Run `make qemu-storage` with GNU mtools on PATH or in `deps/mtools/bin`. It attaches disposable SD images and compares the kernel's four-record fingerprints against host reads, including a track crossing and the last record. It also checks missing A, an optional truncated image, a read-only image and FAT16 rejection. It verifies that startup leaves each test card byte-identical. The transcripts are `build/storage-*-uart.log`.

Run `make check-disks` with cpmtools on PATH or in `deps/cpmtools/bin`. The check lists and extracts all five seed files and verifies a multi-extent binary round-trip on a scratch copy. The tested macOS and Linux builds use upstream cpmtools 2.23 with its POSIX device backend. The generated `build/disks/diskdefs` lets cpmtools identify the format as `cpm-arm`. Run the tools from that directory because cpmtools reads the local diskdefs file. The generated `disk_geometry.h` contains the constants and initializer for the CP/M-M3 disk parameter block.

For cross-host testing, copy a scratch image and `diskdefs` into a working directory on each host. On the first host, use `cpmcp -f cpm-arm exchange.dsk source.bin 0:SOURCE.BIN`. Move the raw image to the second host, use `cpmls -f cpm-arm exchange.dsk` and `cpmcp -f cpm-arm exchange.dsk 0:SOURCE.BIN extracted.bin`, then compare the two binaries. Add a second binary there and return the image for the reciprocal check. Use binary files whose sizes are multiples of 128 bytes so the comparison covers exactly the same CP/M records. See [the compatibility plan](docs/compatibility.md) for the later reference-system tests.

## Physical Pi 3B or 3B+ check

Run `make release` and `make verify` to prepare a versioned local SD kit in `build/releases`. It includes the populated base images, native applications and the optional Games image. Follow its `INSTALL.md` for the spare-card and cold-boot checks. `make verify RELEASE_DIR=/path/to/kit` checks a specific pristine kit. Run `make qemu-release` to test a disposable copy of the staged SD files. [Release test matrix](docs/release-matrix.md)

For UART capture, power off before connecting a 3.3 V TTL USB serial adapter. Connect GPIO14 TX (physical pin 8) to adapter RX, GPIO15 RX (pin 10) to adapter TX, and common ground (pin 6). Leave adapter power disconnected. Use UART0 PL011 at 115200 baud, 8N1, with no flow control. Disable local echo in the serial terminal. Start capture before power-on, for example with `screen /dev/ttyUSB0 115200`.

The USB keyboard defaults to US QWERTY. To change it, edit `cmdline.txt` in the root of the microSD card and reboot. Use `keymap=FR` for French AZERTY or `keymap=UK` for UK QWERTY. Keep any other options on the same line, separated by spaces. On an existing card, `keymap=US` also selects US QWERTY with the previous Circle kernel.

Confirm the build ID, board and memory followed by READY and the storage diagnostics on UART. With the generated fixtures, compare the fingerprints to `build/storage-full-uart.log` from `make qemu-storage`. At `A>` on HDMI, run `DIR` and `TYPE README.TXT`, correct a line with Backspace and press Ctrl-C at an empty prompt. Unplug the keyboard and repeat over UART. Cold boot again with only the serial console and record the model and transcript. Boot diagnostics go to UART and post-boot Circle logs stay in its memory buffer.

## Distribution

Use `make release-source` to stage the source distribution and its local assembly instructions. It excludes the CP/M-M3 archive, linked binaries, firmware binaries, disk images and the historical prebuilt snapshot. Keep the bootable local SD kit separate. [Source notices and assembly instructions](docs/release-sources.md)

## Native development tools

ASARM, LOARM and ARARM ship in the local SD kit and on the interactive QEMU disk. Run `make qemu-toolchain` for the native build and GNU Arm interoperability tests. [Build and run the CCP demo](docs/native-tools.md) · [Native development tools roadmap](docs/native-tools-plan.md)

The local kit also includes SIZEARM, RELOC, a resident DDT debugger, the CLIB C runtime and TinyCC as the native CC compiler. Run `make qemu-devtools qemu-sdk` to test the native workflow. `make sdk` stages the separately versioned GNU cross SDK. [Commands and formats](docs/development.md) · [SDK reference](sdk/README.md)

## HDMI terminal

The local terminal defaults to VT102 at 80×25. Run `TERM` at the CCP to show the mode and grid, or use `TERM VT52`, `TERM VT320` or `TERM ADM3A` to switch personalities. Switch HDMI text colors with `TERM COLOR WHITE`, `TERM COLOR AMBER` or `TERM COLOR GREEN`. Put the boot geometry, initial mode and `color` in `[console]` in `CPM.INI`. [Configuration, protocol coverage and tests](docs/terminal.md)

Enter `MON` for the resident monitor. It handles USB disk images, network configuration and auxiliary routing. [Monitor and USB commands](docs/monitor.md) · [Network configuration](docs/network-plan.md). [Feature roadmap](docs/feature-plan.md)

## CP/M-80 applications

Run `ZHELLO` from the staged SD kit or interactive QEMU disk. The CCP uses
its built-in Z80 runner on demand for a selected `.COM` file. Guest programs
use the existing CP/M-ARM drives and console. Use an explicit `.COM` when a
native program has the same name. [Launch and import guide](docs/z80.md) · [Optional WordStar and SuperCalc2 installation](docs/z80.md#optional-wordstar-and-supercalc2-installation)

## Add-ons

ADDON-01 adds a dedicated E: Games disk with native Frotz and Zork I and II built from the MIT-licensed source. At the CCP, enter `E:` and run `FROTZ ZORK1.Z3` or `FROTZ ZORK2.Z3`. The default local release and interactive QEMU include it. Use `make BASE_ONLY=1 release` for an A–D kit. [Games setup, saves and source pins](docs/games.md)

Use `make games-hitch STORY=/path/to/hitchhiker.z3` to add your authorized version 3 copy of *The Hitchhiker’s Guide to the Galaxy* to a private E: image. [Private import instructions](docs/games.md#the-hitchhikers-guide-to-the-galaxy)

The default kit puts native MicroEMACS 3.6 on B:. Enter `B:` and run `EMACS C:NOTES.TXT`. It supports VT52, VT102, VT320 and ADM-3A. [MicroEMACS guide](docs/microemacs.md)

The opt-in UART transfer profile exposes CP/M READER and PUNCH to PIP and uses HDMI/USB for the console. It provides the raw byte interface for the planned native Kermit transfer tool. [PIP over UART](docs/utilities.md#pip-over-uart) · [Kermit roadmap](docs/addon-plan.md#addon-02a--kermit-file-transfers-over-uart)

ADDON-02C puts native BASIC on B:. Run `BASIC SQUARES.BAS` or open the interactive interpreter with `BASIC`. [BASIC commands and compatibility](docs/basic.md)

## Defect tracking

Run `make test-keyboard qemu-keyboard` to test USB ENTER release, held-key repeat, report failures, and reconnection. The [bug register](docs/bugs.md) records the closure of BUG-01 and retains the Pi reproduction procedure.
