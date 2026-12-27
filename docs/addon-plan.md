# CP/M-ARM | Add-on roadmap

Add-ons are optional application workloads, separate from the [base system plan](plan.md), [native development tools](native-tools-plan.md) and [system features](feature-plan.md). They must not compromise the core CP/M boot or populate the system disk A:. Keep identifier assignments stable.

## ADDON-01 — Games disk and Z-machine interpreter

**Status:** Implemented locally. Physical Pi acceptance is pending. [Build, launch and save instructions](games.md)

**Goal:** Ship a dedicated CP/M games disk containing a native ARM port of a Z-machine interpreter and the original Zork I and Zork II story files. Demonstrate that an existing portable application runs on the native CP/M-ARM ABI, using the real BDOS for console and file I/O, with no Linux, guest CPU emulator or host assistance on the Pi.

### 1. Dedicated games disk

The current implementation supports A–D. Add an optional fifth drive, E:, as the default games mapping. Do not repurpose B:, C: or D:, or put any game, interpreter, launcher or save on A:.

| Drive | FAT32 backing file | Purpose |
| --- | --- | --- |
| A: | /DISKS/SYSTEM.DSK | Existing system and tools |
| B: | /DISKS/APPS.DSK | Existing applications |
| C: | /DISKS/USER.DSK | Existing user files |
| D: | /DISKS/DEV.DSK | Existing development disk |
| E: | /DISKS/GAMES.DSK | Interpreter, stories, saves and game instructions |

Use the existing 8 MiB raw image geometry, CP/M directory and 128-byte records. Stage `GAMES.DSK` separately; do not change the geometry or contents of the original four images. Extend the generated `[drives]` mapping in `CPM.INI` with `E=/DISKS/GAMES.DSK`. Existing configurations with only A–D must still boot and operate normally. Missing, truncated or unavailable E: must not prevent boot; do not auto-create or format it on the Pi.

Audit the drive count in the record-disk and Pi adapter, per-drive BIOS DPH/allocation vectors, BDOS/CCP login and read-only vectors, native utilities, fixture generation, release inventory, and QEMU tests. Test E: as an actual selectable CP/M drive, not a host alias or a substitution for B–D. Coordinate the count change with FEAT-02/03, without depending on either feature.

### 2. Native interpreter

ZIL (Zork Implementation Language) is the language used to author the original games. The runtime required here is a **Z-machine interpreter for compiled Z-code**, not a ZIL source interpreter or compiler.

