# FEAT-05 — Run CP/M-80 applications from the native CCP

The built-in runner is implemented. Host, QEMU and independent CP/M 2.2
results are recorded in the [release matrix](release-matrix.md). See the
[operator guide](z80.md) for launch and application import. The user reported that ZHELLO works on the Pi. WordStar and SuperCalc2
passed QEMU testing. Their physical Pi acceptance remains pending.

## Deliverable

Run CP/M-80 2.2 transients directly from the native CP/M-ARM command
prompt. The CCP resolves the command and starts the built-in Z80 runner
for a selected `.COM` file. On exit, the runner returns to the native CCP.

```text
A>WS
A>B:SUPERCALC.COM
A>C:HELLO.COM DAVID
```

The SuperCalc filename depends on the edition
imported. Loading a program from B: leaves the initial default drive at the
invocation drive, A: in the example. Switch to B: first if the application
expects its companion files on its default drive.

| Command | Dispatch rule |
|---|---|
| `FOO` | Preserve CCP built-ins and existing native/submit resolution. If that finds no candidate, look for `FOO.COM` in the same eligible drive and user scope. |
| `FOO.COM` | Select the Z80 runner for that exact file, even if `FOO.ARM` exists. |
| `FOO.ARM` | Select the checked native ARM loader for that exact file. |
| Recognized candidate fails to load | Report the selected file's error. Do not fall through to a different executable. |

A CP/M-80 COM contains raw machine code. Its bytes do not reliably identify
the CPU. The extension selects the execution path. Reject recognizable
incompatible executable headers, including native ARM images renamed to
`.COM`. Document that older headerless binaries for other architectures
require the user to confirm their origin. Retain existing diagnostics for
unsupported explicit suffixes and apply fallback only after a clean
not-found result.

```text
Native CCP → built-in Z80 runner → private 64 KiB Z80 address space
                                     │
                             CP/M-80 ABI traps
                                     │
                          CP/M-ARM BDOS and BIOS
                                     │
                         Mounted drives and console
```

Only the application CPU executes under emulation. A synthetic page zero,
BIOS jump table and a small reserved area provide the CP/M-80 entry points
and data expected by transients. The native CCP remains the sole command
processor and the native BDOS owns all file operations. No guest system
image, disk-image mount, CCP, BDOS binary or machine-specific I/O device is
required.

## What CPMemu contributes

