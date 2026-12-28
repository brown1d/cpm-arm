# CP/M-ARM cross SDK

This SDK builds native Pi 3 A32 programs for CP/M-ARM. Use GNU Arm Embedded GCC 16.2.0 and matching GNU Arm binutils. Run `make -f /path/to/sdk/cpm-sdk.mk` in a writable directory to build the supplied sample. Install `SAMPLE.ARM` in a CP/M disk image and run `SAMPLE DAVID`. The sample writes `C:SDK.TXT`, reopens it, and prints `SDK DAVID 7`.

For other programs set `APP` to the CP/M stem, `SOURCE` to its main source and `OBJECTS` to its link inputs. Use the Makefile's compiler profile, link `HEAD.O CRT0.O OBJECTS CLIB.A` with GNU `ld -T cpm.ld`, and extract the `.image` section with `objcopy -O binary`. Keep the ELF and map for inspection. The GNU header object is only used by GNU `ld`; LOARM generates its own header. Both paths use the same `CRT0.O` and `CLIB.A`.

For a container build, run `docker build -t cpm-arm-sdk:16.2.0 /path/to/sdk`. Bind the staged SDK read-only to `/sdk` and a writable output directory to `/out`, then run the image without privileges. The container downloads the checksum-pinned Linux GCC 16.2.0 bottle at build time. The build uses GNU Arm binutils from Debian. [Arm GNU toolchain](https://learn.arm.com/install-guides/gcc/arm-gnu/) · [Homebrew GCC package](https://formulae.brew.sh/formula/arm-none-eabi-gcc)

At the CCP, `LOARM SAMPLE.ARM=CRT0.O,SAMPLE.O,HELPER.O,CLIB.A` accepts the GNU objects directly. To compile natively, install the public headers, sample source as `SAMPLE.C`, and `HELPER.C` and `DEMO.H` as written. Run `CC -C SAMPLE.C` and `CC -C HELPER.C`, then use the same LOARM command.

## Runtime

- Little-endian ARM EABI5 ELF objects, base AAPCS32, 32-bit pointers and integers, 64-bit long long, fixed 16 KiB stack. CRT0 zeros BSS. CLIB copies the command tail, splits spaces outside double quotes, supplies a synthetic `argv[0]` of `CPM` and supports up to 30 tail arguments. Exit closes streams, syncs and requests BDOS 0. The CCP receives no numeric exit status.
- Startup checks the ABI base-page address and BDOS entry before reading the command tail. Calls to BDOS or BIOS before a successful startup return all bits set and set `EIO`. `_bdos` rejects function numbers outside the unsigned 16-bit range with `EINVAL` and passes valid 32-bit parameters through unchanged. `cpm_sync()` returns zero on success and sets `EIO` on failure.
- CRT0 clears BSS before startup. Startup publishes the BDOS entry after preparing the command tail. Disk and console operations require that entry and report `EIO` before it is ready. Stream slots are static. Heap allocation and buffer-only formatting use application memory and work after CRT0 has prepared it.
- `printf`, `vprintf`, `fprintf`, `sprintf` and `snprintf` share one formatter. It supports integer, character, string, pointer and percent conversions and floating conversions `fFeEgGaA`, including field width, precision and padding. Binary64 output rounds to nearest with ties to even. On this ABI, `long double` has the same precision as `double`.
- `snprintf` and `vsnprintf` return the length they would have written, excluding the terminator. A size of zero allows a null destination and performs no writes. Malformed or unsupported directives, including `%n`, return a negative value with `EINVAL`. Widths, precisions or output counts beyond the signed 32-bit limit report `EOVERFLOW`. Stream failures retain the original I/O error. The GNU SDK checks format argument types at compile time when it can see the format. Pass external strings as data with a literal format such as `"%s"`.
- Filenames are CP/M 8.3 with optional drive prefix. Nine application file handles are available in addition to the console streams. Supported modes are `r`, `rb`, `w` and `wb`. Writes are staged and published on close. Text output translates LF to CRLF. Text reads collapse CRLF and stop at Ctrl-Z. Binary reads include the unused bytes in the last CP/M record. Partial output records are padded with Ctrl-Z. Seek offsets count physical bytes and cannot extend a file. The runtime owns stream FCBs and BDOS DMA while it operates.
- The heap grows from the linked BSS end and is bounded by the transient stack. Allocation failure returns null and sets `errno`. Failed `realloc` growth leaves the original block allocated. `cpm_heap_peak()` reports the maximum reserved heap span including allocator metadata and free blocks. `cpm_heap_used()` reports the live payload capacity, including alignment and any unsplit space inside allocated blocks. Integer and memory helpers cover the demonstrated GNU and TinyCC objects.
- `fgets` retains the newline when it fits and returns a partial line at EOF. Immediate EOF leaves the destination buffer unchanged. A read error returns null. With a buffer size of one, it writes an empty string and consumes no input.
- `fread` and `fwrite` return the number of complete elements. An unrepresentable size multiplied by count sets `ERANGE` before any transfer. Invalid nonempty buffers set `EINVAL`. Unused stream slots report `EBADF` when flushed or queried for position.
- File operations report `ENODEV` for an unavailable drive and `EROFS` for a write to a read-only drive. Opening an output stream reports `EINVAL` for the reserved `.$$$` extension, `EEXIST` for an existing backup or temporary file, and `ENOSPC` when the directory is full. Check the function's failure return before inspecting `errno`. The disk image bound comes from the generated disk geometry.
- `atoi` converts a signed decimal prefix after leading whitespace. It returns zero for a null pointer or input with no digits. As a CP/M-ARM extension, it returns zero and sets `errno` to `ERANGE` for a value outside the signed 32-bit range. Use `strtol` with an end pointer and check `errno` to validate a complete input.
- `atof`, `strtof`, `strtod` and `strtold` read decimal and hexadecimal floating-point literals, including exponents, signed zero, infinity and NaN in the C locale. Conversion rounds to nearest with ties to even. The `strto*` functions report the end of the input prefix and set `ERANGE` for overflow or an inexact subnormal result or underflow to zero.
- `scanf`, `fscanf`, `sscanf` and their `va_list` versions read scalars, strings, characters and scansets with field widths and assignment suppression. For floating input, use `%f` with `float *`, `%lf` with `double *`, or `%Lf` with `long double *`. Supply a field width for fixed-size string destinations, such as `%15s` for a 16-byte array. Scanning from the console uses CP/M's line editor and echoes input. It reads the edited line on Enter. Raw `getchar` reads still work when there is no buffered line from a scan.
- `strdup` allocates a copy that the caller frees. `strlcpy` and `strlcat` take the full destination capacity and return the length they tried to create. A result greater than or equal to capacity indicates truncation. `strcoll` follows C locale ordering. `strstr` uses a KMP prefix table and falls back to a direct search if temporary allocation fails.
- The initial locale is `C`. `setlocale` supports `C`, its `POSIX` alias and the empty name, which selects the default `C` locale. `localeconv` exposes the decimal point and other C locale conventions. The `ctype.h` functions classify and convert ASCII bytes. `strerror` covers every error in the SDK's `errno.h` with C-locale diagnostics. `perror` writes the diagnostic to stderr.
- `CPM_STDLIB_VERSION` in `stdlib.h` identifies the CLIB API revision. Staged SDK names include the SDK version and a content-derived build identifier.
- `cpm_basepage`, `cpm_bdos`, `_bdos`, and `cpm_bios` expose the historical BDOS entry and direct BIOS access. See the CP/M-ARM ARM ABI for call numbers and layout.

CLIB is a CP/M runtime subset. Additional locales, wide-character scanning,
positional arguments, `%n`, and POSIX signal delivery are outside the SDK.

### libc parity checks

`make qemu-sdk` runs the same parity probe on the host libc, the
shipped CLIB and the archive rebuilt inside CP/M. It compares output
for formatting, conversions, allocation, supported stream operations
and C locale classification. On a glibc host it also compares
`strerror` and `perror` text. On another host, build and run
`tests/sdk/parity.c` under glibc in a scratch directory with stdout and
stderr combined, then pass its transcript as `CPM_GLIBC_REFERENCE`.
