# SPDX-License-Identifier: GPL-3.0-or-later
"""Test the locally rebuilt Digital Research ED and PIP in QEMU."""

import subprocess
import tempfile
from pathlib import Path

from disks import BLOCK_BYTES, BLOCKS, DIRECTORY_BLOCKS, DRIVES, OUTPUT, image_bytes, seeds
from project import BOOT, validate
from qemu import CCP_PROMPT, regression
from qemu_ccp import independent_names
from qemu_storage import make_card, mtools
from qemu_utilities import BINARY, ask, check_file

NOTE = b"DIGITAL RESEARCH ARM PORT\r\n"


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
    system.update({name: (Path("build/dr-apps") / name).read_bytes() for name in ("ED.ARM", "PIP.ARM")})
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
        for case in ("success", "full", "partial", "read-only"):
            test(Path(temporary) / case, case)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
