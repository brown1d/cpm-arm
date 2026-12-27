# SPDX-License-Identifier: GPL-3.0-or-later
"""Boot the exact staged kernel and images, edit and copy a note, then cold-boot."""

import json
import subprocess
import sys
import tempfile
from pathlib import Path

from disks import DRIVES, GAMES_IMAGE, record_data
from games import inspect_disk
from project import IMAGE, digest, require
from qemu import BOOT_END, CCP_PROMPT, regression
from qemu_ccp import run_commands
from qemu_basic import SOURCE as BASIC_SOURCE, cold_basic, release_basic
from qemu_games import check_installed, verify_saves
from qemu_microemacs import BP, RELEASE_TEXT, edit_release, send as editor_command
from qemu_storage import make_card, mtools
from qemu_utilities import ask
from release import DR_UTILITY_SET, SD_BOOT, extract, names_on_disk, release_path, verify_release


def main(argument):
    root = release_path(argument)
    info = verify_release(root)
    version = info["build_id"]
    sd = root / "SD"
    drives = {**DRIVES, "E": GAMES_IMAGE} if info.get("games") else DRIVES
    images = {name: sd / "DISKS" / name for name in drives.values()}
    evidence = Path("build/release-evidence") / root.name
    evidence.mkdir(parents=True, exist_ok=True)
    note = f"Release persistence check {version}.\r\n".encode("ascii")
    digital_research = info.get("utility_set") == DR_UTILITY_SET
    native_toolchain = info.get("native_toolchain")
    microemacs = info.get("microemacs")
    basic = info.get("basic")
    if digital_research:
        note = note.upper()

    with tempfile.TemporaryDirectory(dir="build") as temporary:
        work = Path(temporary)
        card = work / "card.img"
        make_card(card, images, config=sd / "CPM.INI")
        for name in SD_BOOT:
            mtools("mcopy", "-i", card, sd / name, "::/")
        before = {name: digest(path) for name, path in images.items()}
        names_a = names_on_disk(root, images[DRIVES["A"]])
        names_b = names_on_disk(root, images[DRIVES["B"]])
        readme = extract(root, images[DRIVES["A"]], "README.TXT", work / "readme").partition(b"\x1a")[0]

        def dialogue(proc, selector, transcript):
            run_commands(proc, selector, transcript, names_a, names_b, readme)
            if info.get("games"):
                check_installed(proc, selector, transcript)

            def send(text, expected, prompt=CCP_PROMPT):
                ask(proc, selector, transcript, text, expected, prompt)

            if info.get("resident_services") == 1:
                monitor = b"MON> "
                send(b"MON\r", b"CP/M resident monitor", monitor)
                send(b"NET STATUS\r", b"NET off", monitor)
                send(b"TIME\r", b"Clock unset", monitor)
                send(b"CONT\r", CCP_PROMPT)
            if info.get("terminal"):
                send(b"TERM\r", b"VT102 80x25")
                send(b"TERM ADM3A\r", b"ADM3A 80x25")
                send(b"TERMTEST\r", b"TERMTEST PASS")
                send(b"TERM VT102\r", b"VT102 80x25")
                if info["terminal"] >= 2:
                    send(b"TERM\r", b"Color WHITE")
                    send(b"TERM COLOR AMBER\r", b"\r\nAMBER\r\n")
            if microemacs:
                edit_release(proc, selector, transcript)
            if basic:
                release_basic(proc, selector, transcript)
            send(b"HELLO DAVID\r", b"Hello, DAVID\r\n")
            send(b"HELLO DAVID\r", b"Hello, DAVID\r\n")
            if info.get("z80"):
                send(b"ZHELLO\r", b"Hello from CP/M-80\r\n")
                send(b"ZHELLO.COM\r", b"Hello from CP/M-80\r\n")
            send(b"THUMB DAVID\r", b"Hello, DAVID\r\n")
            send(b"BIOSTEST\r", b"\r\nB\r\nA>")
            send(b"ABITEST PROBE.DAT SECOND.DAT\r", b"ABI OK\r\n")
            if digital_research:
                send(b"STAT A:\r", b"A: RW, Free Space:")
                send(b"DUMP README.TXT\r", b"00000000: 43 50 2F 4D")
                send(b"DDT HELLO.ARM\r", b"ENTRY 00400118 ARM", b"\r\n-")
                send(b"Q\r", CCP_PROMPT)
                confirm = b"Type OVERWRITE D: to continue: "
                send(b"COPY D:=C:\r", confirm, confirm)
                send(b"N\r", b"COPY: cancelled")
                send(b"ED C:NOTE.TXT\r", b"new file", b": *")
                send(b"I\r", b"1:  ", b"1:  ")
            else:
                send(b"ED C:NOTE.TXT\r", b"\r\n*", b"*")
                send(b"I\r", b"I\r\n", b"I\r\n")
            send(note + b"\x1a", note, b"*")
            send(b"E\r", b"E\r\n" if digital_research else b"ED: saved and synced")
            send(b"TYPE C:NOTE.TXT\r", note)
            if microemacs:
                editor_command(proc, selector, transcript, b"B:\r", BP)
                editor_command(proc, selector, transcript, b"EMACS C:NOTE.TXT\r", note.rstrip())
                editor_command(proc, selector, transcript, b"\x18\x03", BP)
                editor_command(proc, selector, transcript, b"A:\r", CCP_PROMPT)
            if digital_research:
                send(b"ED C:NOTE.TXT\r", b": *", b": *")
                send(b"A\r", b"A\r\n", b": *")
                send(b"T\r", note, b": *")
                send(b"0P\r", note, b": *")
                send(b"E\r", b"E\r\n")
                if microemacs:
                    send(b"ED C:EMTEST.TXT\r", b": *", b": *")
                    send(b"A\r", b"\r\n", b": *")
                    send(b"T\r", RELEASE_TEXT, b": *")
                    send(b"Q\r", b"Q-(Y/N)?", b"Q-(Y/N)? ")
                    send(b"Y", CCP_PROMPT)
            send(b"PIP D:NOTE.TXT=C:NOTE.TXT\r",
                 CCP_PROMPT if digital_research else b"PIP: copied and synced")
            send(b"TYPE D:NOTE.TXT\r", note)
            if digital_research:
                send(b"PIP D:LOWER.TXT=C:NOTE.TXT[L]\r", CCP_PROMPT)
                send(b"TYPE D:LOWER.TXT\r", note.lower())
            if native_toolchain:
                send(b"ASARM DEVHELLO.S C:HELLO.O\r", b"object saved and synced")
                send(b"ASARM PRINT.S C:PRINT.O\r", b"object saved and synced")
                send(b"ASARM MORE.S C:MORE.O\r", b"object saved and synced")
                send(b"ARARM R C:DEMO.A C:PRINT.O C:MORE.O\r", b"archive synced")
                send(b"LOARM C:DEMO.ARM=C:HELLO.O,C:DEMO.A\r", b"executable and map synced")
                send(b"C:DEMO DAVID\r", b"Hello, DAVID")
            if native_toolchain == 2:
                send(b"SIZEARM C:DEMO.ARM\r", b"ARM version 1")
                send(b"CC -C SAMPLE.C -O C:SAMPLE.O\r", b"SAMPLE.O saved and synced")
                send(b"CC -C HELPER.C -O C:HELPER.O\r", b"HELPER.O saved and synced")
                send(b"LOARM C:SNATIVE.ARM=CRT0.O,C:SAMPLE.O,C:HELPER.O,CLIB.A\r", b"executable and map synced")
                send(b"C:SNATIVE DAVID\r", b"SDK DAVID 7")
            send(b"SYNC\r", b"SYNC: media synced")
            require(transcript.count(BOOT_END) == 1, "unexpected reset before cold boot")

        def cold(proc, selector, transcript):
            if info.get("terminal", 0) >= 2:
                ask(proc, selector, transcript, b"TERM COLOR\r", b"\r\nWHITE\r\n")
            if info.get("z80"):
                ask(proc, selector, transcript, b"ZHELLO.COM\r", b"Hello from CP/M-80\r\n")
            if basic:
                cold_basic(proc, selector, transcript)
            if info.get("games"):
                check_installed(proc, selector, transcript, restoring=True)
            ask(proc, selector, transcript, b"TYPE D:NOTE.TXT\r", note)
            if microemacs:
                ask(proc, selector, transcript, b"TYPE C:EMTEST.TXT\r", RELEASE_TEXT)
            if native_toolchain:
                ask(proc, selector, transcript, b"C:DEMO DAVID\r", b"Hello, DAVID")
            if native_toolchain == 2:
                ask(proc, selector, transcript, b"C:SNATIVE DAVID\r", b"SDK DAVID 7")

        regression("ccp", card=card, log=evidence / "uart.log", dialogue=dialogue,
                   kernel=sd / IMAGE, identifier=version)
        regression("ccp", card=card, log=evidence / "cold-uart.log", dialogue=cold,
                   kernel=sd / IMAGE, identifier=version)

        after = {}
        for drive, name in drives.items():
            copied = work / name
            mtools("mcopy", "-i", card, f"::/DISKS/{name}", copied)
            after[name] = digest(copied)
            if drive in "CD":
                actual = extract(root, copied, "NOTE.TXT", work / f"{drive}-note")
                require(actual == record_data(note), f"independent note comparison failed on {drive}")
                if drive == "C" and basic:
                    basic_source = extract(root, copied, "SQUARES.BAS", work / "basic-source")
                    require(basic_source == record_data(BASIC_SOURCE), "BASIC saved records differ")
                if drive == "C" and microemacs:
                    editor_note = extract(root, copied, "EMTEST.TXT", work / "editor-note")
                    require(editor_note == record_data(RELEASE_TEXT), "MicroEMACS saved records differ")
                if drive == "C" and native_toolchain == 2:
                    sdk = extract(root, copied, "SDK.TXT", work / "sdk-note")
                    require(sdk == record_data(b"DAVID 7\r\n"), "native compiler demo file differs")
                if drive == "D" and digital_research:
                    lower = extract(root, copied, "LOWER.TXT", work / "lower-note")
                    require(lower == record_data(note.lower()), "PIP lowercase copy differs")
            elif drive == "E":
                verify_saves(inspect_disk(images[name]), inspect_disk(copied))
            else:
                require(after[name] == before[name], f"unexpected write to drive {drive}")

    require(verify_release(root) == info, "staged release changed during the test")
    summary = {"release": root.name, "build_id": version, "board": "QEMU raspi3b",
               "qemu": subprocess.check_output(["qemu-system-aarch64", "--version"], text=True).splitlines()[0],
               "utility_set": info.get("utility_set", "phase09"),
               "native_toolchain": native_toolchain,
               "microemacs": bool(microemacs), "basic": bool(basic),
               "kernel_sha256": digest(sd / IMAGE), "initial_image_sha256": before, "final_image_sha256": after,
               "note": note.decode("ascii").strip(), "result": "pass"}
    (evidence / "result.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="ascii")
    print(f"PASS released image cold-boot persistence and independent note comparison: {evidence}")


if __name__ == "__main__":
    try:
        main(sys.argv[1] if len(sys.argv) > 1 else None)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
