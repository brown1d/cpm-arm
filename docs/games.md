# Games disk

At the CP/M prompt, select drive E and launch either story.

```text
A>E:
E>DIR
E>FROTZ ZORK1.Z3
E>FROTZ ZORK2.Z3
```

These are separate launches. Zork accepts commands such as `LOOK`, `SAVE`, `RESTORE`, `RESTART` and `QUIT`. Use Backspace or Delete to edit input, and Ctrl-C to return directly to CP/M. The interpreter implements the Z-machine version 3 text interface and uses the active CP/M user area.

VT102 and VT320 display the status above the story while keeping it outside the scrolling text. Frotz reads the terminal's configured dimensions. VT52 and ADM-3A use a scrolling text display with status updates in brackets. To use this display with a serial terminal, add `PLAIN`, as in `FROTZ ZORK1.Z3 PLAIN`. A serial terminal using ANSI mode should match the dimensions in `CPM.INI`.

## Save and install

Each story uses its own save file on E:, such as `ZORK1.SAV`. Answer Y and press Enter to replace a save. The interpreter checks Quetzal saves against the story and preserves the current state if it rejects a restore. CLIB writes through a temporary file, closes and syncs it, then publishes it using the CP/M rename procedure with a backup of the previous save. Wait for `Save synced` and use `SYNC` at the CCP before powering off. A power failure during rename can leave the previous save under `.BAK`.

`make release` and `make qemu-interactive` include the Games disk. Use `make BASE_ONLY=1 release` or `make BASE_ONLY=1 qemu-interactive` for A–D only. `make games-disk` creates `build/games/games-<hash>/GAMES.DSK`. Run `make check-games` for an independent cpmtools comparison. The Pi never formats a missing or invalid E: image.

To add E: to an existing installation, update the kernel, add `E=/DISKS/GAMES.DSK` in the card's `[drives]` section, and install the image in `DISKS`. For an upgrade, retain the old image and extract the saves by user number using `cpmcp -f cpm-arm OLD.DSK 0:ZORK1.SAV ZORK1.SAV` from a directory with the kit's `diskdefs`. Copy them to a separate copy of the new image with `cpmcp -f cpm-arm NEW.DSK ZORK1.SAV 0:ZORK1.SAV`, then extract again and compare the records with `cmp`. Repeat for Zork II and any other user areas. Keep the previous image until restores succeed on the card. Saves retain the release, serial, and checksum of their original story.

### The Hitchhiker’s Guide to the Galaxy

Supply an authorized local Infocom version 3 story file. Releases 47, 56, 58 and 59 have recognized version 3 headers. The story is a commercial title and is a private import. [Interactive Fiction Database](https://ifdb.org/viewgame?id=ouv80gvsl32xlion)

```sh
make games-hitch STORY=/path/to/hitchhiker.z3
make qemu-interactive GAMES_DISK="build/games/private-<hash>/GAMES.DSK"
```

Use the actual output path printed by the first command. To preserve saves from an existing disk, also pass `GAMES_DISK=/path/to/existing/GAMES.DSK` to `make games-hitch`. The importer writes a new private image and checks its binary records. On the Pi, use the resulting image for E:. Enter `FROTZ HITCH.Z3` from E:. The interpreter uses `HITCH.SAV` for saves. A real copy of the title is needed for play and save acceptance. The standard releases ship the two MIT-licensed Zork builds.

## Source and build inputs

Frotz 2.55 comes from the [maintainer's IF Archive release](https://www.ifarchive.org/if-archive/infocom/interpreters/frotz/frotz-2.55.tar.gz), SHA-256 `e3d6912ff94bca724759fe59aa222c1ee23aa4d35ffa15a0b40f72f97887d871`. The native build applies `apps/frotz/upstream.patch` to a separate copy and uses the CP/M console and file bindings in `apps/frotz/cpm.c`. The SDK contributes CRT0, CLIB and the ARM executable ABI. The release carries Frotz COPYING and AUTHORS and the MIT licence for the story code.

Both `.Z3` files are rebuilt from the original code that Microsoft, Xbox and Activision released under MIT. The build uses the release ID supplied by the assembly and pins the assembler serial to `261226`. [Microsoft release announcement](https://opensource.microsoft.com/blog/2025/11/20/preserving-code-that-shaped-generations-zork-i-ii-and-iii-go-open-source/)

| File | Pinned source revision | Release / serial / checksum | Bytes | SHA-256 |
|---|---|---|---:|---|
| ZORK1.Z3 | [97b7b3d](https://github.com/historicalsource/zork1/tree/97b7b3d68c075dd9af7da499c3e9690ada3471fd) | 0 / 261226 / EF9D | 86,742 | `bb0c4775a2332afbaf0bb741fa42f439eff5dd2d7ee4fde74289ca5eaadbc7fa` |
| ZORK2.Z3 | [3da9661](https://github.com/historicalsource/zork2/tree/3da9661098809788a99cef00f00c865c6c204f96) | 0 / 261226 / 5D33 | 92,216 | `ff64d08c473ccfd899a7b5d38dddcd4ae012a49fa057e082639db4a8f6f77b46` |

The pinned Apple Silicon [ZILF/ZAPF 0.10 archive](https://storage.googleapis.com/zilf-releases/0.10/zilf-0.10.0-osx-arm64.tar.gz) has SHA-256 `aa6607a88952c541287c29fa4417490fcbc6d58cb9bc4704cb28c419b5b38dca`. In a clean local copy of each pinned source tree, build Zork I with `Zilf zork1.zil` and `Zapf -s 261226 zork1.zap ZORK1.Z3`. Build Zork II with `Zapf -s 261226 zork2.zap ZORK2.Z3` using the historical assembly and its included files. Compare SHA-256 against the table before using the output. The source archive hashes from GitHub codeload are `06ae7ae8eda6022b6cc122ee202c56915c6312a7facac95785edf11ee2c5894d` for Zork I and `1cf8cf89d54ec8927e9a9086fde055d24da2c70be4106e770a04119e52b0e672` for Zork II.

## Acceptance

Run `make test qemu-storage check-games qemu-games`. Run `make release verify qemu-release` to test the packaged disk. To compare the opening and first move of each story against the host interpreter, build upstream 2.55 with `make dumb` and pass the absolute path as `FROTZ_REFERENCE` when running `make qemu-games`. Checks and UART captures are under `build`.

Physical Pi acceptance is pending. On a spare card, play both games with HDMI and USB, save and quit, enter `SYNC`, then power-cycle and restore both. Repeat over UART with the local keyboard disconnected and record the build ID, board and save-file hashes.
