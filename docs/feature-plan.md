# CP/M-ARM | Feature roadmap

This is a separate implementation track alongside the numbered [base system plan](plan.md) and [native development tools roadmap](native-tools-plan.md). Feature identifiers remain stable; they do not renumber phases 01–18. FEAT-01 is implemented and verified on the host and in QEMU. Its physical Pi acceptance is pending. FEAT-02 and FEAT-03 provide the resident monitor and runtime USB/SD image mappings. FEAT-04 implements the Ethernet and clock paths. See the [operator guide](monitor.md) and recorded acceptance results for current coverage.

Keep the Raspberry Pi 3B/3B+ AArch32 bare-metal target, GCC 16.2.0, Digital Research-derived CCP/BDOS, existing ARM application ABI, and QEMU regressions. Keep Circle and FatFs behind the portable C BIOS boundary. Implement and record each feature independently; do not require completion of the native toolchain to start these features.

## FEAT-01 — Configurable multi-emulation text console

The [terminal guide](terminal.md) records the current implementation, operator controls, protocol coverage and remaining physical checks.

**Goal:** Present a configurable text terminal on HDMI with USB keyboard input, defaulting to 80 columns by 25 rows, with runtime-selectable VT102, VT52, VT320 and ADM-3A terminal personalities. Terminal personality and screen geometry are independent settings.

### Design and scope

- Provide a portable C terminal model sized from the configured column and row counts (2,000 cells at the default 80x25), with attributes, cursor, scrolling margins, mode and parser state, independent of the Pi display and USB classes. Validate both dimensions and bound allocation; render the logical grid using an appropriate bitmap font and scaling/letterboxing. Do not infer grid size from HDMI pixel resolution or terminal personality.
- Implement CR, LF, BS, TAB, BEL, wrap, cursor movement/addressing, erasure, scrolling, reset and applicable character attributes. Derive each personality's escape sequences, keyboard codes, character sets, status/device replies and C0/C1 control handling from its original terminal documentation. Maintain a per-mode supported/unsupported sequence matrix. Include VT102/VT320 applicable editing sequences and VT320 7-bit/8-bit control handling; do not advertise 132-column, graphics or other unimplemented capabilities.
- VT52 and ADM-3A must have their own cursor addressing and key behavior, not aliases for ANSI. Reject or safely ignore unsupported and incomplete sequences; bound sequence lengths and parser buffers.
- Map USB cursor, function and keypad keys to the selected terminal protocol while retaining US/UK/FR keymap selection. Preserve Ctrl-C, input status/lookahead and blocking console semantics. Terminal replies enter the input queue without being echoed or interpreted as physical break keys.
- Retain a serial-only console and byte-transparent UART output: transmit application escape sequences once, leaving an external terminal to interpret them. Avoid duplicate answers when both local and external terminals are active; document console ownership/selection and retain existing serial fallback.
- Keep standard CONIN/CONOUT/CONST and BDOS calls unchanged. Provide a documented, queryable CP/M-ARM extension through the existing BDOS 50 direct BIOS interface (allocate numbers only after auditing existing and upstream assignments). Provide a native utility, provisionally `TERM.ARM`, to query or set the personality. Read the initial personality and geometry from CPM.INI. Mode switches reset parser/key state and redraw or clear the display predictably without rebooting, changing the configured geometry or changing disk state.

### Boot configuration

Extend the existing FAT32-root `CPM.INI` with an optional, backward-compatible `[console]` section. Proposed keys and defaults:

```ini
[console]
terminal=VT102
columns=80
rows=25
```

- `terminal` selects the protocol and keyboard behavior only; allowed values are VT102, VT52, VT320 and ADM3A (ADM-3A).
- `columns` and `rows` independently select the logical text grid, not the HDMI pixel resolution. Support 80x25, 80x24 and other validated sizes (including 132-column grids once supported). No geometry selects or changes an emulation, and no emulation selects or changes the geometry. A terminal's geometry-changing escape commands must not override the configured size; document any resulting historical limitations.
- Existing CPM.INI files containing only `[drives]` retain the default console. Extend configuration parsing without changing existing drive mapping semantics. Independently validate each console setting, report invalid or unsupported values and fall back to its documented default (or the complete default geometry when the combined size cannot be rendered safely); a malformed console setting must not prevent the system disk from mounting.
- Query both the active terminal personality and actual grid dimensions with TERM. Runtime changes to personality preserve geometry. The initial requirement is configuration-based sizing at boot; any future runtime resize operation must remain independent of terminal selection.

