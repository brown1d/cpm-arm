# Native ED, PIP and SYNC

Run `make qemu-interactive` to use these utilities on a disposable card. For a Pi card, install `ED.ARM`, `PIP.ARM` and `SYNC.ARM` from `make apps` inside the CP/M A: image using the same cpmtools procedure as for HELLO. Use the phase 09 kernel from `make bootdir`. [SD card instructions](../README.md#rebuild-and-run)

## Create a note and copy it

1. At `A>`, enter `ED C:NOTE.TXT` and press Enter.
2. At `*`, enter `I` and press Enter. Type a unique line and press Enter.
3. Press Ctrl-Z to return to the `*` prompt. Enter `E` to save and return to the CCP. ED reports `saved and synced`.
4. To reopen, enter `ED C:NOTE.TXT`, then `#A` to load the file and `#T` to display it. Enter `Q` to exit.
5. Enter `PIP D:NOTE.TXT=C:NOTE.TXT`, then `TYPE D:NOTE.TXT`. PIP reports `copied and synced`.
6. Enter `SYNC` to check that the mounted images have synced. Wait for `SYNC: media synced` before powering off.

## Supported commands

| Utility | Supported behavior |
|---|---|
| `ED [drive:]name[.type]` | Work on up to 32 KiB of plain ASCII text in the current user area. `#A` loads an existing file once. `I` appends text with backspace on the current line and Ctrl-Z to leave insert mode. `#T` displays the buffer. `E` saves and exits, and `Q` or Ctrl-C discards unsaved changes. Saved text uses CR/LF for entered lines and Ctrl-Z for end-of-file and record padding. |
| `PIP [drive:]dest[.type]=[drive:]source[.type]` | Copy a single file into a new destination in the current user area. Copies complete 128-byte records, including binary bytes and any final padding. A destination that already exists is an error. |
| `SYNC` | Flush every mounted CP/M image and report whether all flushes succeeded. |

ED and PIP accept explicit drives A–D and uppercase CP/M 8.3 names with letters, digits, hyphen, underscore or dollar sign. The default is the current drive. ED implements append and display through an in-memory buffer. PIP implements a single file-to-file copy. The wider Digital Research command sets include cursor movement, search and substitution in ED, and wildcards, concatenation, device transfers, attributes and options in PIP. Those commands are outside this subset.

Both utilities write a temporary `name.$$$` on the destination drive. A successful operation closes and syncs the file, renames it to the requested name, and syncs again. ED preserves an edited original as `name.BAK` and refuses to replace an existing backup. Full destinations report an error and the utility removes its temporary file. If a previous interrupted operation leaves a `.$$$` file, review that file before reusing its name. A write-protected image is detected before creating a temporary file.

## Compatibility and evidence

The phase 01 source audit located Digital Research's CP/M-8K-derived `ed.c` and `pip.c` in the pinned CP/M-M3 tree at `88d3425f9fca587e1741565b0a7aac04a0db22e8`. That tree contains the Cortex-M-specific application startup, runtime and historical data-size assumptions. The ARM utilities are original implementations of the command subset above. They use the published ARM base page and BDOS for all file operations. [Digital Research CP/M 2.2 Operating System Manual, July 1982](https://deramp.com/downloads/mfe_archive/040-Software/Digital%20Research/CPM2-2/Manuals/CPM_Operating_System_Manual_Jul82.pdf)

`make qemu-utilities` exercises the commands on QEMU raspi3b and compares records with cpmtools. It verifies ED create, reopen and append with a backup; PIP text and multi-extent binary copies; successful sync and a separate cold boot; and full, nearly full and FAT-write-protected destinations. The historical reference utility runs and the physical Pi power-cycle check remain pending. [Compatibility matrix](compatibility.md#compatibility-suite-and-acceptance-matrix)