- Preferred starting point: [Frotz](https://davidgriffith.gitlab.io/frotz/), using its portable interpreter core and text-only frontend as the porting baseline. Pin an audited upstream release/commit and archive hash and retain its GPL-2.0-or-later notices. Keep unmodified upstream sources separate from local CP/M patches.
- Build one `FROTZ.ARM` transient with the pinned GNU Arm GCC 16.2.0 and existing [native ARM ABI](arm-abi.md), CRT0 and CLIB. No new executable format, resident interpreter or Circle/FatFs dependency is needed. Native CC/LOARM rebuild is a useful follow-on, not required for the initial delivery.
- Audit CLIB allocation, stream positioning, binary I/O, formatting, filename parsing and error handling. Supply reusable, tested C runtime improvements only where necessary. Adapt POSIX assumptions (terminal handling, paths, signals, time/randomness) to CP/M services; do not require curses, SDL, a shell or a Unix filesystem. Use documented BDOS services and existing BIOS extensions where appropriate.
- Support Z-machine version 3 fully enough for both selected story releases, including the status line, text windows, dictionary/object operations, input, random-number behavior, restart, save/restore, and quit. Retain upstream support for further versions when practical; do not claim unsupported versions or features. Explicitly reject unsupported or malformed stories.
- Keep code, story memory, interpreter stack, heap and buffers within the 16 MiB TPA and ABI stack limits. Audit endian and alignment assumptions: Z-code uses big-endian data on this little-endian AArch32 target. Validate header fields, offsets, instruction and data bounds, file reads and allocations. Report failures and leave the CCP usable.

### 3. Game payload and provenance

| CP/M file (E:, user 0) | Contents |
| --- | --- |
| FROTZ.ARM | Native interpreter |
| ZORK1.Z3 | Zork I — The Great Underground Empire |
| ZORK2.Z3 | Zork II — The Wizard of Frobozz |
| README.TXT | Launch, terminal, save/restore and troubleshooting instructions |
| NOTICES.TXT | Component provenance, licence information and location of full notices |

The optional private library can also hold Infocom's *The Hitchhiker’s Guide to the Galaxy* as `HITCH.Z3`. Import a user-supplied, authorized version 3 story into a copy of the E: image. The standard kit retains the MIT-licensed Zork titles. [Private import instructions](games.md#the-hitchhikers-guide-to-the-galaxy)

Microsoft, Xbox and Activision [announced the MIT-licensed Zork source release in November 2025](https://opensource.microsoft.com/blog/2025/11/20/preserving-code-that-shaped-generations-zork-i-ii-and-iii-go-open-source/). The [Zork I](https://github.com/historicalsource/zork1) and [Zork II](https://github.com/historicalsource/zork2) upstream repositories both identify the MIT licence. Use original, authorized compiled story files with documented provenance and redistribution rights; where necessary, obtain a verified build from the licensed upstream source using a pinned host ZIL toolchain. Do not rewrite the games, substitute lookalikes or assume an arbitrary commercial binary is covered by the source release. Commercial packaging, marketing artwork and trademark rights are outside that release.

Pin each selected story's source/build or authorized binary origin, licence, Z-machine version, release/serial, checksum, byte length and SHA-256 before packaging. The story files themselves are data, not ARM executables. Verify both are version 3 for the initial release. No ZIL compiler is required on CP/M. Retain full applicable notices in the local release and source inventory.

Preserve binary records exactly. CP/M does not store exact byte lengths for ordinary files: account for final 128-byte record padding using the supported version's validated Z-code length/header and a trusted host manifest. Never apply CP/M text EOF handling (0x1A) or newline conversion to stories or save data. Validate version 3's length encoding against the [Z-machine Standard 1.1, section 11](https://www.inform-fiction.org/zmachine/standards/z1point1/sect11.html); do not accept truncated content or read beyond the validated logical story length.

### 4. Console and operator interaction

Proposed command examples from the real CCP:

```text
A>E:
E>DIR
E>FROTZ ZORK1.Z3
E>FROTZ ZORK2.Z3
```

Each invocation enters the interpreter, accepts interactive game commands and returns to E: on quit. The examples are separate invocations, not commands entered inside a game.

- Use the existing CP/M console for HDMI/USB and UART. Support line editing (Backspace/Delete), CR/LF normalization, pagination, word wrapping, scrolling and version 3 status-line updates. Query or honor the configured terminal geometry; do not force a terminal emulation or silently assume 80x24. Default testing uses FEAT-01's VT102 at 80x25. Verify 80x24 and narrower supported geometries; implement a documented plain-text fallback for other console personalities or serial terminals when full-screen control is unavailable.
- Draw the status line without overwriting story text or input. Restore usable console state on quit and errors. Accept ordinary CP/M keyboard controls without wedging the system; make Ctrl-C behavior explicit and exercise BUG-01's ENTER repeat regression independently.
- Optional convenience launchers may be added later, but one reusable interpreter and two 8.3 story files satisfy the initial launch interface.

### 5. Persistence

- Implement SAVE, RESTORE, RESTART and QUIT through the native interpreter. Prefer the upstream [Quetzal](https://www.inform-fiction.org/zmachine/standards/quetzal/) save format; preserve logical binary length from the container header and validate against available CP/M records.
- Default save filenames to distinct E: files (e.g. `ZORK1.SAV` and `ZORK2.SAV`). Validate 8.3 filenames, prevent overwriting interpreter/story files, require confirmation before replacing an existing save, and never default writes to A:. Saves belong to the active CP/M user area.
- Write a temporary file, close and sync it successfully before publishing it as the requested save; preserve a prior valid save on failure using the existing CP/M backup/rename conventions. Check final sync, give a useful error for write protection/full disk or failed I/O, and do not promise crash-atomic rename guarantees that CP/M cannot provide.
- Restore only a valid save for the matching story release/serial/checksum. Mismatched, truncated or corrupt saves must not corrupt live interpreter state. Read-only E: must still permit play and restore of existing saves. No story file may be modified by gameplay.

### 6. Build, packaging and maintenance

Proposed targets: `make games` (native interpreter and validated story inputs), `make games-disk` (populate a separately versioned image), `make check-games` (host payload and filesystem verification), and `make qemu-games` (end-to-end CP/M acceptance). Target names are not implemented yet.

- Extend the local release and disposable interactive QEMU configuration to include the Games disk after acceptance. Keep the add-on optional for existing installations and base-system builds; provide a documented base-only release path when story inputs are unavailable. A complete ADDON-01 release requires both named titles, never silently substitutes fixtures or claims success without them.
- Use the existing safe image staging and checksum verification practices. Verify a separately versioned games image and its file inventory with cpmtools. Include the games guide, source pins, licences and hashes in the kit and release verifier. Do not overwrite an existing games disk containing player saves; offer an explicit install/upgrade workflow using a fresh image and verified save migration.
- Keep the routine build offline after verified inputs are installed. Include redistributable interpreter source and patches in the appropriate source package, document any required local inputs and exclude unverified assets. Keep the core release tests and source-only distribution rules for all existing restricted components unchanged.

### 7. Acceptance and sequencing

| Step | Required evidence |
| --- | --- |
| ADDON-01.1 | Optional fifth drive: host and QEMU mount/read/write checks, existing A–D compatibility, missing/bad/read-only E: and no aliasing or corruption. |
| ADDON-01.2 | Native interpreter: inspect ARM image and map, exercise a small original or authorized Z3 diagnostic story; verify binary reads, console, opcode/endianness behavior, invalid data handling and return to CCP. |
| ADDON-01.3 | Games disk: independently list/extract all payloads, compare exact logical story bytes and permitted trailing padding against manifest, verify licences, confirm no add-on files on A–D. |
| ADDON-01.4 | QEMU raspi3b: launch both original stories from E:, exercise interactive text input/output, status line, save, restart/restore and quit on each; compare the same story releases and fixed input/random conditions with a host Frotz reference. |
| ADDON-01.5 | Persistence and faults: warm boot and cold QEMU restart on the same card, restore each title, verify saved state independently; exercise invalid/mismatched/truncated save, corrupted story, full/read-only E:, missing E:, and compare all unaffected story/system images by hash. Re-run core regressions and verify the exact packaged kit. |
| ADDON-01.6 | Physical Pi 3B/3B+: cold boot from a spare SD card, select E:, play both titles using HDMI/USB and serial-only console, save and quit, sync and power cycle, restore both; capture board/build identifiers, transcripts/screens and independent disk checks. |

Record exact commands, tool versions, pinned inputs, results and pending checks in [progress.md](progress.md) and the [release matrix](release-matrix.md). Dependencies are the native loader/ABI, CLIB, current storage and console services; the fifth-drive change is the only expected core extension beyond any audited runtime gaps. FEAT-02, FEAT-03, Z80 compatibility and native compiler self-hosting are not blockers. Zork III, other games, sound and graphics are out of scope for ADDON-01.

## ADDON-02 — Applications disk and MicroEMACS full-screen editor

**Status:** Implemented. See [progress](progress.md#addon-02--native-microemacs) for host and QEMU results and pending Pi acceptance.

**Goal:** Provide a native ARM port of MicroEMACS as a full-screen text and source-code editor, runnable from the real CP/M CCP. The same executable must support VT52, VT102, VT320 and ADM-3A on the FEAT-01 HDMI/USB console and on appropriately configured external serial terminals. Retain ED as the standard line editor on A:.

### 1. Applications disk

Reuse the existing B: application disk, `/DISKS/APPS.DSK`, in the standard 8 MiB CP/M image format. If B: is not installed, generate a fresh application image on the host and document adding it to `CPM.INI`.

| CP/M file (B:, user 0) | Purpose |
| --- | --- |
| EMACS.ARM | Native MicroEMACS executable |
| EMACS.HLP | Concise editor commands and key bindings |
| EMACS.TXT | CP/M-specific setup, terminal selection and file handling guide |
| EMACS.LIC | Source attribution and applicable licence notices |

Use 8.3 names and retain existing application-disk files, directory attributes and user areas. Do not install the add-on on A: or repurpose C: (user files), D: (development) or the proposed E: (games). Stage a fresh image for new releases; for existing installations, add/replace only the identified add-on files with explicit collision handling and a verified backup. No implicit formatting, overwriting an existing B: image, or changing data on a user's card. A missing/read-only B: must not prevent CP/M from booting.

Example workflow at the CCP:

```text
A>TERM VT52
A>B:
B>EMACS C:NOTES.TXT
```

The editor opens or creates the named file on C:, and returns to B: when the editor exits. Use `EMACS` without a filename for an empty buffer. Relative filenames resolve to the current CP/M drive and user area; explicitly qualified filenames may reside on any accessible drive, subject to its permissions. No requirement for cross-drive executable search or copying EMACS onto A:.

### 2. Select and port the upstream editor

- Preferred baseline: [MicroEMACS 3.6 (1986), preserved by troglobit](https://github.com/troglobit/MicroEMACS). Its repository identifies the historical release as public domain and includes an UNLICENSE file. Audit the actual source files, history, documentation and modern modifications before selecting and pinning an exact revision/archive SHA-256. Do not assume all historical MicroEMACS releases have the same terms: [MicroEMACS 3.9's release notice](https://github.com/torvalds/uemacs/blob/master/readme.39e) restricts commercial incorporation.
- Preserve the existing editor's buffer, editing, command-dispatch and redisplay core. Adapt its platform, file and terminal modules, rather than write a new editor. Keep the audited upstream archive separate from narrow, reviewable CP/M patches (proposed `vendor/` and `apps/microemacs/`).
- Bootstrap with pinned GNU Arm GCC 16.2.0, the native [ARM ABI](arm-abi.md), CRT0 and shared CLIB. Inspect the ELF, map, native executable header, BSS, stack and heap use against the 16 MiB TPA and 16 KiB ABI stack. Use checked dynamic allocations; editor buffers and display storage must fail gracefully when exhausted.
- Audit older C idioms, pointer/integer conversions, signed characters, required library calls, input readiness and filesystem assumptions. Replace Unix paths, environment variables, termios, termcap/curses, process spawning, signals and directory APIs with native CP/M adapters or disable unsupported commands with a clear message. No POSIX runtime, Linux, guest emulator, Circle types or direct FAT32 access in the application. Improve shared CLIB only for demonstrated reusable gaps, with regression tests.
- Initial distribution is a GCC-built native transient. Rebuilding the port with native CC/LOARM is a useful follow-on, not an acceptance dependency.

### 3. Terminal abstraction and configuration

Use one editor binary and four selectable terminal drivers. Reuse the existing [FEAT-01 terminal ABI and protocol guide](terminal.md). The driver exposes raw byte input/output, cursor positioning, screen/line clearing, redisplay, bell, flush and any available attributes. Feature capabilities are explicit; the core must redraw correctly even without erase-to-end-of-line, line insertion/deletion or inverse video.

| Personality | Display operations | Input and fallback |
| --- | --- | --- |
| VT52 | ESC Y with row/column + 32, ESC H/J/K and relative movement; ASCII screen | ESC A/B/C/D arrows; full redraw where optimizations are unavailable; do not depend on ANSI or auto-wrap. |
| VT102 | ANSI CSI cursor positioning, J/K erasure; supported SGR and optional edit operations | CSI or SS3 arrows, appropriate key sequences; normalize application cursor/keypad settings. |
| VT320 | VT102-compatible 7-bit sequences; supported DEC attributes and optional erase/edit operations | Accept supported CSI/SS3 and 8-bit C1 input when enabled; do not require extended VT320 facilities. |
| ADM-3A | ESC = with row/column + 32, Ctrl-Z clear, Ctrl-^ home; spaces/positioning for line clearing | Ctrl-K/J/H/L arrows and rubout/backspace; plain ASCII mode/status line and software redraw, without ANSI escapes or video attributes. |

- Default to the active local terminal mode **and independent rows/columns** reported by `cpm_bios(CPM_TERM_INFO, 0, 0)` (BDOS 50, BIOS 0x100). Validate ABI version, dimensions and mode ID; handle absent/invalid INFO safely. Do not probe using ANSI queries on all terminals, or infer geometry from the terminal name.
- Startup overrides: `EMACS -T VT52 -COLS 80 -ROWS 24 C:NOTES.TXT` (accept VT102, VT320, ADM3A/ADM-3A too). Explicit settings take priority over reported defaults. The override selects only the editor driver and logical viewport; it must not silently change the system terminal or remote hardware. For local HDMI, use `TERM` and `CPM.INI` to set a matching personality and grid before launch. Reject invalid overrides with usage help before drawing.
- UART output is a mirror; TERM INFO describes the local model, not a remote terminal. Document matching the physical terminal or emulator and using explicit mode/size overrides for serial-only operation. A real historical terminal may be 80x24 and may not support extended direct-address coordinates accepted by the local model. Use 80x24 as the conservative serial fallback when INFO is absent (VT102 unless explicitly selected), and require the selected viewport to fit the physical terminal's addressing range.
- Support 80x25 and 80x24 in all four modes. Test additional local FEAT-01 geometries, including 40x12, 132x25 and 132x40; keep mode and dimensions independent. Bound coordinate conversion and allocations; when a physical protocol cannot address a requested grid, reject it with a clear diagnostic or require an explicitly smaller viewport. Avoid writing the bottom-right cell in a way that causes an unintended wrap/scroll. Preserve horizontal scrolling or documented line wrapping for long lines.
- Raw input and output must bypass CP/M line editing, echo, tab/newline expansion, flow-control/break interception, and text EOF filtering as needed. Prefer direct BIOS console status/input/output calls or a verified equivalent via BDOS 6; verify interaction with BDOS file calls and its physical Ctrl-C break check. Do not allow a queued editor Ctrl-C to warm-boot while a save is in progress. If existing interfaces cannot provide safe editor semantics, specify and test the smallest scoped raw-console addition, with release on exit/warm boot and unchanged CCP behavior. Do not globally disable the CCP's normal break handling.
- Decode complete key sequences with bounded lookahead and finite ESC/prefix handling (audit available timing/status facilities rather than require a POSIX clock). A standalone ESC remains available as the Meta prefix; a partial or unknown sequence must not hang, eat subsequent ordinary text, or become an editor command accidentally. Accept CR/LF and Backspace/Delete as appropriate; retain 8-bit control bytes where required.
- ADM-3A represents arrows by the same control bytes as traditional Emacs commands. Define a documented ADM-3A keymap: H/J/K/L move left/down/up/right when received as control bytes, with explicit alternate bindings for delete-backward, kill-line, redraw and other displaced commands. Do not claim the indistinguishable physical key sources can be decoded separately. Provide Ctrl-F/B/N/P movement and normal editing commands on every personality.
- On entry establish a supported predictable terminal state; on normal quit and recoverable errors restore ordinary CCP-ready screen, cursor, scroll region, attributes and input mode without relying on unsupported sequences. Do not leave an editor prefix, stale terminal reply, pending key or alternate keypad mode behind. Confirm the next CCP command executes normally.

### 4. Required editing workflow

Provide a genuine full-screen edit session (not a command-line ED wrapper). Preserve the upstream bindings where practical, and map alternatives explicitly where CP/M or terminal protocols conflict.

- Open an existing file, create an empty/new file, insert/delete characters and lines, move by character/word/line/page, scroll and redraw accurately; support tab insertion/display, long lines and visible cursor positioning.
- Provide a status/mode line showing filename, modified state and buffer information, plus a minibuffer/message area; use plain text separators on ADM-3A/VT52 where attributes are unavailable.
- Support mark/region selection, kill/yank, search forward/backward, search/replace, multiple buffers and split-window editing where the selected upstream supports them. Keep these operations within the negotiated viewport and heap.
- Include documented keyboard bindings for opening a file, saving (Ctrl-X Ctrl-S), save-as, quitting (Ctrl-X Ctrl-C), cancel (Ctrl-G), and redraw. Confirm unsaved changes before abandoning buffers or quitting. Supply keyboard-only help that works even on terminals without PF/function keys.
- Disable unsupported shell commands and external process integration; do not emulate them by making arbitrary direct host calls. Full GNU Emacs compatibility, Lisp, Unicode editing, mouse support and syntax highlighting are not initial requirements.

### 5. CP/M file I/O and data integrity

- Use CLIB/BDOS and the current CP/M user area. Parse optional drive prefixes and 8.3 filenames consistently with the SDK; reject directories, unsupported names and wildcards in save destinations. Do not treat B: as the mandatory destination; preserve the loaded file's drive and name when saving, including a new C: or D: file.
- Text reads interpret CP/M Ctrl-Z EOF, including trailing record padding, and normalize CRLF to logical lines; support LF-only input. Write CP/M CRLF and conventional Ctrl-Z padding, preserving case, tabs, empty lines and logical final-newline state. Specify how embedded Ctrl-Z, NUL and other non-text data are handled; refuse to silently truncate/overwrite files that cannot safely round-trip as CP/M text. Binary/hex editing is out of scope.
- Save using staged writes, successful close/sync, and verified publication through the existing CP/M backup/rename conventions. Audit CLIB's current `.BAK` collision handling and cleanup before deciding whether a retained editor backup is feasible. Never silently remove an unrelated existing backup, or mark a buffer clean before the completed save is confirmed. Avoid creating temp files on the wrong drive/user.
- Handle file/disk read-only status, full data or directory allocation, invalid drive, missing input versus I/O error, failed close/rename/sync, and memory exhaustion. Report the reason, preserve a previously valid file where possible and keep the in-memory edited buffer recoverable for retry/save-as. Document recovery if publication is interrupted; no promise of crash-atomic rename on CP/M.
- Check that any text file created by MicroEMACS can be read by CP/M TYPE/ED, and that a file edited on the host or by ED can be opened and updated by MicroEMACS. Verify a multi-record, multi-extent source file and a file larger than 64 KiB, subject to available disk/memory.

### 6. Build, release and upgrade

Build and test targets: `make microemacs` (build native executable), `make apps-disk` (stage an application image with add-on payload), `make check-microemacs` (host/editor and image checks), and `make qemu-microemacs` (end-to-end native acceptance). Keep existing `make apps` system-utility behavior unchanged.

- Extend host disk staging, interactive QEMU and release inventory to package the B: payload as an optional add-on after acceptance. Retain standard A–D mappings and ADDON-01's independent optional E: mapping. Use source/hash pins in the release source inventory, include permitted sources/patches and notices, and keep builds offline once verified inputs are locally available.
- Verify the exact B: image, file inventory, logical payload length, record padding and native executable checksum with an independent cpmtools listing/extraction. Compare unrelated files, attributes and user areas on existing B: images before and after upgrade. Keep a base-only release option and ensure older releases without the add-on still verify.
- Include the operator guide in both the application disk and release documentation. Version the add-on and report which upstream capabilities were retained, adapted or disabled. Do not advertise an installed editor until the executable and four terminal drivers pass acceptance.

### 7. Implementation and acceptance sequence

| Step | Required evidence |
| --- | --- |
| ADDON-02.1 | Audit and pin MicroEMACS source and licence; inventory port dependencies and CLIB gaps; build a native transient with a reviewed ARM image/map and no unresolved host dependencies. |
| ADDON-02.2 | Port file and editor core, exercise buffers, insert/delete, search/replace, kill/yank, save/save-as, cancel, modified-buffer quit, and memory limits. Host tests cover raw key parsing and CP/M text/record handling. |
| ADDON-02.3 | Implement all four terminal drivers. Compare rendered cell grids and cursor positions for equivalent editing operations at 80x24/25 and supported alternate sizes. Check exact protocol bytes, partial ESC sequences, ADM-3A collisions, bottom-row behavior, and absence of ANSI output in VT52/ADM-3A. |
| ADDON-02.4 | Stage B: independently, check its inventory and upgrade preservation. In QEMU raspi3b, select each TERM mode, launch EMACS from B:, open/edit/save C: files using real CCP/BDOS and return to CCP. Exercise both UART input and QEMU USB keyboard, including Ctrl-X Ctrl-C, arrows, Meta and redraw. Compare expected model grids/screens and saved files with independent extraction, not just serial escape transcripts. |
| ADDON-02.5 | Fault/persistence checks: existing-file replacement, read-only B: with editing on writable C:, full/read-only target, backup conflict, missing drive, interrupted/failed save, large multi-extent text and memory failure. Cold-restart the same disposable card and reopen saved files. Verify all unrelated images/files, rerun base and terminal regressions, and test the exact staged release. |
| ADDON-02.6 | Physical Pi 3B/3B+: spare SD card, HDMI/USB at 80x25 and 80x24 in each mode; serial-only with matching VT52, VT102, VT320 and ADM-3A terminals/emulators at supported geometry. Create/edit/save, reopen after sync/power cycle, cancel and quit; verify legible screen and unchanged CCP behavior. Record actual terminal/emulator models, serial settings, board/build IDs, screenshots/transcripts and file checksums. Record any untested physical historical hardware separately. |

Run the existing `make test-terminal qemu-terminal test qemu-ccp qemu-native qemu-utilities check-disks` and release verification alongside the new add-on tests. Include `make test-keyboard qemu-keyboard` and the physical BUG-01 ENTER-repeat check; do not close that defect based only on the editor or QEMU. Record exact commands, tool versions, pinned sources, actual results and outstanding physical checks in [progress.md](progress.md) and the [release matrix](release-matrix.md).

Dependencies: native ABI/loader, Phase 17 CLIB/SDK, existing A–D disk support and FEAT-01. ADDON-01, FEAT-02/03, Z80 guest support and native compiler self-hosting are not prerequisites. The editor may expose reusable console/runtime gaps, but no core changes should be made without a demonstrated need.

## ADDON-02A — Kermit file transfers over UART

**Status:** UART READER/PUNCH implemented. The Kermit protocol port remains planned.

Add a native `KERMIT.ARM` to ADDON-02's B: applications disk so a host can send and receive CP/M files over the Pi's hardware UART. Share B: packaging and the native ABI/CLIB with ADDON-02. The MicroEMACS port can proceed independently.

### 1. Protocol and commands

Audit E-Kermit 1.18 as the first port candidate. It supplies an embeddable ANSI C protocol engine under the Revised 3-Clause BSD licence. Confirm that the selected build supports both directions, pin its archive and SHA-256, and retain its notices. Keep the upstream engine and the CP/M UART, command and file adapters separate. Use an independently built C-Kermit on the host as the interoperability reference. [E-Kermit source and interface](https://kermitproject.org/ek.html) · [Kermit Protocol Manual](https://www.kermitproject.org/kproto.pdf)

| Proposed command from `B>` | Operation |
| --- | --- |
| `KERMIT RECEIVE C:NOTES.TXT /TEXT` | Wait for the host to send one file and write it to the named CP/M destination. |
| `KERMIT SEND C:NOTES.TXT /TEXT` | Send one CP/M text file to a host waiting to receive. |
| `KERMIT SEND D:IMAGE.BIN /BINARY` | Send the file's complete CP/M records in binary mode. |
| `KERMIT HELP` | Show command syntax, serial settings and cancellation controls. |

Start with single-file SEND and RECEIVE, a one-packet window, bounded packet lengths, standard control and eighth-bit quoting, negotiated block checks, acknowledgement/retry and cancellation. Test sequence-number rollover and duplicate packets, including a repeated end-of-file packet after a lost acknowledgement. Defer terminal connect mode, server commands, wildcards, sliding windows and network transports. Publish the actual negotiated capabilities and verify both directions with the host peer.

### 2. UART and console ownership

- The Pi 3B/3B+ PL011 (UART0 on GPIO14/15) is the default serial console. Set `uart=transfer` in the `[console]` section of `CPM.INI` to assign the port to CP/M READER/PUNCH. The operator uses HDMI/USB. Recovery is to remove that line or set `uart=console`. [Commands and wiring](utilities.md#pip-over-uart)
- BIOS READER/PUNCH and BDOS 3/4 use the selected auxiliary endpoint. PIP exposes M3's `AXI:` and `AXO:` and accepts `RDR:` and `PUN:` aliases. Both PIP and Kermit can use the dedicated transfer port, one operation at a time.
- Kermit may access the UART byte driver directly. On CP/M-ARM the packed BIOS auxiliary interface at `0x107` gives native apps direct byte polling and writes without console handling or PIP's text conventions. Keep any platform-specific register handling inside the resident driver, so Kermit can follow the endpoint chosen by the monitor. [Auxiliary ABI](aux-abi.md)
- Start with 115200 baud, 8N1 and no software flow control. For Kermit, implement bounded deadlines, USB Ctrl-C cancellation, and acquire/release if needed for protocol ownership. Clear or account for stale bytes on handoff and warm boot. Kernel diagnostics stay off the transfer wire. A second simultaneous physical serial console is a separate hardware option.
- TCP socket selection belongs to FEAT-02. The Kermit protocol engine should use the same raw byte operations over UART or a future socket. [Monitor routing](feature-plan.md#auxiliary-transport-routing)

### 3. CP/M file handling and packaging

- Use BDOS and the active user area. Validate drive and 8.3 names, and require an explicit CP/M destination when receiving. Treat the remote filename as informational. Reject an existing destination unless the operator explicitly confirms replacement. Stage on the target drive, confirm close and media sync before publishing the file, and use the existing backup/rename convention for replacement. Preserve a previous file on failure and discard incomplete staging files. Report full media, write protection and failed sync.
- `/TEXT` uses CP/M CRLF and conventional Ctrl-Z EOF/padding with documented conversion rules. `/BINARY` transfers NUL, Ctrl-Z and high-bit bytes verbatim. CP/M directory entries record 128-byte records. Document the last-record padding rule and use negotiated length where available to validate a receive. Send complete stored records by default, and verify a round trip with a non-record-aligned payload against the documented padding.
- Stage `KERMIT.ARM`, `KERMIT.TXT` and `KERMIT.LIC` on B: using ADDON-02's upgrade and release preservation rules. Boot and release verification must also work with B: absent or with a read-only B: and a writable receive destination. Proposed targets are `make kermit`, `make check-kermit` and `make qemu-kermit`. Run the independent peer on the host during acceptance.

### 4. Acceptance

| Step | Required evidence |
| --- | --- |
| ADDON-02A.1 | Audit and pin upstream. Verify raw UART ownership, timeout and cancellation in host tests. Keep fragment, bad checksum, retry exhaustion, lost acknowledgement, duplicate packet and rollover tests deterministic. |
| ADDON-02A.2 | On QEMU raspi3b, use its emulated PL011 for packets and drive the native CCP separately via emulated USB. Send and receive with C-Kermit. Independently extract text and binary files from the CP/M image. Cover an empty file, 127/128/129-byte payloads, a multi-extent file and embedded control bytes. |
| ADDON-02A.3 | Exercise existing-destination refusal and replacement, write protection, full media, peer disconnect or timeout, local cancellation and warm boot. Verify saved files after a cold restart, check the old destination on failure, and compare unrelated image records. Confirm that the transfer wire carries only protocol traffic and ordinary serial-console boot still works. |
| ADDON-02A.4 | Boot the staged kit on a spare Pi 3B/3B+ card and connect a host serial adapter. Transfer text and binary data in both directions, then sync, cold-boot and compare bytes independently. Record board/build IDs, peer version, serial settings, hashes, and separate console and wire captures. |

Re-run console, keyboard, CCP, storage and staged-release tests. Record the commands, actual results and remaining hardware checks in [progress.md](progress.md) and [release-matrix.md](release-matrix.md).

## ADDON-02B — Native Microsoft BASIC

**Status:** Original design. The first native interpreter is tracked in ADDON-02C below. Full compatibility remains pending.

Port Microsoft's BASIC interpreter to native AArch32 as `BASIC.ARM` on ADDON-02's B: applications disk. Provide an interactive prompt for entering, running, saving and reopening line-numbered BASIC programs. Share B: staging and the native ARM ABI/CLIB with ADDON-02. Build and test the interpreter independently of MicroEMACS and Kermit.

### 1. Source and compatibility target

- Start with Microsoft's MIT-licensed 1983 GW-BASIC source release. It contains 8088 assembly. Audit its core modules and platform dependencies, pin an exact revision and archive SHA-256, and retain the copyright and licence notices. Translate the tokenizer, evaluator, program storage and runtime to portable C or AArch32 while preserving their observable behavior. Replace DOS, PC BIOS and segment-dependent interfaces with CP/M adapters. [Microsoft's source release](https://devblogs.microsoft.com/commandline/microsoft-open-sources-gw-basic/) · [GW-BASIC source and licence](https://github.com/microsoft/GW-BASIC)
- Use Microsoft BASIC-80 5.21 on a licensed CP/M-80 reference installation to compare the common console-language subset and ASCII program interchange. Record the reference version and each verified difference. Describe the result as a Microsoft-source-derived ARM port, with separate compatibility results for BASIC-80. Keep the historical reference installation outside the shipped kit. [Microsoft BASIC-80 reference manual](https://adamarchive.org/archive/Manuals/ADAM%20Software/MicroSoft%20MBASIC%20%26%20BASIC-80%20v5.0%2B%20-%20Manual.pdf)
- Build an ELF32 ARM transient with the pinned GCC, shared CRT0 and CLIB. Review fixed-width numeric types, byte order, alignment, program offsets, BASIC stack depth, string storage and number formatting. Keep the native stack and managed interpreter memory within the published ARM ABI limits. Test integer and single-precision arithmetic, formatting, rounding, overflow, and division by zero against the reference. Add CLIB support only for demonstrated needs. [ARM application ABI](arm-abi.md)

### 2. First usable interpreter

| Area | Initial commands and behavior |
| --- | --- |
| Interactive use | Direct expressions and statements, line-numbered program entry, replace or delete a line, `LIST`, `NEW`, `RUN` and `SYSTEM` to return to CP/M. |
| Programs | `PRINT`, `INPUT`, assignment, numeric and string variables, arrays, `IF`/`THEN`, `FOR`/`NEXT`, `GOTO`, `GOSUB`/`RETURN` and `DATA`/`READ`/`RESTORE`. |
| Files | ASCII `.BAS` program `LOAD` and `SAVE` with optional `,A`. Sequential text data via `OPEN`, `PRINT#`, `LINE INPUT#`, `EOF` and `CLOSE`. |
| Console | Use the existing CP/M console on HDMI/USB and serial. In direct mode, support line editing. During a running program, Ctrl-C returns to the BASIC prompt with the program available for listing or saving. `SYSTEM` releases resources and returns to the original CCP drive. |

Initial program interchange uses ASCII `.BAS` source. Defer tokenized program interchange, random-access `FIELD`/`GET`/`PUT` files, graphics, sound and machine-specific memory or port access. Bound line length, array sizes and recursion. Report unsupported commands and runtime errors at the BASIC prompt with the line number when applicable.

Proposed acceptance session. Use a fresh destination on a disposable disk.

```text
A>B:
B>BASIC
Ok
10 FOR I=1 TO 3
20 PRINT I*I
30 NEXT I
RUN
SAVE "C:SQUARES.BAS",A
NEW
LOAD "C:SQUARES.BAS"
LIST
RUN
SYSTEM
B>
```

Both runs must print the squares 1, 4 and 9. After exit, `TYPE C:SQUARES.BAS` must show the three lines of source.

### 3. CP/M files and packaging

- Resolve optional drive prefixes and 8.3 names through BDOS in the active CP/M user area. Accept CR/LF and LF source input and recognize the CP/M text EOF marker. Store ASCII source with CR/LF and conventional record padding. Parse a replacement program completely before making it active, so an invalid or truncated `LOAD` leaves the current program available.
- Stage writes on the requested drive, then close and sync before publishing through the CP/M rename and backup conventions. Check replacement collisions, file and media write protection, full media, and failed close, rename or sync. Keep the current program available after errors and preserve the prior file where possible.
- Package `BASIC.ARM`, `BASIC.TXT`, `BASIC.LIC` and original sample `SQUARES.BAS` on B:. Reuse the application-disk upgrade checks to preserve unrelated files and user areas. Include source provenance and a compatibility table in the release guide. Proposed targets are `make basic`, `make check-basic` and `make qemu-basic`.

### 4. Acceptance

| Step | Required evidence |
| --- | --- |
| ADDON-02B.1 | Audit and pin the Microsoft source. Compare direct mode, numbered-line editing, control flow, errors and numeric results with the licensed BASIC-80 reference. Inspect the ELF, load map and TPA use. |
| ADDON-02B.2 | Run the acceptance session through the native CCP in QEMU. Verify Ctrl-C interrupts a running loop without resetting CP/M. Exercise strings, arrays and sequential data I/O, then verify CCP return over HDMI/USB and serial console paths. |
| ADDON-02B.3 | Use cpmtools to compare saved records independently. Exchange an ASCII `.BAS` between the ARM port and BASIC-80 in both directions. Test malformed input, read-only and full destinations, and replacement errors. Cold-boot the same disposable card and rerun the saved program. |
| ADDON-02B.4 | Verify the staged B: inventory and release, rerun base regressions, then repeat the workflow on a spare Pi 3B/3B+ card over HDMI/USB and serial. Record build IDs, reference versions, transcripts and image hashes. |

Record implemented commands, test results and pending checks in [progress.md](progress.md) and [release-matrix.md](release-matrix.md).


## ADDON-02C — Native BASIC

The first interpreter is built as `BASIC.ARM` for the CP/M-ARM CCP and
staged on B:. It uses a C implementation guided by the pinned Microsoft
GW-BASIC sources. See the supported language, source provenance and
limitations in [the BASIC guide](basic.md). Use `make check-basic` and
`make qemu-basic` for the source, disk and native execution checks.
