# CP/M compatibility specification and assembly tests

The project is in bring-up. This document tracks compatibility evidence and the remaining tests for phases 04–10. [Implementation plan](plan.md)

## What proves this is CP/M?

- Port the audited Digital Research-derived CP/M-68K BDOS and CCP in CP/M-M3, rather than merely recreating the shell. Preserve source provenance and document any replacements.
- Retain the numbered BDOS API, documented FCB and disk semantics and BIOS responsibilities. Circle and FAT32 stay below the BIOS; an application must not need either.
- Execute independent native assembly programs without a C runtime or Circle calls on CP/M-80 (Z80), CP/M-68K (68000) and CP/M-ARM (AArch32).
- Demonstrate common behavior with real reference OS runs and exchange CP/M file data. Instruction sets, executable headers, memory layouts and machine-dependent calls are not identical.

Reference targets: CP/M-80 2.2 and CP/M-68K 1.x, running on real machines or emulators hosting actual CP/M. A Z80 emulator inside CP/M-ARM is a subsequent binary-compatibility milestone, not a prerequisite for these comparisons.

## BDOS calling conventions

| | CP/M-80 | CP/M-68K | CP/M-ARM (proposed) |
|---|---|---|---|
| Function | C | D0.W | R0 |
| Scalar/pointer parameter | DE (E for byte) | D1.W/D1.L | R1 |
| Result | A (byte), HL (word) | D0.W normally, D0.L for direct BIOS calls | R0; width/sign by function |
| Invocation | CALL 0005H | TRAP #2 | BLX to base-page BDOS pointer |
| Entry | COM at 0100H | Native 68K executable/base page | Checked .ARM executable, R0 = base page |
| Byte order | Little-endian | Big-endian | Little-endian |

For ARM, preserve the upstream CP/M-M3 C-call convention (AAPCS32) and 256-byte base page, including BDOS pointer at 0x28, FCB2 at 0x38, FCB1 at 0x5C and command tail/default DMA at 0x80. Use an 8-byte aligned stack at public call boundaries, preserve callee-saved registers and support instruction-state interworking through BLX. Test layouts with static assertions, not host-native pointer types. The entry point and ARM executable header will be finalized in phase 08. An optional SVC interface can be considered separately; it is not the baseline.

Common calls to verify (decimal numbers):

| Function | Operation |
|---:|---|
| 0 | System reset / return to CCP |
| 1, 2 | Console input and output |
| 6, 9, 10, 11 | Direct console I/O, print dollar-terminated string, buffered input, status |
| 12 | Version |
| 13, 14, 25 | Reset disks, select disk, get current disk |
| 15, 16, 19, 22, 23 | Open, close, delete, make, rename file |
| 17, 18 | Search first / next |
| 20, 21 | Sequential record read / write |
| 26 | Set DMA address |
| 32 | Get/set user area |
| 33, 34, 35, 36 | Random read/write, compute file size, set random record |
| 50 | Direct BIOS call (68K and ARM; not CP/M-80 2.2) |

Compare widths, error codes, FCB field effects and data, not simply success banners. Version numbers are intentionally platform-dependent: CP/M-80 2.2 normally returns 0x0022; the audited 68K-derived source defines 0x2022. Define and document the honest ARM result rather than treating those as identical or impersonating another CPU. Unlisted and architecture-specific calls must be characterized separately; this matrix is not a claim of complete BDOS coverage.

## BIOS interface

CP/M-80 2.2 exposes a jump table, CP/M-68K invokes its BIOS through TRAP #3 internally (applications use BDOS 50), and CP/M-M3 dispatches numbered BIOS functions through BDOS 50 and its C BIOS interface. Preserve the common function semantics and numbering:

| Index | Service |
|---:|---|
| 0, 1 | BOOT, WBOOT |
| 2, 3, 4 | CONST, CONIN, CONOUT |
| 5, 6, 7 | LIST, PUNCH, READER |
| 8, 9 | HOME, SELDSK |
| 10, 11, 12 | SETTRK, SETSEC, SETDMA |
| 13, 14 | READ, WRITE |
| 15, 16 | LISTST, SECTRAN |

Character devices that are unavailable must be identified and handled according to the documented system contract. Audit later 68K/M3 BIOS extensions separately. In particular, do not silently interpret a 68K pointer or multi-byte number as a little-endian ARM value.

For direct BIOS access on 68K and ARM, BDOS 50 receives a pointer to the packed BIOS parameter block (BPB):