Proposed operator interface:

```text
A>TERM
VT102 80x25
A>TERM VT52
A>TERM VT320
A>TERM ADM3A
A>TERM VT102
```

### Acceptance

- Host tests compare the exact screen grid, cursor, attributes, reply bytes and key sequences to golden fixtures for each of the four personalities; test wrap and scroll at the configured boundaries, mode switching midway through a sequence, invalid and fragmented input, and redraw. Exercise all four personalities at both 80x25 and 80x24, verify switching mode preserves grid size, changing size across boots preserves the personality, and missing/invalid console settings fall back without affecting drive mappings. Repeat for each additional supported geometry.
- QEMU uses native CP/M applications calling normal BDOS/BIOS console services to test cursor positioning, screen editing, status and mode switching; verify UART output and existing CCP, ED/PIP and native program regressions. Inspect the actual modeled screen rather than inferring HDMI behavior from serial output alone.
- On a Pi, boot with at least two configured geometries and verify the grid is readable at supported HDMI resolutions, terminal selection is independent of geometry, and all four modes behave as documented with terminal test programs, cursor/keypad keys work, keyboard removal/reinsertion and serial-only fallback work, and a full-screen CP/M application can use the selected personality. Record transcripts/screens and precise unsupported sequences.

## FEAT-02 — Resident break monitor

[Monitor commands and supported break paths](monitor.md)

**Goal:** Enter a resident system monitor while CP/M is running, using a configurable break interrupt or an explicit CP/M call, to inspect the machine and manage virtual disk media without rebooting the Pi.

### Design and scope

