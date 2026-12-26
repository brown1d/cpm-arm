# CP/M-ARM | Raspberry Pi 3 console bring-up

The current kernel boots Circle in AArch32, reports the board and memory over UART, then starts a temporary echo console. It accepts USB keyboard and UART input and mirrors output to HDMI when a framebuffer is available. The CP/M command processor comes later.

## Rebuild and run

Use arm-none-eabi-gcc and arm-none-eabi-g++ **16.2.0**. Both are checked before compilation. On Apple Silicon, Homebrew's arm-none-eabi-gcc formula supplies both drivers. Check the installed versions with -dumpfullversion. If switching from a previous checkout run make clean first. The historical prebuilt/ directory retains the original GCC 14.2.1 reference. Use build/boot for the 16.2.0 build.

The build uses Python 3.12 or newer, GNU Make, patch, and Arm binutils. Host tests also use the native C compiler. On macOS, the QEMU stub uses Apple Clang from the Xcode Command Line Tools and GNU objcopy from Homebrew's binutils formula. On Linux it uses aarch64-linux-gnu-as and aarch64-linux-gnu-objcopy. Install QEMU with the raspi3b machine available. Circle and firmware are bundled.

    make doctor
    make -j4 kernel
    make bootdir
    make test
    make qemu

The QEMU tests select raspi3b under qemu-system-aarch64. The EL3 stub parks secondary CPUs and enters AArch32 supervisor mode at 0x8000. `make qemu` runs two separate tests. `make qemu-boot` checks the build ID, Circle banner, board, memory and READY. `make qemu-console` waits for the echo banner, sends scripted serial input and compares the returned bytes. The transcripts are build/uart.log and build/console-uart.log. A signal 15 shutdown message is expected. QEMU bypasses VideoCore firmware and FAT32. The stub is excluded from the Pi card.

Run `make qemu-interactive` from a terminal to try the UART console. At `Echo console`, type a line, correct it with Backspace, press Enter, and try Ctrl-C. To exit QEMU, press Ctrl-A followed by X. The echo example accepts up to 63 printable characters per line and ignores other control characters. The C console API in bios/console.h reports input status, reads bytes, and writes bytes. It normalizes CR, LF and CRLF to CR and DEL to backspace. Output bytes pass through as supplied.

Use make check to inspect the staged files without regenerating them. make clean removes generated build outputs. Optional make audit retrieves the checksum-pinned CP/M-M3 archive from GitHub and verifies the source inventory. It can also use a locally supplied vendor/cpm-m3.tgz. See docs/progress.md.

## Physical Pi 3B or 3B+ check

Copy the contents of build/boot to the root of a spare FAT32 microSD card. Use the files directly, without a parent boot folder. Power off before connecting a 3.3 V TTL USB serial adapter. Connect GPIO14 TX (physical pin 8) to adapter RX, GPIO15 RX (pin 10) to adapter TX, and common ground (pin 6). Leave adapter power disconnected. Use UART0 PL011 at 115200 baud, 8N1, with no flow control. Disable local echo in the serial terminal. Start capture before power-on, for example with `screen /dev/ttyUSB0 115200`.

Confirm the build ID, board and nonzero memory followed by READY on UART. At `Echo console` on HDMI, use the USB keyboard to correct a line, hold a printable key to check repeat, press Ctrl-C, and enter lines until the screen scrolls. Unplug the keyboard and repeat the input checks over UART. Cold boot again with only the serial console and record the model and transcript. The memory split may vary. Boot diagnostics go to UART and post-boot Circle logs stay in its memory buffer.

## Distribution

Project code is GPL-3.0-or-later. See LICENSE and the original notices in the complete Circle source archive. Raspberry Pi firmware is separately licensed, supplied unmodified for Raspberry Pi use under vendor/firmware/LICENCE.broadcom. Preserve that notice. CP/M-M3 is excluded from the package. Prebuilt contains the matching kernel, symbols, map and captured serial log.