| Offset | Size | Contents |
|---:|---:|---|
| 0 | 2 | Function number |
| 2 | 4 | P1 |
| 6 | 4 | P2 |

The BPB is 10 bytes, in the respective CPU's native byte order, and must be decoded without assuming its longwords are naturally aligned. BIOS-level tests are distinct from testing the underlying console and disk adapters.

## Assembly example 1 — HELLO

All three use BDOS 9 to print the same CR/LF-terminated message (the final dollar sign is the BDOS string delimiter), then BDOS 0 to warm boot. Expected output: `Hello from CP/M` followed by CR/LF and a return to the CCP without resetting the machine.

### Z80 (CP/M-80)

```asm
        ORG     0100H
        LD      C,9
        LD      DE,MSG
        CALL    0005H

        LD      C,0
        CALL    0005H

MSG:    DB      'Hello from CP/M',13,10,'$'
```

### Motorola 68000 (CP/M-68K)

```asm
        MOVE.W  #9,D0
        MOVE.L  #MSG,D1
        TRAP    #2

        MOVE.W  #0,D0
        TRAP    #2

MSG:    DC.B    'Hello from CP/M',13,10,'$'
        EVEN
```

### ARM (GNU assembler, AArch32)

```asm
        .syntax unified
        .arm
        .text
        .global hello_entry

hello_entry:
        ldr     r4, [r0, #0x28]  @ BDOS entry from base page

        mov     r0, #9
        ldr     r1, =msg
        blx     r4

        mov     r0, #0
        mov     r1, #0
        blx     r4
        b       .               @ BDOS 0 must not return here

msg:
        .asciz  "Hello from CP/M\r\n$"
        .balign 4
        .ltorg
```

These are program bodies: assemble the Z80 at 0100H as a COM, and link the 68000 and ARM bodies with the appropriate native loader/header and entry convention. The ARM body uses the proposed base-page ABI, not a Linux system call. These bodies are not yet complete packaged executables.

## Assembly example 2 — BIOSTEST

Each fragment directly requests BIOS CONOUT (index 4) with ASCII B (0x42), then returns to the CCP via BDOS 0. The output is a single B, without a newline. Run it separately from HELLO, checking the exact application output. For Z80, the address operand of the JMP at 0000H points to WBOOT (index 1); CONOUT is three 3-byte entries further on. This assumes the standard CP/M-80 2.2 jump table.

### Z80 (CP/M-80)

```asm
        ORG     0100H
        LD      C,42H
        CALL    BIOSOUT
        LD      C,0
        CALL    0005H

BIOSOUT:
        LD      HL,(0001H)      ; WBOOT entry
        LD      DE,9
        ADD     HL,DE           ; CONOUT entry
        JP      (HL)            ; BIOS returns to caller
```

### Motorola 68000 (CP/M-68K)

```asm
        MOVE.W  #50,D0
        MOVE.L  #BPB,D1
        TRAP    #2

        MOVE.W  #0,D0
        TRAP    #2

        EVEN
BPB:    DC.W    4
        DC.L    $42,0
```

### ARM (GNU assembler, AArch32)

```asm
        .syntax unified
        .arm
        .text
        .global bios_entry

bios_entry:
        ldr     r4, [r0, #0x28]
        mov     r0, #50
        ldr     r1, =bpb
        blx     r4

        mov     r0, #0
        mov     r1, #0
        blx     r4
        b       .

        .balign 2
bpb:
        .hword  4
        .word   0x42, 0
        .balign 4
        .ltorg
```

The 68K and ARM BPBs use the same offsets and values, encoded in the respective architecture's byte order. The 68K application need not invoke TRAP #3 directly.

## Compatibility suite and acceptance matrix

Implement independent assembly sources for each architecture in phase 08, with shared fixture descriptions and expected results. Earlier phases implement underlying dispatcher and BIOS-level regressions. Run equivalent test operations and record architecture-specific differences. The reference OS and native application runs below remain pending.

