# CP/M-ARM development tools

The local SD kit and disposable interactive QEMU disk include SIZEARM, RELOC, DDT-ARM, TinyCC 0.9.27 as CC, and the shared CLIB runtime. See the [assembler, linker and archive guide](native-tools.md) and the [cross SDK](../sdk/README.md).

## 14–15 · Inspect and relocate an image

```text
ASARM DEVHELLO.S
ASARM PRINT.S
ASARM MORE.S
ARARM R DEMO.A PRINT.O MORE.O
SIZEARM DEVHELLO.O
SIZEARM DEMO.A
LOARM -R DEMO.ARM=DEVHELLO.O,DEMO.A
SIZEARM DEMO.ARM
RELOC OTHER.ARM=DEMO.ARM,0X500100
DEMO DAVID
OTHER DAVID
```

SIZEARM reads ELF32 objects, regular archives and version 1 or 2 ARM images. It reads a same-stem LOARM map when one exists. Supply `SIZEARM IMAGE.ARM OTHER.MAP` to choose an explicit map. A version 1 file without a map can report initialized bytes and the entry, with BSS unknown. LOARM maps report the initialized range, per-class contents, BSS span including inter-section padding, input sections, and the stack limit. A version 2 executable can report its full memory span from the header alone.

`LOARM -R` writes version 2. `LOARM` without the option still produces version 1. Version 2 uses the first six version 1 header words and appends four little-endian words.

| Offset | Meaning |
|---|---|
| 24 | BSS start offset from the selected image base |
| 28 | Bytes in the BSS span |
| 32 | Count of relocation sites |
| 36 | Reserved zero word |

The initialized bytes include the header. The initialized image is followed immediately by the relocation table, a sorted sequence of unique four-byte-aligned offsets to image-relative absolute address words. Those words already contain addresses at the header's selected base. The table excludes the header, fixed constants and rebasing-invariant offset and branch relocations. The stored entry's low bit carries instruction state. RELOC adjusts the stored addresses and entry after validating every site and value. Allowed bases are `0x00400100 + k × 4096` with room below `0x013FC000` for the image, table and BSS. The base page and transient stack stay at their ABI addresses. The loader applies the same checks, enters at the selected base, and zeros the version 2 BSS before transfer. RELOC does not create a new map. A map for the original base is rejected if passed for the rebased image. The native assembler and linker generate A32. The loader and v2 header can describe a Thumb entry.

## 16 · Inspect and debug a transient

```text
DDT HELLO.ARM
L
G DAVID
R
T
G
Q
```

The image monitor retains `E`, `D`, `S`, `X` and `Q`. `L [address]` prints opcode bytes as a word and the mnemonic for a supported A32 or Thumb instruction, with a raw directive for other encodings. Without an address it starts at the declared entry. Use address bit 0 to select Thumb explicitly. `Y FILE.O` lists defined public ELF symbols as section-relative values.

The image monitor's `G [arguments]` starts the resident debugger at the target's entry before its first instruction. At `DBG>`, `R` displays core registers and CPSR, `B address` sets one software breakpoint, `C` clears it, `T` single-steps a supported instruction and `G` resumes. The breakpoint is consumed on a stop and its original instruction bytes are restored. The debugger executes target instructions natively. Stepping uses a temporary stop at the predicted next instruction. It handles common A32 and Thumb branches, register exchanges and a call through the base-page BDOS pointer. Some PC-writing instructions, Thumb IT blocks, unsupported Thumb-2 encodings, self-branches and a step that leaves the image require `G` or an explicit breakpoint. A normal return or BDOS 0 brings back the resident prompt. `Q` or Ctrl-C returns to the CCP. Other processor faults follow the platform trap path. Attach to or restart a different transient from the CCP.

## 17–18 · Compile C at the CCP

```text
CC -V
CC -C SAMPLE.C
CC -C HELPER.C
LOARM SAMPLE.ARM=CRT0.O,SAMPLE.O,HELPER.O,CLIB.A
SAMPLE DAVID
TYPE C:SDK.TXT
SYNC
```

CC can write the object to another drive using `-O C:FILE.O`. It accepts one explicit include drive via `-I B:`, checks the source drive for quoted local headers, and searches A for SDK headers. The frontend, preprocessor, A32 backend and ELF writer come from upstream TinyCC 0.9.27. The CP/M port changes file access and output publication, emits EABI5 with the base argument convention, and corrects a legacy A32 compare encoding rejected by Cortex-A53. The supported native workflow is compile-only. The bootstrap uses existing GNU runtime helpers for the compiler itself. The sample and cross SDK use the shared CP/M runtime and integer helpers.

Run `make sdk` to stage the standalone versioned host SDK, `make sdk-test` to build its GNU sample on the local host, and `make sdk-container` to build the same sample from the pinned Linux container. Set `CONTAINER=podman` to use Podman. Run `make qemu-devtools qemu-sdk` for the resident debugger, relocation, and native/GNU compile and link tests. The QEMU SDK suite also runs the sample artifacts in `build/linsdk` and `build/ctnsdk` when present. See [SDK API and file semantics](../sdk/README.md) and [TinyCC source notices](release-sources.md).

The SDK's `native-src` directory supplies the C runtime modules with CP/M-safe include names, plus `CRT0.S` and the shared bootstrap `AEABI.O`. Compile START, MEMORY, STRINGS, FILES, NUMBER, FORMAT and UTILITY with CC, assemble CRT0 with ASARM and make a runtime archive with ARARM. Include `AEABI.O` when creating the archive. The suite builds that archive on the CCP and runs client programs linked against it by both LOARM and GNU ld. Reassembling the low-level helper object inside CP/M and rebuilding TinyCC itself are follow-on gates. Physical Pi acceptance is pending.