- Keep monitor code, saved context, stack and buffers outside the TPA. Reuse a single resident context/exception mechanism with [phase 16 DDT-ARM](native-tools-plan.md#16--ddt-arm-debugger-and-disassembler); the monitor is system administration and inspection, DDT is the transient debugger.
- Use Ctrl+Alt+Pause as the USB monitor chord. With `BREAK ON`, it should open the monitor at the idle CCP prompt and suspend a running native program. With `BREAK OFF`, it should leave both contexts running. Detect and debounce the chord before terminal encoding and keep Ctrl-C and ordinary terminal escape sequences unchanged. [BUG-02 tracks CCP shortcut support](bugs.md#bug-02--monitor-break-chord-does-not-open-the-monitor).
- Capture a true AArch32 interrupt/exception context (general registers, SP, LR, PC, CPSR and instruction state; save additional architectural state if enabled). The interrupt handler only records a request or captures context; enter the monitor on a dedicated stack at a verified safe point. Defer entry during non-reentrant BDOS/BIOS, FatFs, USB, cache or critical interrupt operations. Demonstrate break from a CPU-bound ARM and Thumb transient and distinguish pending, stopped and resumable states.
- Provide a versioned, capability-discoverable CP/M-ARM service using BDOS 50 and the existing packed direct-BIOS block. Allocate non-conflicting extension function numbers after audit, validate lengths, pointers and return codes, and retain all existing historical functions. A native `MON.ARM` utility (proposed name) enters the monitor, displays its status and configures/enables/disables the break trigger; provide a C and assembly example. Allow a recovery path if the chosen key is unusable.
- Supply a separate monitor prompt, status, help, register display, bounded memory examination and drive listing. Begin with read-only examination of validated mapped RAM, primarily the TPA; reject MMIO, invalid addresses and protected system regions by default. Memory writes, arbitrary execution, breakpoints and single-stepping are separate explicitly controlled debugger work. Save/restore the local terminal state and define serial redrawing behavior on exit.
- Support explicit continue or abort to CCP/warm boot. Continue must restore the interrupted application's context and console state, with no TPA overwrite. Do not recursively run CCP or launch a transient on top of the suspended one. A failed sync, unsafe context or media change must prevent an unsafe resume.
- Provide disk-image listing, attach/swap/detach and sync operations using the shared record API; begin with existing SD-hosted images, then add USB volumes in FEAT-03. A: stays pinned to the system SD image initially. Media inspection is safe while stopped; mount-changing commands require a quiescent CCP boundary or explicit abandonment of the transient. Flush and close affected media, invalidate both BIOS and BDOS login/allocation/directory state, reset DMA/selection as needed and start a fresh CCP session before accepting new I/O. An interrupted application's stale FCB must never be allowed to write to a replacement disk. Never imply that a raw flush closes files still open in an application.

Operator interface:

```text
A>MON
MON> HELP
MON> REGS
MON> MEM 00400100 40
MON> DISKS
MON> SWAP B: SD:/DISKS/OTHER.DSK
MON> BOOT
A>
```

`CONT` returns to an unchanged resumable context; `BOOT` abandons that context and returns to the CCP. A successful disk swap requires the latter path initially.

### Auxiliary transport routing

Use the standard CP/M BIOS and BDOS auxiliary calls for READER/PUNCH
and Kermit across all devices. The monitor selects the shared auxiliary
route and reports its health. FEAT-04 specifies `CPM.INI` and monitor
configuration, background connect and reconnect, disconnected data
handling and virtual CTS/RTS. [Network and auxiliary transport specification](network-plan.md#readerpunch-over-tcp)

### Acceptance

- Verify UART, TCP and OFF routing with a TCP peer, including split reads, binary bytes, disconnect, connection refusal, changing routes at an idle CCP, and rejecting changes during an active transfer. Run PIP both ways and a Kermit round trip through the same selected stream. Confirm that AUX traffic never consumes console keystrokes or contains console diagnostics.
- Host tests cover break configuration, request validation, monitor commands, bounds, safe-point/deferred entry, repeated breaks, unsafe resume rejection and transactional media changes including failed flush/open.
- With `BREAK ON`, verify the USB chord at the idle CCP prompt and in BASIC. From the CCP, `CONT` should return to the same drive and user area when no reset is required. From BASIC, it should resume the existing session. Repeat with `BREAK OFF` and verify that the chord does not open the monitor.
- QEMU tests trigger the monitor from the CCP, via the CP/M-call executable, while awaiting input, and during a CPU-bound ARM and Thumb transient. Verify restored registers, stack, flags and program output after continue; verify abort/warm boot returns to A> and subsequent commands work. Inject breaks during BDOS and disk activity and prove no reentrant disk operations.
- Swap an SD-backed B: image for a different fixture through the monitor, return to CCP and show the new directory, then independently verify the old and new image contents with cpmtools. Test missing, invalid and read-only images and refusal to swap A: or continue with stale FCBs.
- On the Pi, test configurable physical break keys, serial fallback if supported, CPU-bound interruption, monitor screen restoration and disk replacement without reboot; retain logs, register evidence and image comparisons.

## FEAT-03 — Hot-pluggable USB disk images

**Goal:** Insert and remove USB mass-storage sticks at runtime and attach CP/M disk-image files stored on them as virtual CP/M drives, without restarting the Raspberry Pi.

### Design and scope

- Extend the existing shared record-disk API to support per-slot attach/detach and media-generation/state tracking. Keep the record size and 8 MiB image geometry unchanged initially. Maintain the existing SD boot volume and CPM.INI mappings; optional drive slots B–D may be reassigned explicitly. Additional E–P drives are a separate expansion if needed; audit BDOS vectors and DPH allocation before increasing the drive count.
- Use Circle's USB mass-storage driver and FatFs in the Pi adapter. Add independent FAT32 volume registration/mounts alongside SD; support a documented initial partition layout (e.g. a single FAT32 primary partition). Discover devices at boot and on insertion; service plug-and-play while the CCP is idle and at safe runtime points, not only while waiting for a character. Preserve USB keyboard hot-plug and handle multiple sticks without confusing identities or reusing stale device handles.
- Assign stable session-scoped volume labels (proposed `USB1:`, `USB2:`), list images and attach by volume plus path. Extend CPM.INI only with backward-compatible optional mappings if useful; insertion alone must not overwrite a live slot or automatically mount an arbitrary file as a CP/M drive. Validate exact image geometry, access mode, duplicate backing files and path/volume identity before binding. Never auto-format media; FAT volume metadata is not a CP/M filesystem.
- Provide discovery, attach, detach, status and safe-eject operations in the FEAT-02 monitor and optionally a native `DISK.ARM` frontend through its versioned BIOS extension. Implement and test the storage primitives independently of the monitor UI. Keep USB/FatFs types private to the platform adapter.
- For planned eject, stop new writes, require all affected CP/M files to be closed or perform an explicit safe CCP reset under the FEAT-02 rules, sync dirty data, close every image on that stick, unmount the volume and report when removal is safe. If a sync fails, do not claim safe eject.
- Handle surprise removal: mark affected mappings unavailable immediately, fail outstanding/new I/O safely, invalidate cache/FCBs at a safe point, avoid further use of freed USB/FatFs objects and notify the operator. Do not silently remount a replacement device or replay pending writes to it. Require explicit reattachment and relogin; warn that unflushed data may have been lost. Unaffected SD and other USB drives must continue to work.

Proposed monitor workflow:

```text
MON> VOLUMES
MON> IMAGES USB:/
MON> ATTACH C: USB:/DISKS/USER.DSK
MON> BOOT
A>C:
C>DIR
C>SYNC
C>MON
MON> EJECT USB:
MON> BOOT
A>
```

### Acceptance

- Host tests exercise two independent volume identities, duplicate/image-size rejection, attach/detach, read-only and failed flush paths, device generation changes and removal during reads/writes. Check that a replacement medium is not writable through an old handle and that unaffected images remain byte-identical.
- QEMU exercises the same storage/state logic with disposable FAT-backed fixtures and, where its Pi USB backend supports it, USB mass-storage hotplug and detach. Capture the device/volume/drive state and independent image checks. If QEMU cannot model a particular USB operation, mark it unrun; do not equate a mocked removal with hardware acceptance.
- On a physical Pi, boot with no USB storage attached, insert a FAT32 stick containing a known CP/M image, discover it and attach it to B/C/D. Use DIR and TYPE, create a file with ED, copy it using PIP, close and sync it, and eject the stick. On the Mac, use cpmtools to verify the exact logical records; reinsert and attach again without a Pi reboot.
- Repeat with a second stick and USB keyboard in use, a read-only image, wrong-sized image, unexpected removal during an operation and reconnection with different contents. Confirm no hang, stale writes or damage to unaffected disks. Use disposable copies for surprise-removal tests.

## FEAT-04 — Network, clock and auxiliary TCP transport

Configure Ethernet or supported Wi-Fi, IPv4, DNS and optional NTP in
`CPM.INI`. Start networking in the background after local boot. Provide
standard CP/M Plus TIME semantics, and add monitor status, configuration
and save commands. The Pi can connect an outbound TCP stream for CP/M
auxiliary I/O. [Full specification and acceptance gates](network-plan.md)

## FEAT-05 — CP/M-80 application compatibility

Implemented direct launch of CP/M-80 `.COM` transients from the native CCP. A built-in
Z80 interpreter translates classic BIOS and BDOS calls to the existing
CP/M-ARM console and mounted drives. [Implementation plan](z80-plan.md)

## FEAT-06 — Switchable HDMI text colors

Status — Implemented. See the [terminal guide](terminal.md#screen-color) for the command and configuration. Physical Pi acceptance is pending.

Add white, amber and green text on a black background to the FEAT-01 HDMI
console. The color selection applies to all four terminal personalities.
It is independent of the protocol and text grid.

### Operator controls

Add a case-insensitive `color` setting to the existing `[console]` section
of the FAT32-root `CPM.INI`. Stage the default in new SD kits.

```ini
[console]
terminal=VT102
columns=80
rows=25
color=WHITE
```

`WHITE` keeps the current grayscale foreground. `AMBER` and `GREEN` use
their respective foreground colors. Missing `color` uses `WHITE`. Invalid or
duplicate entries fall back to `WHITE` with a boot diagnostic. Drive
mounting and other console settings still proceed.

```text
A>TERM COLOR AMBER
A>TERM COLOR GREEN
A>TERM COLOR WHITE
A>TERM COLOR
WHITE
```

`TERM` retains its existing mode and grid report and adds the active color
on a separate line. Existing commands such as `TERM VT102` select a
personality and carry the current color through the change. A color
change is immediate and lasts until the next change or reboot.
Set `color` in `CPM.INI` to make it the boot default.

### Implementation

- Extend the console configuration parser and warning flags. Store the
  active color separately from terminal parser and keyboard state.
  Preserve it across an emulation switch and framebuffer fallback.
  Provide a versioned query and set operation through the existing
  CP/M-ARM BDOS 50 direct BIOS interface. Audit the function number before
  assigning it and preserve existing terminal ABI layouts and return
  values. Reject an invalid runtime selection and retain the current color.
- Replace the framebuffer renderer's fixed foreground values with a table
  containing normal and bold intensities for each color. Use the selected
  foreground for glyphs, underlining and the cursor. Reverse video swaps
  foreground and background for the affected cells. Preserve blink,
  hidden text, screen-wide reverse and the visual bell. Keep the border
  black. Mark the full grid dirty on a successful switch so existing
  text is recolored without clearing cells, moving the cursor, or changing
  scroll margins and pending input.
- Apply the color locally on HDMI. Serial-only users can query and select
  the setting through `TERM`. UART carries the application byte stream
  and normal command responses, with terminal colors set in the external
  emulator.
- Update the terminal guide, ABI documentation, staged `CPM.INI`, and the
  release compatibility matrix. Keep older configurations valid.

### Acceptance

- Host tests cover all three boot values, missing and malformed values,
  duplicate keys, and independent terminal and drive settings. Check
  color query/set validation and verify that switching preserves text,
  cursor, geometry, attributes and parser state.
- On QEMU, boot at 80×25 and 80×24. Switch through all three colors with
  `TERM`. Capture framebuffer pixels for existing text, cursor, bold,
  underline, reverse video and background. Exercise each terminal
  personality and confirm that a color switch emits no palette escape
  sequences on UART. Check that an ordinary reboot restores the
  configured color and a changed `CPM.INI` sets the new default.
- On a spare Raspberry Pi card, check HDMI legibility in all three colors,
  including a full-screen application with reverse-video fields. Repeat
  the switch over serial and record build ID, mode, geometry and results.
  Run `make release` and `make verify` for the staged defaults.

## Sequencing and release gates

| Feature | Dependencies | Initial deliverable |
|---|---|---|
| FEAT-01 | Existing BIOS console and native loader | Terminal model, Pi renderer, four modes, independent boot geometry, TERM utility |
| FEAT-02 | Existing native loader, console, disk API | Resident context/safe-point mechanism, MON utility, SD image swaps |
| FEAT-03 | Existing storage API; FEAT-02 for integrated operator workflow | Multiple FAT32 volumes, runtime discovery, image attach/eject |
| FEAT-04 | Existing BIOS, storage and AUX services, with FEAT-02 for monitor controls | Background Ethernet and optional Wi-Fi, CP/M time, outbound AUX TCP |
| FEAT-05 | Native CCP, BDOS/BIOS, terminal and monitor | Direct .COM launch and CP/M-80 application compatibility |
| FEAT-06 | FEAT-01 terminal and TERM | Live white, amber and green HDMI text colors, with a boot default in CPM.INI |

FEAT-01 and the storage primitives for FEAT-03 can proceed independently. Coordinate FEAT-02 interrupt/context work with phase 16 before implementing either debugger hook. Test FEAT-03 end-to-end with FEAT-02. These features do not change or block the already defined phases 11–18 or historical reference comparisons.

For each feature, record changed files, exact commands/build ID, host and QEMU results, and outstanding physical checks in [progress.md](progress.md). Add feature-specific test targets and carry passed tests forward in the local release matrix. Update the ABI, installation and operator documentation as interfaces are finalized. Keep proposed command names, defaults and extension IDs distinct from implemented behavior. Do not mark physical acceptance complete without a Pi run on disposable media.
