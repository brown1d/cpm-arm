# CP/M-ARM local SD kit

This kit boots the native 32-bit ARM port directly on a Raspberry Pi 3B or 3B+. `BUILD.json` identifies the exact kernel build and upstream revisions. `SHA256SUMS` lists the initial contents, including the CP/M disk images. [Source notices](notices/SOURCES.md)

## Prepare a spare microSD card

From the project checkout, run `make release` and `make verify`. The build prints the path to the versioned kit in `build/releases`. Use a spare card with an empty FAT32 boot volume. Back up your working card separately and keep the originals of your CP/M images.

Copy the **contents** of the kit's `SD` folder to the root of the spare volume. The root should contain `config.txt`, `cmdline.txt`, `kernel8-32.img`, the firmware files, `CPM.INI` and `DISKS`. Keep the kit as an unchanged verification copy. The make targets operate on local build files.

Drive A comes with Digital Research ED, PIP and STAT, plus the CP/M-ARM DUMP, COPY, DDT-ARM and SYNC utilities. Drive A also includes ASARM, LOARM and ARARM and the assembly source for the CCP demo. The release verifier checks the applications against the hashes in `BUILD.json`. [Build and run the demo](docs/native-tools.md)

The default kit includes MicroEMACS 3.6 on B:. Enter `B:`, then `EMACS C:NOTES.TXT`. Preserve your working `APPS.DSK` during an upgrade and stage a separate copy with the editor. [MicroEMACS commands and image upgrade](docs/microemacs.md)

The default B: image also includes BASIC. Run `BASIC SQUARES.BAS` from
B: and use `SYSTEM` to return to CP/M. [BASIC guide](docs/basic.md)

For a dedicated PIP transfer port, add `uart=transfer` under `[console]`
in the card's `CPM.INI` and operate the console from HDMI and USB.
[PIP READER/PUNCH and serial settings](docs/utilities.md#pip-over-uart)

The default kit includes the optional Games disk on E:. Select `E:` and run `FROTZ ZORK1.Z3` or `FROTZ ZORK2.Z3`. Use `make BASE_ONLY=1 release` for a kit with drives A–D and the base B: applications image. Preserve an existing `GAMES.DSK` when updating a working card. [Games setup and save migration](docs/games.md)

Before first boot, verify the copied SD files on macOS with the following commands. Set the two paths to the actual kit and spare volume.

```sh
kit="/absolute/path/to/versioned-kit"
card="/Volumes/your-spare-card"
sed -n 's|  SD/|  |p' "$kit/SHA256SUMS" | (cd "$card" && shasum -a 256 -c -)
```

Eject the card before removing it. The default USB keyboard layout is US QWERTY. For a different supported layout, edit `cmdline.txt` on the card after verifying the pristine copy, then record that change with the test evidence. [AArch32 ABI](docs/arm-abi.md)

The default HDMI terminal is VT102 at 80×25. The optional `[console]` section of `CPM.INI` changes the boot personality and grid. Use `TERM` to query it or switch personalities. Use a working copy of the card for configuration and keep the staged kit to verify pristine hashes. [Terminal setup and hardware tests](docs/terminal.md)

Enter `MON` at the CCP to inspect the system and attach a USB-backed
CP/M image. The network settings are optional and default to off.
[Monitor commands](docs/monitor.md) · [Network configuration](docs/network-plan.md)

## Hardware acceptance

With the Pi powered off, connect a 3.3 V TTL USB serial adapter for the capture and serial-only run. Connect Pi GPIO14 TX (pin 8) to adapter RX, GPIO15 RX (pin 10) to adapter TX, and pin 6 to ground. Leave the adapter power pin disconnected. Open the host's adapter device at 115200 baud, 8N1, with flow control and local echo off. Start logging before powering on. [Raspberry Pi UART pinout and voltage](https://www.raspberrypi.com/documentation/computers/configuration.html#configure-uarts)

1. On the powered-off Pi, connect HDMI and a USB keyboard. Record the board model, build ID, card image hashes and the startup diagnostics through `A>`.
2. Run `DIR`, `TYPE README.TXT`, `B:`, `DIR`, then `A:`. Test `TYPE ABSENT.TXT` and an unknown command, then press Ctrl-C at an empty prompt to warm-boot. Check that the CCP returns without a new board startup banner.
3. Run `HELLO DAVID` twice. Each run should print `Hello, DAVID` and return to `A>`. Also run `THUMB DAVID`, `BIOSTEST` and `ABITEST PROBE.DAT SECOND.DAT`. Look for the greeting, a single `B` and `ABI OK`, respectively.
4. Create and reopen `C:NOTE.TXT` with the Digital Research ED walkthrough. Run `PIP D:NOTE.TXT=C:NOTE.TXT` and `TYPE D:NOTE.TXT`. Enter `SYNC` and wait for `SYNC: media synced`. [Digital Research ED and PIP walkthrough](docs/utilities.md#create-a-note-and-copy-it)
5. Switch off power, then turn the Pi on again. Run `TYPE D:NOTE.TXT` and compare the line. Record the cold-boot transcript. After another sync, power off and repeat via UART with HDMI and the USB keyboard disconnected.
6. After the last confirmed sync, power off and inspect the card on the host. From the kit directory, use cpmtools with `-f cpm-arm`, the kit's `diskdefs`, and the absolute paths to the card's `USER.DSK` and `DEV.DSK`. Extract `0:NOTE.TXT` from each with `cpmcp` and compare the complete logical records with `cmp`. Record the card's disk image SHA-256 hashes again. The original kit hashes remain the baseline.

Keep the Pi model, build ID, initial and final image SHA-256 values, the unique line, the commands, and separate HDMI/USB and serial-only transcripts alongside the [compatibility matrix](docs/release-matrix.md). `make qemu-release` records a separate headless test on a disposable copy of the kit.

To check the other installed utilities, run `STAT A:`, `DUMP README.TXT`, and `DDT HELLO.ARM` followed by `Q`. For a COPY prompt check, enter `COPY D:=C:` and answer `N`. A confirmed COPY replaces the entire destination disk image. [Commands and scope](docs/utilities.md#stat-dump-copy-and-ddt-arm)

For phases 11–13, build and run the native demo on the spare card, enter `SYNC`, and run the rebuilt program again after the cold boot. Record the build ID and the CCP transcript. [Demo commands](docs/native-tools.md#build-and-run-from-the-ccp)

## CP/M-80 smoke test

Run `ZHELLO` at the native CP/M prompt. It prints `Hello from CP/M-80` and
returns to the prompt. To import additional applications into an existing
drive image, follow the [CP/M-80 operator guide](docs/z80.md).
