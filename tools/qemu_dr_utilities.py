# SPDX-License-Identifier: GPL-3.0-or-later
"""Test the locally rebuilt Digital Research ED and PIP in QEMU."""

import subprocess
import tempfile
from pathlib import Path

from disks import BLOCK_BYTES, BLOCKS, DIRECTORY_BLOCKS, DRIVES, OUTPUT, image_bytes, seeds
from project import BOOT, validate
from qemu import CCP_PROMPT, regression
from qemu_ccp import command, independent_names
from qemu_storage import make_card, mtools
from qemu_utilities import BINARY, ask, check_file

NOTE = b"DIGITAL RESEARCH ARM PORT\r\n"


def test_editor(work):
    work.mkdir()
    lines = [f"Line {index:02d} sample\r\n".encode() for index in range(1, 75)]
    records = [f"Record {index:03d} ".encode().ljust(62, b"x") + b"\r\n"
               for index in range(1, 851)]
    large = records[:680]
    mixed = [b"Mixed One\r\n", b"Mixed Two\r\n", b"Unread Three\r\n"]
    added = b"New line at the end\r\n"
    fixtures = {"PAGES": lines, "LARGE": large, "SPILL": records, "CASE": mixed}
    images = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    for drive, files in (
        ("A", {**seeds("A"), "ED.ARM": Path("build/apps/ED.ARM").read_bytes()}),
        ("C", {**seeds("C"), **{f"{name}.TXT": b"".join(data) for name, data in fixtures.items()}}),
    ):
        name = DRIVES[drive]
        images[name] = work / name
        images[name].write_bytes(image_bytes(files))
    card = work / "card.img"
    make_card(card, images)

    def check(proc, selector, transcript):
        def send(text, prompt=b"*"):
            return command(proc, selector, transcript, text + b"\r", prompt)

        def show(text, *expected):
            result = send(text).partition(b"\r\n")[2][:-1]
            if result != b"".join(expected):
                raise ValueError(f"ED {text!r}: expected {b''.join(expected)!r}, got {result!r}")

        send(b"ED C:PAGES.TXT")
        show(b"-V")
        show(b"T")
        show(b"A")
        show(b"2T", lines[0])
        show(b"2A")
        show(b"+3T", *lines[:3])
        show(b"0T")
        show(b"7C0T", lines[0][:7])
        show(b"T", lines[0][7:])
        show(b"2L-T", lines[1])
        show(b"#A")
        show(b"B0P", *lines[:23])
        show(b"T", lines[0])
        show(b"+2P", *lines[23:69])
        show(b"T", lines[46])
        show(b"-3P", *lines[23:46], *lines[:23])
        show(b"T", lines[0])
        show(b"B3P", *lines[23:])
        show(b"T", lines[69])
        show(b"-B-2P", *lines[51:], *lines[28:51])
        show(b"T", lines[28])
        show(b"-B-#T", *lines)
        result = command(proc, selector, transcript, b"B#T\r!", b"*")
        if b'Break "#" at T' not in result or lines[-1] in result:
            raise ValueError(f"ED T continued past an abort key: {result!r}")
        show(b"T", lines[0])
        send(b"-Bi", b"\r\n")
        ask(proc, selector, transcript, added + b"\x1a", added, b"*")
        send(b"E", CCP_PROMPT)

        send(b"ED C:LARGE.TXT")
        show(b"-V")
        show(b"0A")
        show(b"B350LT", large[350])
        show(b"B440LT")
        show(b"B#A")
        show(b"B670LT", large[670])
        show(b"-3T", *large[667:670])
        send(b"E", CCP_PROMPT)

        send(b"ED C:SPILL.TXT")
        show(b"-V")
        result = send(b"#A")
        if b'Break ">" at A' not in result:
            raise ValueError(f"ED #A failed to report a full buffer: {result!r}")
        show(b"#W")
        show(b"#A")
        send(b"E", CCP_PROMPT)

        send(b"ED C:CASE.TXT")
        show(b"-V")
        show(b"UA1a")
        show(b"B#T", mixed[0].upper(), mixed[1])
        send(b"E", CCP_PROMPT)

    regression("ccp", card=card, log=Path("build/ed-cpm22-uart.log"), dialogue=check)
    edited = work / "edited.dsk"
    mtools("mcopy", "-i", card, f"::/DISKS/{DRIVES['C']}", edited)
    for name, contents in fixtures.items():
        check_file(edited, f"{name}.BAK", b"".join(contents), work)
        expected = contents
        if name == "CASE":
            expected = [mixed[0].upper(), *mixed[1:]]
        if name == "PAGES":
            expected = [*contents, added]
        check_file(edited, f"{name}.TXT", b"".join(expected), work)
    print("PASS Digital Research ARM ED append, type and page commands")


