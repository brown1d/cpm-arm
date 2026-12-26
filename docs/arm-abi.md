# CP/M-ARM transient ABI

## Address space and entry

CP/M-ARM runs bare-metal, little-endian AArch32 on the Raspberry Pi 3. The linker reserves the TPA at `[0x00400000, 0x01400000)`. Version 1 links code and initialized data at `0x00400100`. Version 2 can use the checked TPA placements described below. The program and its BSS must end by `0x013fc000`, where the 16 KiB stack starts. Version 1 startup clears its own BSS. CLIB supplies startup and allocation for C programs.

On entry, R0 points to the 256-byte base page and SP starts at `0x01400000`, aligned to eight bytes. The entry pointer's low bit selects Thumb when set, or ARM when clear. A32 instructions require four-byte alignment and Thumb instructions require two-byte alignment. LR points to the resident warm-boot return path. Other registers are unspecified. Use AAPCS32 at call boundaries and preserve LR before making nested calls if returning through it. Each native program runs in the kernel's privileged address space. Run executables you trust.

Finish with `BX LR` (or restore the saved LR into PC), or call BDOS function 0. Both paths return to the CCP using the saved resident stack. The return value from the application is ignored. The BIOS flushes the mounted images during warm boot.

## .ARM format version 1

The CCP finds an `.ARM` file by bare command name or explicit extension. The loader consumes the open CP/M file with BDOS sequential reads. The following little-endian header precedes the program and is loaded with it. The first 16 bytes retain the CP/M-M3 header layout. Version 1 adds an explicit byte count to bound the entry and exclude CP/M record padding.

| Offset | Size | Value |
|---:|---:|---|
| 0x00 | 4 | ARM branch word from the M3 convention. The supplied stub uses `LDR PC,[PC,#4]` to dispatch through the entry field. The loader branches directly to the checked entry. |
| 0x04 | 4 | Architecture tag `0x004d5241` (`ARM\0`) |
| 0x08 | 4 | Fixed image address `0x00400100` |
| 0x0c | 4 | Absolute entry pointer, including the Thumb bit if applicable |
| 0x10 | 4 | Format version `1` |
| 0x14 | 4 | Total initialized image bytes, including the 24-byte header |

The initialized image must fit before the stack. The loader requires the entry's first instruction unit to be within the image after the header. The CP/M file must contain exactly the number of 128-byte records covering the declared image. Bytes after the image in the final record are ignored. Legacy M3 headers without the version and length fields are incompatible with this format.

The kernel cleans the data cache and invalidates the instruction cache and branch-target state, with barriers, before entering the image. The Pi's page table permits instruction fetches in the reserved TPA. `.COM` binaries are outside this ABI and cannot invoke the native loader.

## Base page and BDOS

| Offset | Contents |
|---:|---|
| 0x00, 0x04 | TPA base and exclusive top, 32-bit addresses |
| 0x08, 0x0c | Image base and initialized byte count, including header |
| 0x10, 0x14 | Separate data base and size. Version 1 uses the image end and zero. |
| 0x18, 0x1c | BSS base and size. Version 1 uses the image end and zero. |
| 0x20 | Free bytes between the image or declared BSS end and the stack reservation |
| 0x24 | Drive the image was loaded from (1=A) |
| 0x28 | Callable BDOS pointer |
| 0x2c, 0x30 | Entry pointer and initial SP |
| 0x38, 0x5c | Default FCB2 and FCB1, 36 bytes each, prepared from the second and first arguments |
| 0x80 | 128-byte command tail and initial DMA buffer |

The tail starts with a byte count, followed by the CCP's uppercased argument text. The CCP drops the first separator after the command and ends the tail at the command separator `!` or end of line. Use the count to read it. Copy the tail first if you need it after disk reads into the default DMA buffer. BDOS 26 sets a different 128-byte DMA buffer.

Load the BDOS pointer from offset `0x28` and call it with `BLX`. Pass the function in R0 and a scalar or 32-bit pointer in R1. The result is in R0. Its interpretation depends on the numbered function. Use the AAPCS32 integer calling convention, including an eight-byte aligned SP and callee-saved registers. BDOS 50 takes a pointer to a packed 10-byte block with the little-endian 16-bit BIOS function at offset 0 and 32-bit parameters at offsets 2 and 6.

The local terminal extension uses BIOS functions `0x100` through `0x103` to query and select a personality or inspect the logical screen. [Terminal BDOS 50 extension](terminal.md#bdos-50-extension)

For storage status, BIOS function 24 takes the zero-based drive in P1 and returns 0 for writable, 1 for storage write protection or 2 for unavailable. Check BDOS 29 separately for software write protection. BIOS function 21 flushes all mounted images and returns 0 on success or 1 if any flush fails.

Build `HELLO.ARM` and `BIOSTEST.ARM` with `make apps`. Use the sample header and linker script for assembly transients. [HELLO source](../apps/arm/hello.S) · [BIOSTEST source](../apps/arm/biostest.S) · [Linker script](../apps/arm/image.ld) · [Compatibility tests](compatibility.md#cross-architecture-assembly-tests)

## Version 2 images and debugger

LOARM `-R` adds a checked relocation table and BSS metadata to the version 1 header fields. RELOC rebases an image at a permitted address in the TPA. The base page and stack retain their ABI addresses, and the loader clears the version 2 BSS before transfer. The local debugger uses BDOS 253 to start a resident session for a checked ARM image. See the [format and debugger](development.md).
