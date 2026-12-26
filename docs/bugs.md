# CP/M-ARM | Bug register

Track observed defects separately from the [feature roadmap](feature-plan.md) and [development plan](plan.md). Keep bug identifiers stable. Record reproduction evidence, affected build and hardware, suspected versus confirmed cause, fix and regression results before closing a bug.

| ID | Summary | Status | Proposed priority |
|---|---|---|---|
| BUG-01 | ENTER repeats continuously after release until another key is pressed | Open — still reproducible on physical Pi | High |

## BUG-01 — Stuck ENTER key repeat

**Reported behavior:** Intermittently, pressing ENTER causes the console to continuously repeat the ENTER command until another key is pressed.

**Expected behavior:** A single press and release of ENTER generates one logical carriage return. If ENTER is held long enough to invoke key repeat, repetition stops when the key is released, without requiring another keypress. Normal intentional key repeat for other keys must remain functional.

**Impact:** The console may repeatedly submit unintended command lines or input to a running application, making interactive operation unreliable.

**Environment:** Reported on the CP/M-ARM console. The original report did not identify the build, keyboard model or USB connection. The host reproduced a USB report failure that leaves ENTER repeating. The user reports that the physical symptom still occurs after the host/QEMU work. The user staged and copied local kit `p10-ee3ba6c2b5e2-2dd6d72be6a5` to the Pi card. The keyboard model and a UART/HID capture remain pending. The cause of the remaining physical symptom is unconfirmed.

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
- Record exact build ID, reproduction evidence, confirmed cause, fix files, commands, results and remaining checks in `docs/progress.md`. Mark the bug closed only after the original physical symptom has been verified absent; emulator-only success is not sufficient.

**On an older build:** If another key stops the repetition, record that in the Pi transcript. If USB input stops entirely, try reconnecting the keyboard and continue over serial if available.
