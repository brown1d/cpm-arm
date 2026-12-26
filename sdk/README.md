# CP/M-ARM cross SDK

This SDK builds native Pi 3 A32 programs for CP/M-ARM. Use GNU Arm Embedded GCC 16.2.0 and matching GNU Arm binutils. Run `make -f /path/to/sdk/cpm-sdk.mk` in a writable directory to build the supplied sample. Install `SAMPLE.ARM` in a CP/M disk image and run `SAMPLE DAVID`. The sample writes `C:SDK.TXT`, reopens it, and prints `SDK DAVID 7`.

For other programs set `APP` to the CP/M stem, `SOURCE` to its main source and `OBJECTS` to its link inputs. Use the Makefile's compiler profile, link `HEAD.O CRT0.O OBJECTS CLIB.A` with GNU `ld -T cpm.ld`, and extract the `.image` section with `objcopy -O binary`. Keep the ELF and map for inspection. The GNU header object is only used by GNU `ld`; LOARM generates its own header. Both paths use the same `CRT0.O` and `CLIB.A`.

For a container build, run `docker build -t cpm-arm-sdk:16.2.0 /path/to/sdk`. Bind the staged SDK read-only to `/sdk` and a writable output directory to `/out`, then run the image without privileges. The container downloads the checksum-pinned Linux GCC 16.2.0 bottle at build time. The build uses GNU Arm binutils from Debian. [Arm GNU toolchain](https://learn.arm.com/install-guides/gcc/arm-gnu/) · [Homebrew GCC package](https://formulae.brew.sh/formula/arm-none-eabi-gcc)

At the CCP, `LOARM SAMPLE.ARM=CRT0.O,SAMPLE.O,HELPER.O,CLIB.A` accepts the GNU objects directly. To compile natively, install the public headers, sample source as `SAMPLE.C`, and `HELPER.C` and `DEMO.H` as written. Run `CC -C SAMPLE.C` and `CC -C HELPER.C`, then use the same LOARM command.

## Runtime

- Little-endian ARM EABI5 ELF objects, base AAPCS32, 32-bit pointers and integers, 64-bit long long, fixed 16 KiB stack. CRT0 zeros BSS. CLIB copies the command tail, splits spaces outside double quotes, supplies a synthetic `argv[0]` of `CPM` and supports up to 30 tail arguments. Exit closes streams, syncs and requests BDOS 0. The CCP receives no numeric exit status.
- The public headers document the supported entry points. The formatted-output subset includes integer, character, string, pointer and percent conversions, field width, precision and common padding flags. Floating output, locale and stdio scanning are outside the subset.
- Filenames are CP/M 8.3 with optional drive prefix. Nine application file handles are available in addition to the console streams. Supported modes are `r`, `rb`, `w` and `wb`. Writes are staged and published on close. Text output translates LF to CRLF. Text reads collapse CRLF and stop at Ctrl-Z. Binary reads include the unused bytes in the last CP/M record. Partial output records are padded with Ctrl-Z. Seek offsets count physical bytes and cannot extend a file. The runtime owns stream FCBs and BDOS DMA while it operates.
- The heap grows from the linked BSS end and is bounded by the transient stack. Allocation failure returns null and sets `errno`. `cpm_heap_peak()` reports the maximum reserved heap span. Integer and memory helpers cover the demonstrated GNU and TinyCC objects.
- `cpm_basepage`, `cpm_bdos`, `_bdos`, and `cpm_bios` expose the historical BDOS entry and direct BIOS access. See the CP/M-ARM ARM ABI for call numbers and layout.
