# Source notices and local assembly

`make release` produces a private, locally assembled SD kit. Its kernel links the Digital Research-derived CP/M-M3 BDOS and CCP. The build also compiles Digital Research ED, PIP and STAT from the pinned local archive and places them on drive A. The kit includes the library notices and the firmware license. Keep the locally linked kernel, Digital Research utility binaries, the CP/M-M3 archive and the historical prebuilt binaries out of distributions.

The optional Games disk contains Frotz 2.55 under GPL-2.0-or-later and Zork I and II story builds from the MIT-licensed Infocom source code. The source kit includes the Frotz source archive, the CP/M port, the pinned story builds and the licence. [Games source revisions and reproducible assembly](games.md)

`make release-source` stages a versioned source directory with project sources, build instructions and the pinned Circle source archive. The Raspberry Pi firmware license is included for reference. The source directory excludes the CP/M-M3 archive and extracted sources, linked kernels, historical prebuilt files, firmware binaries, and disk images.

| Component | Revision and notice |
|---|---|
| CP/M-ARM | Project source and local patches under GPL-3.0-or-later. See `LICENSE`. |
| Circle | `20bc3101116de089a9a6deb6d5d909725cbf26be`, bundled as `vendor/circle.tgz`. See the archive's LICENSE, CREDITS and individual source notices. |
| MicroEMACS 3.6 | `59db2c63d1c9b9286a787cd8592698e7df6651b5`, bundled as `vendor/microemacs-3.6.tar.gz` with its public-domain notice. [Source hash and port](../docs/microemacs.md) |
| Microsoft GW-BASIC | Revision `edf82c2ebf6bfe099c2054e0ae125c3efe5769c4`. Source archive `vendor/gwbasic-1983.tgz`, SHA-256 `5826552b79ec7da08249af32386f342df850606aa9fd5673e209f2a98a380df7`, under the Microsoft MIT licence. |
| FatFs | Source and notice in the pinned Circle archive at `addon/fatfs`. |
| CP/M-M3 and Digital Research code | `88d3425f9fca587e1741565b0a7aac04a0db22e8`. Retain the original file notices in your local archive. |
| Pi firmware | `0641c5bf25d185d5bf25d8dcafd1da6dc8fdbf68`. See `vendor/firmware/LICENCE.broadcom` or the kit's `SD/LICENCE.broadcom`. |

## Assemble from the source directory

1. In the source directory, run `shasum -a 256 -c SHA256SUMS` on macOS or `sha256sum -c SHA256SUMS` on Linux. Install GNU Arm Embedded GCC and G++ 16.2.0, GNU Make, Python 3.12 or later, patch and cpmtools. The project README lists the dependencies for QEMU tests.
2. Place a locally obtained copy of the pinned CP/M-M3 archive at `vendor/cpm-m3.tgz`. Its SHA-256 must be `b1b9ed05937d7e45fcff4ead029e6b6ee2fd683274612a344699e7520caf54d7`. In a checkout with network access, `make audit` can obtain the pinned archive and check the source inventory. [Pinned CP/M-M3 source](https://github.com/johnsonjh/cpm-m3/tree/88d3425f9fca587e1741565b0a7aac04a0db22e8)
3. Place the matching unmodified `bootcode.bin`, `fixup.dat` and `start.elf` from the pinned firmware's `boot` directory in `vendor/firmware`, alongside the matching notice. The build checks all four hashes against `tools/project.py`. [Pinned Pi firmware](https://github.com/raspberrypi/firmware/tree/0641c5bf25d185d5bf25d8dcafd1da6dc8fdbf68/boot)
4. Run `make release`, then `make verify`. Use the generated kit's `INSTALL.md` for SD staging and hardware checks.

## Native compiler source

The native `CC.ARM` is a port of [TinyCC 0.9.27](https://github.com/TinyCC/tinycc/tree/release_0_9_27). The source-only package includes `vendor/tinycc-0.9.27.tgz`, the verified upstream archive, and `vendor/tinycc-cpm.patch`. The archive contains the upstream COPYING and RELICENSING notices. The CP/M adapter and shared runtime sources are under `sdk`, and `make native-cc` rebuilds and relinks the compiler. Use GNU Arm Embedded GCC 16.2.0, with its accompanying runtime archive and notices. The compiler links selected libgcc helper objects for its bootstrap. The standalone SDK archive uses the repository's own integer helpers.

The C runtime uses the historical separate startup-and-library link model and numbered BDOS interface. The source audit compared the CP/M-M3 `basepage.h`, `bdos.h`, `cpm.h` and local DR runtime shim with the original programming guide. The pinned M3 tree does not contain the original DRI CLIB implementation. The full original library source audit is pending. The files under `sdk` implement the AArch32 runtime from the published interfaces and the existing CP/M-ARM adapters. [Digital Research C programming guide](https://www.bitsavers.org/pdf/digitalResearch/cpm-68k/CPM-68K_C_Programming_Guide_Jun83.pdf)

## Z80 interpreter and guest applications

The kernel includes Lin Ke-Fong's z80emu from pinned revision
`1c418fa0d719abab9273131113defbe276101d95`. Source distributions carry the
interpreter, table generator, tables and notices under `cpm/z80core`. The
local SD kit carries `notices/Z80EMU.txt` and the project's original
`ZHELLO.COM` smoke program. The reference system and ZEX exercisers are
separate local test inputs. WordStar, SuperCalc2 and their companion files are optional local installs.
Keep their archives and populated disk images in Git-ignored `build-local/`.
[Optional installation](z80.md#optional-wordstar-and-supercalc2-installation)
[Upstream interpreter](https://github.com/anotherlin/z80emu/tree/1c418fa0d719abab9273131113defbe276101d95)
