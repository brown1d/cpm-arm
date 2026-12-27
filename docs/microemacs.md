# MicroEMACS 3.6 on CP/M-ARM

MicroEMACS is a native AArch32 transient. The CP/M command processor loads
`EMACS.ARM`. The editor uses CP/M console and file services and returns to
the command processor on exit. The default release includes it on B: in
`APPS.DSK`, together with `EMACS.HLP`, `EMACS.TXT` and `EMACS.LIC`.

```text
A>B:
B>EMACS C:NOTES.TXT
```

Use the cursor keys to move, then type to insert text. Use Ctrl-A or Ctrl-E
to move to the beginning or end of the line. Ctrl-D deletes the next
character. Ctrl-X D deletes the previous character in all four terminal
modes. In these sequences press Ctrl-X, release it, then press the next key.

| Action | Keys |
|---|---|
| Open a file or start a new one | Ctrl-X Ctrl-F, filename, Enter |
| Save | Ctrl-X Ctrl-S. Wait for `media synced`. |
| Save to another name | Ctrl-X Ctrl-W, filename, Enter |
| Quit | Ctrl-X Ctrl-C. Confirm if there are unsaved edits. |
| Cancel a prompt | Ctrl-G |
| Search | Ctrl-S forward or Ctrl-R backward, pattern, Esc |
| Replace | Esc then R, search text and Esc, replacement text and Esc |
| Set mark, cut region, paste | Esc then Space, Ctrl-W, Ctrl-Y |
| Split window or restore one window | Ctrl-X 2 or Ctrl-X 1 |
| Redraw or open help | Ctrl-X R or Ctrl-X H |

A filename without a drive prefix uses the current drive and user area.
Use `EMACS` alone to start with an empty buffer. The editor supports ASCII
text with tabs and lines up to 8,192 bytes. It accepts LF and CRLF and writes
CRLF, preserving whether there was a final newline. CP/M Ctrl-Z marks text
EOF. Only Ctrl-Z or NUL padding can follow it in the allocated records.
Unsupported control bytes and data after a text EOF cause the editor to
reject the file. Shell and external process commands are unavailable.

Wait for the sync message before powering off. A failed save leaves the
buffer modified so you can retry or save to another drive. An existing
same-name `.BAK` can block replacement. If power fails mid-save, preserve
a copy of the disk image and inspect the destination and its `.BAK` before
retrying. Check the contents of both files before renaming or deleting
either on the working image.

## Local and serial terminals

For HDMI and USB, set the terminal personality with `TERM` or configure
the grid and personality in `CPM.INI`. The editor reads both settings at
startup. For serial use, set the host terminal or emulator to the same
personality, rows and columns, with CR on Enter and flow control and local
echo off. The board's default serial settings are 115200 baud, 8N1. To use a
different serial viewport without changing the local console, for example:

```text
B>EMACS -T VT52 -COLS 80 -ROWS 24 C:NOTES.TXT
```

The modes are VT102, VT320, VT52 and ADM3A. VT320 accepts 7-bit and 8-bit
CSI cursor sequences. Explicit VT52 and ADM3A overrides accept up to 95
columns. Use the physical terminal's actual size, typically 80×24. ADM-3A
uses the same bytes for arrow keys and Ctrl-H/J/K/L. Use Ctrl-X D for
backward delete, Ctrl-X L for kill to line end, Ctrl-X J for newline and
indent, and Ctrl-X R for redraw. Ctrl-F/B/N/P move on all four terminals.
See the [terminal guide](terminal.md) for wiring and configuration.

## Build and upgrade

`make microemacs` builds the transient and map under `build/microemacs`.
`make check-microemacs` checks the terminal byte interface and independently
extracts the distribution files. `make qemu-microemacs` tests the editor
through the native CCP. `make release` includes the add-on. Use
`make BASE_ONLY=1 release` for the base kit without the editor or games.

`make apps-disk` stages a fresh, versioned `APPS.DSK` under
`build/applications`. To retain existing files, back up B: and run
`make apps-disk APPS_DISK=/absolute/path/to/backup/APPS.DSK`. The target
updates a separate output image. Review any filename collision before
using `REPLACE=1`. Copy the staged image to `DISKS/APPS.DSK` on a spare
card and retain the original image. For a card with no B: mapping, add
`B=/DISKS/APPS.DSK` to the `[drives]` section of `CPM.INI`.

The port uses the public-domain MicroEMACS 3.6 archive at revision
`59db2c63d1c9b9286a787cd8592698e7df6651b5` with SHA-256
`199199e9791124d5d2ac9b2de53653cc60e64fd21fb90a692ee5228f215d0974`.
The archive and the CP/M port are in the source kit.
[Upstream archive and notice](https://github.com/troglobit/MicroEMACS/tree/59db2c63d1c9b9286a787cd8592698e7df6651b5)