| Test | Required observations | Relevant phase |
|---|---|---|
| HELLO | BDOS 9 exact output, BDOS 0 warm boot; repeat without hardware reset | 07, 08 |
| VERSION | Function 12, report raw result and documented platform-specific meaning | 07, 08 |
| KEYBOARD | Known scripted input, status before/after, character and line buffering, CR/LF and backspace as specified | 06–08 |
| BIOSTEST | Numbered BIOS console status/input/output via native access path; exercise disk selection, track, sector, DMA, read/write/translation in a separate scratch-media BIOS harness | 06–08 |
| FILETEST | Make/open, set DMA, write/read 128-byte records, close/reopen, compare bytes, EOF, missing file, rename/delete and multi-extent file | 04–08 |
| DIRTEST | Search first/next, wildcard matching, correct directory results including missing match; compare name sets rather than undocumented order | 07, 08 |
| RANDOM | Set random record, random write/read, file size, record boundaries and status, known byte patterns | 07, 08 |
| USERTEST | Get/set user number and same-named files in separate user areas, restore previous user | 07, 08 |
| DRVTEST | Select/query drives, copy a known file between drives and verify original, unavailable or write-protected destination | 05–09 |
| MEMTEST | Native entry/base page or CP/M-80 low-memory vectors, FCBs, command tail, default DMA and TPA boundaries; verify ARM ABI and aligned stack | 06, 08 |
| INTERCHANGE | CP/M-80 creates file, ARM reads/modifies, 68K reads resulting records, cpmtools confirms contents | 04, 08 |
| ED / PIP | Original or documented compatible utilities operate on real CP/M files and produce equivalent contents; persistence after flush/cold boot | 09, 10 |

Use disposable disk images, and initialize common fixtures independently of the system under test. For interchange, configure equivalent geometry including reserved tracks, record mapping, blocks, directory and extent conventions. If necessary, use an alternate mutually supported geometry for the interoperability fixture while retaining the four normal 8 MiB images. Do not mistake a file converted or copied by a host tool for evidence of raw disk-image interchange. Flush and unmount before handing a raw image to another system. Compare exact logical records and hashes, not arbitrary unused/padding bytes. Record transport and any limitations.

### Phase 04 disk evidence

| Test | Environment | Result |
|---|---|---|
| List all four fixtures, extract all markers and README, and compare multi-extent binary records | macOS Apple Silicon, upstream cpmtools 2.23 with its POSIX device backend | Pass |
| Read a macOS-written 1,050,240-byte file, then write a second file and return the same raw image to macOS, which extracts and compares both files | Debian 13 ARM64 in QEMU, upstream cpmtools 2.23 with its POSIX device backend | Pass |
| List the raw system image | Debian 13 ARM64 in QEMU, Debian cpmtools package 2.23-7 | Fail. The packaged listing tool exited before producing a directory. |
| Live exchange through CP/M-80, native CP/M-ARM and CP/M-68K | Historical reference systems and the native port | Pending in phase 08 |

The 8 MiB geometry uses the CP/M directory format with eight little-endian allocation words per entry. A historical reference must support this exact geometry for raw image exchange. Configure a common geometry for the phase 08 test if either reference requires a different one. The host exchange procedure is in the [README](../README.md), and the build commands and observations are in [progress.md](progress.md).

## Reproducible evidence and release gate

- Keep all existing host and QEMU tests. Add automated native ARM assembly regression runs with scripted input and expected bytes, and an explicit compatibility test target in phase 08.
- Provide instructions to assemble/link/run the independent Z80 and 68000 tests, with tool and OS version, emulator or hardware, disk geometry, exact commands, raw transcript and observed return codes. No reference tool or copyrighted image needs to be bundled in the offline ARM build.
- Save a per-platform, per-function/test PASS/FAIL/PENDING/NOT-APPLICABLE matrix with evidence paths; use NOT-APPLICABLE only when the interface does not exist on that platform. Missing tools, reference images or hardware are PENDING. No mock or host-only run proves a historical OS behaved identically.
- On the actual Pi, repeat the ARM suite and verify persistence. Record board, build ID, disk-image hashes and transcripts. A QEMU pass alone does not close the physical hardware milestone.

## References

- [Digital Research CP/M 2.2 manual, system interface](https://www.bitsavers.org/pdf/morrow/programs/Digital_Research_CPM_2.2_Manual_Morrow_1978.pdf)
- [Digital Research CP/M-68K Programmer's Guide, June 1983](https://www.bitsavers.org/pdf/digitalResearch/cpm-68k/CPM-68K_Programmers_Guide_Jun83.pdf) — section 4, especially BDOS 50.
- [Digital Research CP/M-68K System Guide](https://www.s100computers.com/Software%20Folder/CPM68K/CPM-68K_System_Guide.pdf) — BIOS functions.
- Pinned CP/M-M3 source at revision `88d3425f9fca587e1741565b0a7aac04a0db22e8`: `target/os/h/cpm.h`, `target/os/h/bios.h`, `target/os/glue/calledbydri.c`, `target/os/glue/glue.c`, `target/os/glue/arch-m3-noicache.s` and `target/os/dri-68k/bdosif.s` under CPM-M3.
