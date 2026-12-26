# Native development tools roadmap

Phases 11–18 extend CP/M-ARM from running native programs to building and debugging them on the Pi. Start with ASARM, LOARM and ARARM. Each phase delivers a separately testable native utility. Use the existing cross-build to bootstrap the tools and compare their results with GNU Arm binutils. A native test passes only when the target work runs through CP/M-ARM and uses files inside CP/M disk images.

Phases 11–13 have passed their QEMU and GNU Arm interoperability checks. Physical Pi verification is pending. See the [tool reference and demo](native-tools.md) and [implementation record](progress.md#1113--native-development-tools).

Phases 14–18 are available in the local kit. See the [tool guide](development.md) and [SDK reference](../sdk/README.md) for actual commands, supported formats and remaining checks.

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

## 17 — CLIB, shared native and GNU cross-development C runtime

**Goal:** One CP/M-ARM target C runtime usable both inside CP/M with ASARM, LOARM and ARARM and outside CP/M with existing GNU Arm Embedded tools on macOS, Linux and in a Linux Docker container. The same application C sources, public headers, ABI and library object format must work in both workflows. Cross-built applications run natively under CP/M-ARM, not on the host OS; optional host-native unit tests exercise pure code or a mock BDOS, not a second operating-system runtime.

### 17A — Historical interfaces and runtime scope

- Audit the original Digital Research CP/M-68K CLIB and CP/M-M3 application glue for reusable code, historical interfaces and redistribution terms. Prefer portable historical library sources where practical and permitted; document adaptations and any clean replacements. Do not redistribute unaudited historical sources.
- Use the existing [ARM ABI](arm-abi.md), little-endian AAPCS32, A32, base/soft-float calling convention and ELF32 ARM EABI5 relocatable objects. Preserve the historical numbered BDOS entry through base-page offset 0x28 and BDOS 50 for direct BIOS access. Keep the base-page pointer and historical C entry interfaces available through documented compatibility wrappers, including the existing Digital Research-derived utility shim where applicable. Do not introduce a Linux syscall layer, Circle/FatFs dependency or semihosting.
- Provide startup, BSS initialization, command-tail parsing into argc/argv, main invocation, orderly exit and BDOS 0, console and FCB-based record-file I/O, standard C streams (including a documented printf subset), memory/string functions, bounded allocation and integer/compiler helpers. Publish the supported standard headers and API/behavior matrix. Explicitly document unsupported features, integer/pointer widths, CP/M filenames and drive prefixes, FCB/DMA ownership, 128-byte records, text CR/LF and Ctrl-Z handling, binary padding/EOF, seek semantics, error handling, allocation limits and exit status behavior.
- Startup must handle both host- and native-linked images, copy the command tail before DMA reuse, respect the TPA and 16 KiB stack reservation, and flush/close owned resources before warm boot where applicable. Verify that GCC-generated code cannot silently depend on the host's libc or operating system.

### 17B — One compatible SDK and archive

Maintain one source tree with a shared public header set and identical exported runtime symbols. Package a portable, relocatable target archive, not separate incompatible native and cross libraries.

| Deliverable | Native CP/M distribution | GNU cross SDK |
|---|---|---|
| Runtime library | CLIB.A | Same CLIB.A (or a byte-identical libcpm.a alias) |
| Startup | CRT0.O | Same ELF32 CRT0.O |
| Public headers | CP/M-safe include files with 8.3 names | Same headers under an SDK include directory |
| Linking | LOARM (synthesizes v1 header) | GNU ld with CP/M linker script and GNU objcopy |
| Executable | NAME.ARM | Same checked v1 NAME.ARM format |
| Sources | CP/M-safe source files and build instructions | Canonical source tree, Makefile and cross-build instructions |

Use deterministic regular indexed archives, short member names and exact member sizes. Use GNU ar/ranlib/nm/readelf to validate ARARM output; validate GNU-produced archives in LOARM and ARARM. Test archive exchange without rebuilding or converting object members. Specify order of startup, application objects and libraries, and ensure only needed members are linked.

The existing native linker synthesizes its executable header, while the GNU image build currently uses a header section. Keep the reusable startup object separate from header generation: provide a GNU-only header object or linker-generated header, and ensure both paths produce exactly one valid v1 header with the same entry, initialized image bounds and BSS symbols. Preserve fixed-address loading at 0x00400100, and reject overlap with the stack. Keep ELF and map files for debugging and emit flat .ARM files for installation in CP/M images.

Use a documented GCC compile profile with a common A32/soft-float ABI, freestanding mode, no built-in host headers or libraries, no LTO, PIC/PIE, TLS or unwind tables initially, and supported relocation types. Audit generated references (e.g. __aeabi_* division and memory helpers); provide compatible implementations or package audited, compatible GCC support objects with their notices where appropriate. Do not assume arbitrary libgcc members or Newlib can be linked by LOARM. Extend native assembler/linker coverage as necessary for the agreed C runtime and representative GNU-produced objects; do not silently discard required relocations or sections.

### 17C — External GNU toolchain workflow

Deliver a standalone, versioned SDK directory usable without the CP/M kernel source tree or Circle build. Include public headers, CLIB.A, CRT0.O, GNU header/linker inputs, documented compiler flags, a sample application, a Makefile and installation/verification instructions. Provide a pinned Linux Docker build definition alongside the macOS and Linux host instructions. Use arm-none-eabi-gcc 16.2.0 and matching supported GNU binutils as the reference cross-toolchain; container and macOS/Linux builds must use compatible versions and ABI flags. Do not require a forked GCC, GNU linker or custom compiler backend.

Provide a straightforward GNU make-based build (proposed SDK interface):

```sh
make -f cpm-sdk.mk APP=HELLO SOURCE=hello.c
```

Document the equivalent individual commands: arm-none-eabi-gcc compiles C to ELF .o using the SDK headers and agreed flags; arm-none-eabi-ld (or the GCC driver with explicit freestanding link options) links CRT0.O, the application objects, CLIB.A and any explicitly approved helper library using the supplied CP/M linker script/header; arm-none-eabi-objcopy extracts the initialized .ARM image. Verify header and memory layout before installing with cpmtools. Avoid default GCC startup objects, libc and syscalls. The Docker build must expose the same artifacts to a mounted host output directory and not require privileged container access or a Pi.

### 17D — Native CP/M workflow

Provide a native build/reassembly recipe using ASARM/ARARM for the supported runtime bootstrap modules, or host-compiled C runtime objects packaged for native archiving and linking before CC exists. Clearly distinguish source modules assembled on target from those cross-compiled on the host. Phase 17 must not depend circularly on phase 18; full native compilation of CLIB's C sources is a subsequent self-hosting gate once CC can compile them. Assemble at least the startup and representative runtime module natively and archive/link representative modules with ARARM and LOARM. Supply CP/M-safe filenames and a reproducible native command sequence.

Support both a host-compiled application object linked on the CCP and a native-assembled application linked with the cross-built CLIB.A without format conversion. Use the same library API and behavior as the SDK. Phase 18 must enable C application compilation on target and progressively rebuild CLIB itself with CC.

### Acceptance — mandatory dual-toolchain interoperability

| Build / link path | Required evidence |
|---|---|
| macOS GNU compiler + GNU linker + shared CLIB | Standard C sample cross-builds, validates and runs in CP/M-ARM |
| Linux GNU compiler + GNU linker + shared CLIB | Same source, headers, flags and runtime behavior |
| Docker GNU compiler + GNU linker + shared CLIB | Pinned reproducible build, same target formats and behavior |
| GNU-compiled application object + LOARM | Native link consumes GNU objects and archive directly and runs |
| Native ASARM object + GNU linker | Host link consumes the unchanged native object and runtime archive and runs |
| Native ARARM archive + GNU linker; GNU archive + LOARM | Bidirectional archive and symbol interoperability with exact member bytes |

Run the same application source for each cross host. Exercise command-tail arguments, initialized data, BSS, console output, creation/read/seek/close of CP/M files, integer helpers, allocation failure and EOF, verify file records independently with cpmtools, and return to the CCP. Run the native round-trips with matching externally visible results. Check headers, relocations, unresolved symbols, archive member bytes, entry/stack bounds and absence of host OS dependencies with GNU tools. Tests must verify actual .ARM execution, not merely successful compilation. Produce identical outputs where deterministic build results permit; investigate and document any benign byte differences, and require identical ABI and runtime behavior regardless.

Add explicit host SDK, Docker build and QEMU interoperability test targets and stage the SDK as a separately versioned local artifact alongside the bootable release. Preserve existing regressions. Record macOS, Linux and Docker checks separately, plus physical Pi checks; a missing host environment or Pi test is pending, not passing.

## 18 — CC, port an existing native C compiler (TinyCC first)

**Goal:** Port an existing mature, compact C compiler to run natively as a CP/M-ARM transient on the Raspberry Pi 3. Do not write a new compiler frontend, preprocessor, optimizer or ARM code generator. TinyCC (TCC) is the preferred candidate because upstream already has an AArch32 backend and relocatable ELF object output. The port must use phase 17's shared CLIB and preserve the existing historical BDOS interface.

References: [TinyCC upstream source](https://github.com/TinyCC/tinycc) and [TinyCC documentation](https://www.bellard.org/tcc/tcc-doc.html).

### 18A — Audit and pin the compiler

- Select and checksum-pin an upstream TinyCC release/revision after checking its ARM EABI backend, base/soft-float output, compiler dependencies, source and runtime-component licensing and compatibility with the phase 17 SDK. Record upstream notices and static-linking/redistribution obligations; keep local patches independently reviewable.
- Establish a host baseline with the existing GNU Arm cross-toolchain. Measure target executable size, heap/high-water memory and object sizes for representative C programs against the 16 MiB TPA and reserved stack. Audit compiler-generated relocations, symbols, calling conventions and required runtime helpers against the native linker and CLIB. Verify soft-float and A32 code generation rather than assuming the upstream ARM target defaults match CP/M.
- If TinyCC cannot be made to fit or has an incompatible mandatory dependency, document the measured blocker and evaluate another existing compiler with an ARM backend before proposing a change in direction. Do not fall back to developing a new compiler.

### 18B — Port the compiler host environment to CP/M

- Bootstrap a static native `CC.ARM` binary with arm-none-eabi-gcc 16.2.0 and phase 17 CLIB; UPSTREAM version and local patch revision must be queryable. The compiler executes directly on AArch32 under CP/M and reads and writes only CP/M files via CLIB and numbered BDOS calls. No Linux, host compiler service, CPU emulation, POSIX kernel, Circle-specific APIs or semihosting at runtime.
- Reuse the existing TinyCC frontend, preprocessor, ARM code generator and ELF object writer. Start with compile-only operation (`-c`) and use LOARM for final linkage. Disable or isolate unsupported host features such as shared libraries/dlopen, in-memory execution, subprocesses, Unix signals and mmap-based execution rather than implement a fake POSIX operating system. Identify CLIB gaps (e.g. buffered files, seek, printf, allocation and diagnostics) and fix them once in the shared runtime so external GCC programs benefit as well.
- Adapt path lookup, includes, output names, diagnostics and temporary files to CP/M drive/user areas and 8.3 filenames. Provide a deterministic source/header filename mapping where upstream names exceed CP/M limits, preserving include semantics and original source bytes where possible. Support standard SDK headers, local includes and explicit include-drive search. Document disk space and memory limits; avoid depending on directories or case-sensitive filenames.
- Use CP/M command-tail argument parsing, including its uppercasing and length limits. Adopt predictable CP/M-friendly flags and response files if necessary for long invocations. Close and sync output before publication; retain previous valid output on compilation, disk-space or write failures. Ensure failed compilations and exhausted memory return safely to the CCP.
- Verify that emitted objects contain supported little-endian ELF32 ARM EABI5 relocations, base AAPCS32 calling conventions and usable sections/symbols. Add required LOARM relocation support and CLIB/compiler helper routines based on actual compiler-produced fixtures. Preserve compatibility with GNU Arm tools and don't introduce a TinyCC-only object format.

### 18C — Native development workflow

Proposed CCP workflow (adapt actual command options to the selected port):

```text
A>ED HELLO.C
A>CC -C HELLO.C
A>LOARM HELLO.ARM=CRT0.O,HELLO.O,CLIB.A
A>HELLO
Hello from CP/M-ARM!
```

The output of CC is a relocatable object; ASARM is not required when TinyCC emits ELF directly. Continue supporting ASARM for handwritten assembly and ARARM for libraries. A later convenience compiler-driver feature may perform linking itself or arrange a CCP batch job, but the initial release shall not require subprocess execution or a second transient loaded over the compiler.

### Acceptance — native port and interoperability

- Cross-build the compiler on the Mac and package it with the phase 17 runtime, headers, documentation and a native build demo. Record the upstream revision, changes, notices, executable size and peak TPA consumption.
- Compile a multi-file C application entirely inside CP/M-ARM, using the ported compiler and SDK headers. Include preprocessor macros/includes, static and global data, function calls, pointers/structures, integer arithmetic, allocation and standard C console/file I/O. Link with LOARM and CLIB.A, run the resulting .ARM and independently verify any written records with cpmtools. Compare behavior with the same C source cross-built by GCC.
- Extract native CC-produced objects and link them with GNU Arm tools unchanged. Link a mixture of native CC, ASARM and GNU GCC objects, including library members, on CP/M using LOARM. Verify the ABI, required helper resolution, relocations, entry and memory bounds with GNU tools and execute the mixed images.
- Exercise invalid source, missing headers, malformed arguments, memory exhaustion, full and read-only drives. Preserve prior output and input source files and return to the CCP with meaningful diagnostics.
- Recompile representative CLIB C modules natively, archive them with ARARM, link client programs both with LOARM and GNU ld, and compare behavior with the cross-built CLIB. Expand coverage until a full native CLIB rebuild is supported; record any modules still requiring GCC and why.
- Run the real native compile/link/run pipeline in QEMU and on the physical Pi, including cold-boot execution of the generated program. Record build IDs, exact inputs, diagnostics, RAM/disk footprint, transcripts and independent file checks. Unrun hardware tests remain pending.

**Follow-on self-hosting gate:** Once the port and CLIB cover the compiler's own source requirements, rebuild TinyCC itself inside CP/M-ARM using CC, LOARM and ARARM. Run the resulting second-generation compiler against the same regression programs. Track any remaining upstream language/runtime requirements separately; successfully running a cross-bootstrapped native compiler is not by itself proof of self-hosting.

## Evidence and rollout

Keep the host cross-build available as the bootstrap and interoperability baseline. For each phase, run host format tests, the real native workflow under QEMU on disposable images, and a Pi check when hardware is available. Record exact toolchain and build IDs, input files, transcripts, inspected artifacts and pending hardware checks. Add tools to local SD releases as their native acceptance gates pass. The Z80 guest and historical reference-system tests remain separate work.