def dialogue(proc, selector, transcript):
    def send(text, expected, prompt=CCP_PROMPT):
        ask(proc, selector, transcript, text, expected, prompt)

    send(b"ED C:NOTE.TXT\r", b"new file", b"*")
    send(b"I\r", b"1:  ", b"1:  ")
    send(NOTE + b"\x1a", NOTE, b"*")
    send(b"H\r", b"H\r\n", b"*")
    send(b"#A\r", b"#A", b"*")
    send(b"B\r", b"B", b"*")
    send(b"#T\r", NOTE, b"*")
    send(b"E\r", b"E\r\n")
    send(b"TYPE C:NOTE.TXT\r", NOTE)
    send(b"ED C:NOTE.TXT\r", b"*", b"*")
    send(b"#A\r", b"#A", b"*")
    send(b"B\r", b"B", b"*")
    send(b"#T\r", NOTE, b"*")
    send(b"E\r", b"E\r\n")
    send(b"PIP D:NOTE.TXT=C:NOTE.TXT\r", CCP_PROMPT)
    send(b"TYPE D:NOTE.TXT\r", NOTE)
    send(b"PIP D:LOWER.TXT=C:NOTE.TXT[L]\r", CCP_PROMPT)
    send(b"TYPE D:LOWER.TXT\r", NOTE.lower())
    send(b"PIP D:BIG.BIN=C:BIG.BIN[O]\r", CCP_PROMPT)
    send(b"SYNC\r", b"SYNC: media synced")


def test(work, case):
    work.mkdir()
    system = {**seeds("A"), "SYNC.ARM": Path("build/apps/SYNC.ARM").read_bytes()}
    system.update({name: (Path("build/apps") / name).read_bytes() for name in ("ED.ARM", "PIP.ARM")})
    source = {**seeds("C"), "BIG.BIN": BINARY}
    destination = seeds("D")
    if case != "success":
        source["NOTE.TXT"] = NOTE
    if case in ("full", "partial"):
        free = 1 if case == "partial" else 0
        destination["FILL.BIN"] = bytes((BLOCKS - DIRECTORY_BLOCKS - 1 - free) * BLOCK_BYTES)
    images = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    for drive, files in (("A", system), ("C", source), ("D", destination)):
        name = DRIVES[drive]
        images[name] = work / name
        images[name].write_bytes(image_bytes(files))
    card = work / "card.img"
    make_card(card, images)
    if case == "read-only":
        mtools("mattrib", "-i", card, "+r", f"::/DISKS/{DRIVES['D']}")

    def fail(proc, selector, transcript):
        expected = b"Destination drive is read-only." if case == "read-only" else b"ERROR: DISK WRITE"
        copy = b"PIP D:BIG.BIN=C:BIG.BIN[O]\r" if case == "partial" else b"PIP D:NOTE.TXT=C:NOTE.TXT\r"
        ask(proc, selector, transcript, copy, expected)
        ask(proc, selector, transcript, b"TYPE C:NOTE.TXT\r", NOTE)
        if case == "partial":
            ask(proc, selector, transcript, b"PIP D:NOTE.TXT=C:NOTE.TXT\r", CCP_PROMPT)
            ask(proc, selector, transcript, b"TYPE D:NOTE.TXT\r", NOTE)

    regression("ccp", card=card, log=Path("build") / f"dr-{case}-uart.log",
               dialogue=dialogue if case == "success" else fail)
    if case == "success":
        def cold(proc, selector, transcript):
            ask(proc, selector, transcript, b"TYPE D:NOTE.TXT\r", NOTE)

        regression("ccp", card=card, log=Path("build/dr-cold-uart.log"), dialogue=cold)
    original = work / "source.dsk"
    copied = work / "destination.dsk"
    for drive, path in (("C", original), ("D", copied)):
        mtools("mcopy", "-i", card, f"::/DISKS/{DRIVES[drive]}", path)
    check_file(original, "NOTE.TXT", NOTE, work)
    if case == "success":
        check_file(copied, "NOTE.TXT", NOTE, work)
        check_file(copied, "LOWER.TXT", NOTE.lower(), work)
        check_file(copied, "BIG.BIN", BINARY, work)
        check_file(original, "NOTE.BAK", NOTE, work)
    else:
        if original.read_bytes() != images[DRIVES["C"]].read_bytes():
            raise ValueError("destination failure modified the source")
        expected = set(destination)
        if case == "partial":
            expected.add("NOTE.TXT")
            check_file(copied, "NOTE.TXT", NOTE, work)
        if set(independent_names(copied)) != expected:
            raise ValueError("destination failure left an unexpected file")
        if case == "read-only" and copied.read_bytes() != images[DRIVES["D"]].read_bytes():
            raise ValueError("write-protected destination changed")
    print(f"PASS Digital Research ARM utilities: {case}")


def main():
    validate(BOOT)
    with tempfile.TemporaryDirectory(dir="build") as temporary:
        test_editor(Path(temporary) / "ed")
        for case in ("success", "full", "partial", "read-only"):
            test(Path(temporary) / case, case)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
