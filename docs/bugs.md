# CP/M-ARM | Bug register

Track observed defects separately from the [feature roadmap](feature-plan.md) and [development plan](plan.md). Keep bug identifiers stable. Record reproduction evidence, affected build and hardware, suspected versus confirmed cause, fix and regression results before closing a bug.

| ID | Summary | Status | Proposed priority |
|---|---|---|---|
| BUG-01 | ENTER repeats continuously after release until another key is pressed | Closed — user reports it appears resolved with FEAT-01 | High |
| [BUG-02](#bug-02--monitor-break-chord-does-not-open-the-monitor) | Ctrl+Alt+Pause works in BASIC but does not open the monitor at the CCP prompt | Open | |
| [BUG-03](#bug-03--intermittent-monitor-entry) | The resident monitor appears intermittently | Open | |
| [BUG-04](#bug-04--images-and-mem-are-reported-as-unknown) | `IMAGES` and `MEM` are reported as unknown monitor commands | Open | |
| [BUG-05](#bug-05--monitor-command-list-is-hard-to-read) | Monitor help crowds commands onto shared lines | Fix implemented | |

## BUG-01 — Stuck ENTER key repeat

**Reported behavior:** Intermittently, pressing ENTER causes the console to continuously repeat the ENTER command until another key is pressed.

**Expected behavior:** A single press and release of ENTER generates one logical carriage return. If ENTER is held long enough to invoke key repeat, repetition stops when the key is released, without requiring another keypress. Normal intentional key repeat for other keys must remain functional.

**Impact:** The console may repeatedly submit unintended command lines or input to a running application, making interactive operation unreliable.

**Environment:** Reported on the CP/M-ARM console. The host reproduced a USB report failure that leaves ENTER repeating. The symptom persisted on the user's Pi after installing kit `p10-ee3ba6c2b5e2-2dd6d72be6a5`. The user now reports that it appears resolved with the FEAT-01 terminal emulator. The exact build used for the latest observation, keyboard model, full hardware test results and physical root cause are unconfirmed.

### Reproduction procedure

1. Boot the current CP/M-ARM build and wait for the CCP prompt.
2. Press and release ENTER once, then leave the keyboard untouched. Repeat at intervals, including after typing a command such as DIR.
3. If unstimulated ENTER repetition starts, record it over UART or on HDMI, note the delay and duration, and verify whether pressing another key stops it.
4. Repeat with a deliberately held ENTER key followed by release, with other repeatable keys, and with a second USB keyboard if available.
5. Compare against serial-only input and QEMU USB keyboard injection to distinguish the physical HID, repeat timer and console processing paths.

### Reproduced failure and fix

The host test runs Circle’s HID completion handler, keyboard report decoder and repeat timer code against simulated USB requests and a controlled clock. With the old code, ENTER kept generating carriage returns after a recoverable USB report error and after the error limit stopped polling. The release report never reached the keyboard decoder in those tests. The CP/M console consumes each queued byte once.

The patched HID handler reports when a transfer error invalidates the last key state or a new request cannot be submitted. The keyboard treats this signal as an all-keys-up report, releasing held keys and modifiers. Frame overruns still allow ordinary repeat. The repeat handler ignores callbacks whose timer handle no longer owns the held key. Confirmed input already buffered before release can still be read.

Run `make test-keyboard` for the fault injection and `make qemu-keyboard` for emulated USB input. QEMU passes ENTER taps and hold/release, printable repeat, and unplug/reconnect while ENTER is held. The UART capture is `build/keyboard-uart.log`. [Implementation record](progress.md#bug-01--usb-keyboard-repeat-fix)

### Acceptance and closure

- A host or instrumented keyboard regression exercises a rapid ENTER tap, hold/release, repeated taps, stale timer callbacks and key changes; no new ENTER bytes are generated after processing release (already queued bytes must be distinguishable).
- QEMU USB keyboard tests verify one logical CR for a tap, repeat while held where supported, cessation on release without another key, and normal repeat for printable keys. Existing console, CCP and native utility tests remain passing.
- Physical Pi testing repeats at least 100 ENTER taps and hold/release cycles while idle and running a command, observes several repeat intervals after release, and verifies that no unexpected ENTER submissions persist. Test unplug/reconnect and a second keyboard where available.
- Record the build ID, reproduction evidence, confirmed cause, fix files and test results in `docs/progress.md` when available.

Closed at the user's request based on their observation with FEAT-01. The 100-tap hardware procedure above remains available if the symptom returns.

**On an older build:** If another key stops the repetition, record that in the Pi transcript. If USB input stops entirely, try reconnecting the keyboard and continue over serial if available.

## BUG-02 — Monitor break chord does not open the monitor

**Reported behavior:** With `BREAK ON` enabled, Ctrl+Alt+Pause opens the resident monitor from BASIC. At the idle CCP prompt, the same chord leaves the CCP at its prompt.

**Expected behavior:** With `BREAK ON` enabled, Ctrl+Alt+Pause opens `MON>` from the idle CCP prompt without typing `MON`. `CONT` returns to the same CCP drive and user area when no operation requires a reset. From BASIC, the chord continues to suspend the program, and `CONT` resumes the BASIC session. `BREAK OFF` disables the chord in both contexts. [Monitor commands](monitor.md)

**Current workaround:** Type `MON` at the CCP prompt.

**Environment:** The build ID, Pi model and USB keyboard model were not provided.

### CCP shortcut reproduction and acceptance

1. At the CCP prompt, enter `MON` and `BREAK ON`. Verify that the monitor reports `Break enabled`, then enter `CONT`.
2. At the idle CCP prompt, press Ctrl+Alt+Pause. Verify that `MON>` opens and that `CONT` returns to the same CCP drive and user area. Repeat with `BREAK OFF` and verify that the chord leaves the CCP at its prompt.
3. Launch BASIC, enable the chord, and verify that Ctrl+Alt+Pause opens `MON>` and `CONT` returns to the same BASIC session. Keep the native ARM and Thumb pause and resume tests in `make qemu-monitor`.

## BUG-03 — Intermittent monitor entry

**Reported behavior:** The resident monitor does not always appear when invoked.

**Expected behavior:** The `MON` command and supported break requests consistently display one `MON>` prompt when the system reaches a safe point. `CONT` returns to the caller when no reset is required.

**Scope:** The report does not identify the entry method, foreground program, console, affected build, or failure frequency. The idle CCP keyboard shortcut is tracked separately in [BUG-02](#bug-02--monitor-break-chord-does-not-open-the-monitor).

### Reproduction and acceptance

1. Repeat `MON` and `CONT` from the CCP. Separately, with `BREAK ON`, repeat Ctrl+Alt+Pause and `CONT` from BASIC or another running native program.
2. Record successful and missed entries separately for each method, including the build ID, Pi and keyboard models, console in use, and whether the foreground program continued running or stopped without displaying a prompt.
3. Verify reliable entry and return on the affected path. Compare the hardware results with `make qemu-monitor`.

## BUG-04 — IMAGES and MEM are reported as unknown

**Reported behavior:** At `MON>`, `IMAGES` and `MEM` report `Unknown monitor command`. The report does not specify the arguments, build ID, or hardware.

**Expected behavior:** Both commands are listed in `HELP`. Bare commands should show their usage. Commands with valid arguments should list disk images or display the requested memory bytes. Malformed arguments should produce a command-specific diagnostic.

**Source finding:** The dispatcher matches `IMAGES ` and `MEM ` with a required trailing space, and the input loop strips trailing spaces. Bare commands therefore reach the unknown-command fallback. Whether commands with arguments also failed in the reported session is unconfirmed.

### Reproduction and acceptance

1. From the CCP, enter `MON`, then enter `IMAGES` and `MEM` without arguments. Verify that each command shows its usage.
2. Enter `IMAGES SD:/DISKS` to list images and `MEM 00400100 20` to display 32 bytes from the TPA. Verify that both commands work and that invalid paths or out-of-range addresses produce their existing diagnostics.
3. Add these cases to `make qemu-monitor` and check the same commands on the affected Pi.

## BUG-05 — Monitor command list is hard to read

**Reported behavior:** The monitor command list is unclear when several commands share a line.

**Expected behavior:** `HELP` displays one command per line and shows concrete examples where arguments are required. `NET CONFIG` follows the same format for network and auxiliary settings. Help lines fit a 40-column display.

**Fix:** Reformatted both listings. Examples include `IMAGES SD:/DISKS`, `MEM 00400100 20`, and `AUX TCP CONNECT 192.0.2.10 7000`.

## BUG-06 — Amber appears light blue on HDMI

**Reported behavior:** Amber appears light blue. Board, firmware and
display details were unreported.

**Fix:** Give the Pi legacy framebuffer hint precedence over the
mailbox pixel-order response. The previous kernel reproduced the swapped
red and blue channels in QEMU with the legacy hint on a blue-first
framebuffer. Confirm amber on the affected Pi with the new kernel.
[Framebuffer channel order](terminal.md#framebuffer-channel-order)

## BUG-07 — MBASIC-80 SAVE creates mixed-case filenames

**Status:** Open.

**Reported behavior:** Run Microsoft BASIC-80 as a CP/M-80 `.COM` under
FEAT-05, enter a new BASIC program, then run `SAVE "hello"`. The resulting
directory entry is `hello.BAS`. The report did not identify the BASIC
version, drive, user area or system build.

**Expected behavior:** A save under the name `hello` should create a
conventional uppercase `HELLO.BAS` that can be accessed from the native
CCP and reopened from BASIC.

**Reference behavior:** Digital Research documents uppercase FCB names
and the CCP's conversion of command-line filenames to uppercase. BDOS
file calls use the FCB supplied by the application. An original COM
probe passed a lowercase stem to BDOS MAKE and CLOSE. Both CP/M-ARM
under QEMU and Digital Research CP/M 2.2 under CPMemu stored
`hello   BAS` in the raw directory. CP/M-ARM's `DIR` displayed that case.
This isolates the directory behavior from the listing and host import
tools. The MBASIC-80 edition from the report still needs a reference run
to determine its filename parsing behavior.
[Digital Research FCB and CCP conventions](https://deramp.com/downloads/mfe_archive/040-Software/Digital%20Research/CPM2-2/Manuals/CPM%2022%20Manual%20searchable.pdf#page=145)

### Reproduction and acceptance

1. With the reported MBASIC-80 edition on a writable scratch image, enter
   `10 PRINT "HELLO"` and `SAVE "hello"`, then quit with `SYSTEM`.
   Check `DIR` and the raw directory entry. Run the same edition and
   commands on CP/M 2.2.
2. Decide where to enforce uppercase based on the reference test. Treat
   any normalization in the CP/M-ARM BDOS bridge as an explicit filename
   policy. Preserve FCB attribute bits and define collision handling for
   existing mixed-case entries before changing shared file operations.
3. Verify the resulting file is discoverable and can be loaded from BASIC,
   and that the save preserves existing programs on the same drive.
