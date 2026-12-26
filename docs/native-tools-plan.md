# Native development tools roadmap

Phases 11–18 extend CP/M-ARM from running native programs to building and debugging them on the Pi. Start with ASARM, LOARM and ARARM. Each phase delivers a separately testable native utility. Use the existing cross-build to bootstrap the tools and compare their results with GNU Arm binutils. A native test passes only when the target work runs through CP/M-ARM and uses files inside CP/M disk images.

## Formats shared by phases 11–13

- Use little-endian ELF32 ARM relocatable objects (`.O`) following AAELF32. Start with A32 integer code, AAPCS32 integer calling conventions, and soft-float object attributes. Add Thumb code generation and interworking once the A32 pipeline passes. The existing loader can already enter ARM and Thumb programs. [ELF for the Arm Architecture](https://github.com/ARM-software/abi-aa/blob/main/aaelf32/aaelf32.rst) · [AAPCS32](https://github.com/ARM-software/abi-aa/blob/main/aapcs32/aapcs32.rst)
- LOARM first emits the current version 1 `.ARM` executable with image base `0x00400100`, the existing CP/M-M3 base page and reserved transient stack. Startup code zeroes BSS. Record padding and BSS are outside the initialized image byte count. [Existing executable format and ABI](arm-abi.md)
- Use ordinary `.A` archives with short CP/M 8.3 member names. Store relocatable object members with their exact byte counts. Keep archive member alignment separate from CP/M's 128-byte record padding. ELF readers must bound all sections by the logical file and tolerate only the final record's unused bytes. Archive readers must validate member lengths before accepting final record padding. Compare host-extracted files after removing only known record padding. [GNU ar reference](https://sourceware.org/binutils/docs/binutils/ar.html)
- Use BDOS for sequential and random file records, and a reusable format reader for the assembler, linker and later inspectors. Keep working memory within the TPA, set and test capacity limits, and stream file data where appropriate. On malformed input, insufficient memory, full media or write protection, return to the prompt with a specific diagnostic and preserve the input and any previously valid output. Stage new outputs under temporary names and close and sync them before publishing.

The first native build should follow this shape at the CCP. The command spellings are proposed interfaces.

```text
ASARM HELLO.S
LOARM HELLO.ARM=HELLO.O
HELLO DAVID
```

## 11 — ASARM, the ARM assembler

Implement a two-pass assembler for a documented A32 subset sufficient to build the sample startup, HELLO, and a call to a symbol in another object. Support labels, comments, integer expressions, sections, alignment, initialized data, BSS space, public/undefined symbols and literal pools. Reuse familiar GNU assembler spellings where practical. Emit ELF symbols and relocations with file and line diagnostics for unsupported instructions, duplicate labels and out-of-range operands.

**Pass** — Assemble two independent CP/M source files on target. Read the extracted objects with GNU `readelf` and `objdump`. Compare the machine code, symbol values, section alignment and relocation records with equivalent GNU-assembled fixtures. A host linker must be able to consume the native objects before phase 12 is available.

## 12 — LOARM, the linker

Read multiple supported ELF objects, lay out `.text`, `.rodata`, `.data` and BSS, resolve symbols and emit the version 1 `.ARM` header and a text link map. Start with absolute references and A32 branch/call relocations required by the sample set. Add further relocation types when a fixture demonstrates the need. Verify alignment, branch reach, relocation bounds, entry address and the combined image, BSS and stack limit. Reject unsupported section or relocation types with the object and symbol name.

**Pass** — Build and run `HELLO DAVID` from source inside CP/M-ARM with ASARM and LOARM. Repeat with one native object and one host-generated object from the supported subset. Test missing and duplicate symbols, branch overflow, and an oversized image. Confirm the result agrees with the host fixture and returns via both normal return and BDOS 0.

## 13 — ARARM, the object library manager

Support archive create/replace, list, extract and delete with short filenames and deterministic metadata. Teach LOARM to extract members that resolve outstanding symbols, including dependencies between members. Start with member scanning. Add a standard symbol index when needed and test any emitted index with the host tools.

**Pass** — Build `LIBTEST.A` on target from two native objects. Link and run a client with LOARM, including a library-to-library symbol dependency. Exchange archives both ways with GNU `ar`, compare extracted member bytes, and confirm unused members stay out of the image. Test malformed archives and failed rewrites.

## 14 — SIZEARM, the segment inspector

Reuse the object and executable readers to report initialized file bytes, BSS requirements, entry state, load addresses and remaining TPA before the stack. Version 1 `.ARM` headers record total initialized bytes, so read a LOARM map for a separate text/data/BSS breakdown. Add archive-member summaries.

**Pass** — Reports agree with the link map and host `size` for fixtures with distinct segments and section alignment. Reject truncated headers and invalid maps.

## 15 — RELOC, executable relocation

Define a versioned relocation table with LOARM and the loader. Reuse the same checked relocation logic for RELOC and load-time relocation. Start with rebasing the supported absolute image references. Include the entry state and verify every relocation site, addend and destination range before applying changes. Retain support for fixed-address version 1 images.

**Pass** — Build one relocatable program, place it at two supported addresses in the TPA, run it at each and compare output and entry state. Corrupt relocation records must leave the executable and kernel intact. The fixed-address suite still passes.

## 16 — DDT-ARM, debugger and disassembler

Extend the existing image monitor with A32 and Thumb disassembly, image and symbol inspection, and controlled execution. Design a resident debug hook that can capture and restore a transient's register state across breaks and warm boots while leaving the CCP continuation valid. Add software breakpoints and single-step with defined behavior for branches, ARM/Thumb transitions, BDOS calls and target exit. Keep the first implementation within the transient's TPA.

**Pass** — Break at HELLO's entry, inspect and step across a BDOS call, resume, and return to the monitor. Exercise A32 and Thumb and confirm instruction bytes are restored after clearing breakpoints. Compare representative decoding with host `objdump`. The existing image-only monitor checks still pass.

## 17 — CLIB, the native C runtime

Build a small AAPCS32 soft-float `CLIB.A` using ARARM. Start with startup and BSS, command-tail arguments, exit, console and record-file I/O, memory and string functions, a bounded allocator and integer helpers. Publish the supported interfaces and the mapping between byte-oriented C I/O and CP/M records.

**Pass** — Link a host-compiled C object with the native runtime using LOARM. Run the program on target, pass command-tail arguments, create and reopen a file, compare its records independently, and return to the CCP. Exercise allocation failure and EOF.

## 18 — CC, a native C compiler

Choose a small licensable frontend and A32 backend after measuring their footprint. First support a freestanding C subset that emits ASARM-compatible assembly and links through LOARM and CLIB. Document the language features, diagnostics, integer model and resource limits. Add direct ELF emission or more language coverage after the native pipeline works.

**Pass** — Compile, assemble, link and run a multi-file C program entirely at the CCP. Compare results with the host cross-build and include diagnostics for invalid source. A compiler that builds one of the earlier tools on target is a subsequent bootstrap milestone.

## Evidence and rollout

Keep the host cross-build available as the bootstrap and interoperability baseline. For each phase, run host format tests, the real native workflow under QEMU on disposable images, and a Pi check when hardware is available. Record exact toolchain and build IDs, input files, transcripts, inspected artifacts and pending hardware checks. Add tools to local SD releases as their native acceptance gates pass. The Z80 guest and historical reference-system tests remain separate work.
