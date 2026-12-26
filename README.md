# CP/M-ARM 0.2 | Raspberry Pi 3 bootstrap

This release boots Circle in AArch32, identifies the board and memory over UART, prints READY and halts. CP/M integration starts later. There is no shell, HDMI console or keyboard driver yet.

## Rebuild and run

Use arm-none-eabi-gcc and arm-none-eabi-g++ **16.2.0**. Both are checked before compilation. On Apple Silicon, Homebrew's arm-none-eabi-gcc formula supplies both drivers. Check the installed versions with -dumpfullversion. If switching from a previous checkout run make clean first. The historical prebuilt/ directory retains the original GCC 14.2.1 reference. Use build/boot for the 16.2.0 build.

The Linux test used Python 3.12, GNU Make, Arm binutils 2.44 and QEMU 10.0.13. The QEMU stub requires aarch64-linux-gnu-as and aarch64-linux-gnu-objcopy. These are separate from the 32-bit compiler. Use a Linux VM if the cross-tools are unavailable locally. Circle and firmware are bundled.

    make doctor
    make -j4 kernel
    make bootdir
    make test
    make qemu

The QEMU test selects raspi3b under qemu-system-aarch64. Its EL3 test stub parks secondary CPUs and enters AArch32 supervisor mode at 0x8000. The harness loads build/boot/kernel8-32.img, waits up to ten seconds for the expected build ID, Circle banner, board, memory and READY, then terminates QEMU. A signal 15 shutdown message is expected. The raw transcript is build/uart.log. QEMU bypasses VideoCore firmware and FAT32. The stub is excluded from the Pi card.

Use make check to inspect the staged files without regenerating them. make clean removes generated build outputs. Optional make audit retrieves the checksum-pinned CP/M-M3 archive from GitHub and verifies the source inventory. It can also use a locally supplied vendor/cpm-m3.tgz. See docs/progress.md.

## Physical Pi 3B or 3B+ check

Copy the contents of prebuilt/boot or the rebuilt build/boot to the root of a spare FAT32 microSD card. Use the files directly, without a parent boot folder. Power off before connecting a 3.3 V TTL USB serial adapter. For receive-only logging connect GPIO14 TX (physical pin 8) to adapter RX and common ground (pin 6). Leave adapter power disconnected. GPIO15 RX is physical pin 10. Use UART0 PL011, 115200 baud, 8N1, no flow control. Circle selects GPIO14/15. Start capture before power-on, for example with screen /dev/ttyUSB0 115200.

Confirm the build ID, board and nonzero memory followed by READY. Record the model and full transcript. The memory split may vary. A UART initialization failure requests a steady ACT LED and halts. Later discovery failures print FAIL. A silent board can also indicate a failure before main.

## Distribution

Project code is GPL-3.0-or-later. See LICENSE and the original notices in the complete Circle source archive. Raspberry Pi firmware is separately licensed, supplied unmodified for Raspberry Pi use under vendor/firmware/LICENCE.broadcom. Preserve that notice. CP/M-M3 is excluded from the package. Prebuilt contains the matching kernel, symbols, map and captured serial log.
