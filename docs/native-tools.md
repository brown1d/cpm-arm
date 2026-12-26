# Native ARM development tools

ASARM, LOARM and ARARM are CP/M-ARM transients. Each runs at the CCP and reads and writes CP/M files through BDOS. The default local SD kit and the disposable card from `make qemu-interactive` include the three utilities and their demonstration sources on A.

## Build and run from the CCP

Run the following on a writable drive A, or qualify the object, archive and executable names with another writable drive. `DEVHELLO.S` uses the existing [ARM ABI](arm-abi.md) to print the command tail through BDOS.

```text
ASARM DEVHELLO.S
ASARM PRINT.S
ASARM MORE.S
ARARM R DEMO.A PRINT.O MORE.O
ARARM T DEMO.A
LOARM DEMO.ARM=DEVHELLO.O,DEMO.A
DEMO DAVID
DEMO E
SYNC
```

Both invocations return to the CCP. The sample's `E` argument exercises BDOS 0. The linker writes `DEMO.MAP` on the same drive as `DEMO.ARM`.

## Command syntax

| Command | Behavior |
|---|---|
| `ASARM SOURCE.S [OUTPUT.O]` | Assemble into a little-endian ARM EABI5 relocatable object. The default output uses the source drive and stem. |
| `LOARM OUT.ARM=INPUT.O[,INPUT.O\|LIB.A ...]` | Link objects and search the supplied archives. The output uses the existing version 1 fixed-address format. |
| `ARARM R LIB.A FILE.O ...` | Create, add or replace members using their filenames without the drive prefix. |
| `ARARM T LIB.A` | List members in archive order. |
| `ARARM X LIB.A [FILE.O ...]` | Extract named members, or all members when omitted. A drive prefix selects the extraction destination. Existing files are preserved. |
| `ARARM D LIB.A FILE.O ...` | Delete the named members. |

Filenames use CP/M 8.3 spelling. Command names and file operands go through the CCP. Assembly source preserves symbol case. ASARM, LOARM and ARARM stage writes under `.$$$`. LOARM also uses `.M$$` for the map. Existing outputs use `.BAK` or `.MBK` during publication. Both linker outputs are staged before replacing either file. If a media failure prevents rollback, use the retained backup files to recover.

## ASARM source subset

- A32 integer instructions `and eor sub rsb add adc sbc tst teq cmp cmn orr mov bic mvn b bl bx blx push pop ldr ldrb str strb adr nop udf`. Use GNU unified condition suffixes, valid A32 rotated immediates, and register or immediately shifted register forms for data processing. Use immediate addressing for transfers. `blx` takes a register.
- Named labels, decimal and hexadecimal numbers, signed constants, symbol plus or minus a constant, and same-section symbol differences. `.` is the current location. Use `@`, `//` or `;` for comments.
- `.text .rodata .data .bss`, their `.section` forms, `.arm .syntax unified .global .globl .extern .weak .type .size .align .balign .p2align .space .skip .zero .byte .hword .word .ascii .asciz .ltorg .pool`. Use `.word` for initialized symbolic addresses and `.space` for BSS. Text instructions require word alignment. For `ldr Rd,=expression`, branch around an in-line pool or place it after a return. Pools are emitted at `.ltorg`, `.pool`, or end of source and must be reachable within 4095 bytes.
- The assembler handles up to 128 KiB of source and 128 KiB per initialized section, 511 symbol slots beyond the null symbol including mapping and section symbols, 8192 relocations, and 2048 literal loads. The source line limit is 511 bytes.

## LOARM and archive interoperability

LOARM expects a global A32 `_start` in an executable section. It lays out code, read-only data, writable initialized data, and BSS in that order. Startup can clear the BSS using `__bss_start` and `__bss_end` before invoking application code. The image starts at `0x00400100`, and the stack starts at `0x013FC000`. The map records the entry, initialized bytes, BSS range and input section addresses. See [ARM ABI](arm-abi.md).

The supported ELF subset uses base AAPCS32 and REL relocations `R_ARM_ABS32`, `R_ARM_REL32`, `R_ARM_CALL` and `R_ARM_JUMP24`. Use A32 objects built for the base calling convention. Common symbols, Thumb code, loadable exception tables, COMDAT, TLS, and unresolved strong symbols produce diagnostics. Working limits are 4 MiB of aggregate input records, 4 MiB of initialized output, 64 selected objects, 8 libraries, 128 sections per object, and 2047 global definitions. BSS consumes TPA addresses and can extend up to the reserved stack.

LOARM reads explicit objects first, then rescans archives in command order until no new member resolves an outstanding symbol. An optional weak reference alone does not trigger extraction. ARARM writes deterministic GNU-compatible archives with a 32-bit symbol index and exact ELF member lengths. The tools accept regular ARM ELF archives with short member names and up to 128 members per library. ARARM has 2 MiB limits for existing archive records, addition records and the output archive.

Run `make native-tools` to cross-build the utility binaries. Run `make qemu-toolchain` to exercise them inside CP/M and compare output with GNU Arm binutils and cpmtools. See `build/toolchain-uart.log`, `build/toolchain-full-uart.log` and the `build/toolchain-*-readelf.log` and `*-objdump.log` reports. `make qemu-release` also builds and cold-boots the demo on a disposable copy of the staged SD kit.