The reference review used the files visible on `master`, with
`13ab76ce9c9d675b71132bd7c0b8ceb479c8efd0` at the head of the inspected
[commit history](https://github.com/rsta2/cpmemu/commits/master/).

| Finding | Decision for CP/M-ARM |
|---|---|
| Lin Ke-Fong's `z80emu` is a portable C interpreter with configurable memory and I/O hooks. Its README reports ZEXDOC and ZEXALL results. [Core notes](https://github.com/rsta2/cpmemu/blob/master/README.z80emu) · [CPU source](https://github.com/rsta2/cpmemu/blob/master/z80emu.c) | Evaluate the CPU core first. Make memory, registers and callbacks instance-owned and run the instruction exercisers against the integrated revision. Add an instruction-boundary trap hook so a call entered mid-slice cannot execute past a service entry before dispatch. |
| CPMemu initializes the CPU and executes it in bounded cycle slices, with host maintenance between slices. [Execution loop](https://github.com/rsta2/cpmemu/blob/master/z80computer.cpp) | Use short slices and call the existing CP/M-ARM service path between them. Measure monitor break and background service latency on Pi. Keep terminal and board support in the existing platform adapter. |
| CP/M's page-zero jumps and 17-entry BIOS table provide observable ABI behavior. CPMemu loads the historical system and dispatches synthetic I/O ports to console and RAM disks. [Memory](https://github.com/rsta2/cpmemu/blob/master/z80memory.cpp) · [Guest BIOS](https://github.com/rsta2/cpmemu/blob/master/system/bios.asm) · [Ports](https://github.com/rsta2/cpmemu/blob/master/z80ports.cpp) | Use the jump-table structure as a reference and service its entries from host code. Use CP/M-ARM's geometry and terminal profiles. Keep CPMemu's guest system, fixed disk geometry, RAM disks and port protocol outside this port. |

Audit the candidate core, headers, generated tables, table generator and
test binaries individually before importing or distributing them. Stange's
wrapper files carry their own permissive notices and the CPU core has its
own attribution and permission wording. Pin audited sources and checksums,
retain notices and document how tables are generated and checked. Use
original CP/M-ARM fixtures and a separately obtained CP/M-80 2.2 reference
system for comparison. [Digital Research system organization](https://colecoadam.net/manuals%20%26%20docs/CPM%202.2%20Manual%20%28Digital%20Research%29.pdf#page=136) ·
[Digital Research BIOS and disk parameters](https://www.gaby.de/cpm/manuals/archive/cpm22htm/ch6.htm)

Use the differential tests to improve the native compatibility matrix as
well. Compare guest-visible error codes, console status and control-key
behavior, directory search results and record boundaries with an
independent CP/M-80 installation. Record which differences belong in the
Z80 ABI adapter and which expose a shared native BIOS or BDOS defect.
Re-test any shared fix with native ARM transients.
[Existing compatibility matrix](compatibility.md)

## FEAT-05.1 — CPU, loader and CP/M-80 entry

- Link the interpreter and C service adapter into the AArch32 kernel.
  Hook the CP/M-M3 CCP overlay at the resolved transient dispatch, reusing
  its drive/user lookup, argument parsing and SUB handling. Give the CCP
  a separate internal COM entry and keep native BDOS 59 ARM-only. Use a
  checked TPA-backed allocation for 64 KiB of guest memory and any
  BIOS DMA bounce buffers. Keep lifecycle state outside guest memory and
  clear it on all CCP return paths. Confirm the linked kernel still fits
  below the host TPA. Keep Circle types behind the existing C boundaries.
  [CCP overlay](../cpm/m3-ccp.patch) · [Native loader](../cpm/native.c)
- Load the selected `.COM` through native BDOS OPEN, SETDMA, READ and CLOSE.
  Bound each 128-byte record against the guest load ceiling before copying. Reject
  empty, oversized and unreadable files and checked ARM images renamed to
  `.COM`. Headerless COM files have no general content signature, so the
  selected extension identifies the intended execution mode.
- Initialize a fresh guest address space. Load at `0100h` and document
  the fixed high-memory layout for the BIOS table, BDOS entry, guest tables
  and initial stack with a zero return address. Set `0000h` to jump to
  WBOOT, `0005h` to jump to the synthetic BDOS entry, and initialize
  `0003h` IOBYTE and `0004h` user/drive byte. Populate CP/M-80 default FCBs
  at `005Ch` and `006Ch` with their traditional overlap and put the
  application's tail and initial DMA at `0080h`. Use only arguments after
  the application name. Cap and terminate the tail according to the
  documented CP/M-80 layout.
- Trap before execution at the synthetic entries. Account for both CALL
  and tail jumps through the table, preserve the applicable registers and
  flags, and emulate the return through the guest stack. Implement BDOS 0,
  RET to zero and BIOS BOOT/WBOOT as exit routes to the native CCP. Give
  HALT with no wake source, unsupported ports and unsupported service
  entries deterministic diagnostics and a clean exit or documented error.
  All guest CPU accesses use the 16-bit address space. Validate full
  service buffers with wider arithmetic before touching native memory,
  including the stack return, 128-byte DMA, FCB spans and bounded
  dollar-terminated strings. Keep service memory separate from the
  application's writable transfer buffers.
- **Pass** — Run CPU exercisers and first/last-address, prefix and stack
  tests. Run a small original COM that checks page zero, tail and default
  FCBs, prints via BDOS and exits. Run the same COM on independent CP/M-80
  2.2 and compare results. Exercise bad load sizes, invalid buffers,
  unsupported operations and successive launches. Verify bare-name fallback,
  explicit suffixes, drive prefixes, user areas, built-in and SUB handling,
  and .ARM/.COM collisions. Verify a malformed `HELLO.ARM` reports its own
  error when `HELLO.COM` also exists, and a renamed ARM image never enters
  the guest. Retain native loader regressions for BDOS 59.

## FEAT-05.2 — Translate BDOS file operations

- Define a function-by-function matrix of CP/M-80 input registers
  (`C` for function and `DE` or `E` for arguments), output registers
  (including `A` and `HL` where required), flags, buffer changes, return
  codes and host counterpart. Return CP/M 2.2's `0022h` on guest BDOS 12.
  Keep the native ARM version and extension ABI. Dispatch by an explicit
  classic allowlist so a guest function number cannot reach native
  execution, debugger or monitor extensions.
- Cover drive select, current drive, login and read-only vectors, disk
  reset and user areas. Forward file open/close, search first/next,
  create/delete/rename, file attributes, sequential and random record
  I/O, size, set-random-record and zero-fill writes through native BDOS.
  Check each call's actual data layout, return codes and side effects
  against the Digital Research reference and the local implementation.
- Marshal the guest FCB, directory records and DMA through validated ARM
  buffers. Preserve guest-visible FCB mutations, including extent and
  current record fields, attribute bits and the exact random-record byte
  layout. Handle function-specific spans, including sequential FCBs and
  the second name in a rename. Keep a stable host Search First buffer
  across Search Next calls. Return its index and matching directory
  record to guest DMA without interleaving an unrelated directory scan.
  Test copied FCBs and overlapping default FCBs against the reference.
- Provide guest-resident CP/M-80 table snapshots for pointer-returning
  calls. The pinned M3 BDOS omits function 27 (allocation vector) and
  implements function 31 by copying its DPB to a caller buffer. Export a
  narrowly scoped read-only snapshot of native allocation state where
  needed; serialize the guest DPB byte by byte with the actual mounted
  geometry. Return guest addresses in HL. Never expose ARM addresses,
  native structures or alignment padding through guest registers or DMA.
  Document the 8 MiB image geometry and test multi-extent cases with
  16-bit allocation entries. [Numbered compatibility calls](compatibility.md)
- Define ownership and cleanup for native drive, user, DMA, search and
  BIOS state. Use an explicit guest-session context and a TPA-owned native
  transfer buffer. Audit M3 fatal disk/error and console warm-boot paths
  that can leave a native transient by nonlocal return. Any resident
  cleanup must run on normal exit, errors and monitor abort, before the
  TPA is reused. Respect media and software write protection, report
  failures and flush completed writes through the native BIOS. Use fresh
  login state after media changes and reject resume with stale FCBs.
- **Pass** — Copy records across A:/B: in a nonzero user area through a
  guest fixture. Compare sequential/random data, directory search,
  negative return codes and FCB bytes against CP/M-80 2.2. Read the result
  in native CP/M-ARM and verify exact contents with cpmtools. Exercise
  missing files/drives, full media, read-only drives and file attributes,
  incomplete writes and flush errors. Verify unaffected files, the
  invocation drive and user, and subsequent native commands.

## FEAT-05.3 — Translate BIOS and integrate console and monitor

- Implement standard CP/M-80 BIOS table entries 0–16 with guest registers
  and status conventions. Route CON*, LIST, READER and PUNCH through
  current numbered BIOS services, retaining system AUX routing. Translate
  HOME, SELDSK, SETTRK, SETSEC, SETDMA, READ, WRITE and SECTRAN with scoped
  guest transfer state, validated DMA and guest-encoded DPH/DPB tables.
  Use the numbered native BIOS dispatcher for device calls. Use the same
  record read path as the native disk BIOS with scoped guest transfer state
  for direct sector reads. Preserve native sector numbering.
  Return documented statuses for unavailable devices. Publish a table of
  supported, partial and unsupported operations and their errors.
- Support direct BIOS reads with the actual mounted geometry. In the
  first release, fail direct BIOS sector writes with a documented BIOS
  error; ordinary writes through BDOS remain supported. Raw writes
  require separate proof of write protection, allocation coherence and
  directory/login invalidation before enabling them. Never hand guest
  code a shared native DPH pointer or allow a direct BIOS session to leave
  native BDOS using stale drive or DMA state.
- Route BDOS console calls through existing services, adapting
  CP/M-80 character, status, direct I/O and buffered-input behavior as
  needed. Use scoped raw console ownership where necessary to deliver
  Ctrl-C and editing keys to guest applications. Preserve CP/M-80
  control-key semantics per call. Use FEAT-01 terminal personalities for
  HDMI and match the serial terminal to the installed application's
  configuration. Record the exact setup for each tested app.
  [Terminal profiles](terminal.md) · [Auxiliary ABI](aux-abi.md)
- Run host maintenance at interpreter slice boundaries and while waiting
  for input. The current monitor and background gates check for a running
  ARM transient. Teach those gates to recognize a guest session and use
  its explicit safe points outside BDOS/BIOS critical sections. Verify
  media changes invalidate old guest sessions and that every exit releases input ownership and
  restores usable native-console state. [Monitor](monitor.md)
- **Pass** — Run the existing [Z80 BIOSTEST](../tests/reference/z80/biostest.asm)
  and fixtures for direct console and disk entries, indirect BIOS jumps,
  invalid drive/track/sector and DMA. Confirm rejected direct writes leave
  media intact. Test ordinary input, terminal control sequences and AUX
  bytes through the appropriate calls. Break and continue a compute-bound
  guest and one waiting for input, then abort and run native DIR and TYPE.
  Check storage and network servicing while a guest runs.

## FEAT-05.4 — Application and release acceptance

- Stage the Z80-enabled kernel, original test COMs, provenance notices and
  an operator guide through the existing release procedure. Build with the
  pinned GNU ARM toolchain and add `make test-z80` and `make qemu-z80`
  targets. Extend staged-kit verification and the release compatibility matrix. Keep the
  normal build independent of external CP/M-80 system and commercial
  application files. Document local import into a disposable copy of an
  existing CP/M disk, including companion files and terminal setup.
- On QEMU and a spare Pi card, test an authorized WordStar CP/M-80 release
  by editing, saving and reopening a file. Test an authorized SuperCalc
  CP/M-80 release by entering values and a formula, checking the result,
  and saving and reopening the sheet. Exercise HDMI/USB and serial. Close
  the application, verify a native CCP prompt and media sync, cold-boot
  and reopen both files. Verify files on the same mounted drives with
  native tools where applicable and independently with cpmtools.
- Record exact application versions and hashes, terminal mode and geometry,
  build ID, QEMU version, Pi model, transcripts and post-sync image checks.
  Record observed guest calls and remaining unsupported calls or features
  for each title. Keep unavailable binaries, unrun checks and failed
  workflows explicit in the compatibility matrix. A passing assembly
  fixture establishes its own coverage. WordStar and SuperCalc each
  require a separate result.
