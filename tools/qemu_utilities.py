# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the native ED, PIP and SYNC through the real CCP."""

import subprocess
import tempfile
from pathlib import Path

from disks import (BLOCK_BYTES, BLOCKS, DIRECTORY_BLOCKS, DRIVES, EXTENT_BYTES,
                   OUTPUT, image_bytes, record_data, seeds)
from project import BOOT, validate
from qemu import CCP_PROMPT, regression
from qemu_ccp import command, cpmtools, independent_names
from qemu_storage import make_card, mtools

NOTE = b"Phase 09: a unique note written by ED.\r\n"
OLD = b"Original text before editing.\r\n"
APPEND = b"A second line added to the original.\r\n"
BINARY = bytes(range(256)) * (EXTENT_BYTES // 256 + 3)

def ask(proc, selector, transcript, text, expected, prompt=CCP_PROMPT):
    result = command(proc, selector, transcript, text, prompt)
    if expected not in result:
        raise ValueError(f"{text!r}: expected {expected!r}, got {result!r}")


def success(proc, selector, transcript):
    def send(text, expected, prompt=CCP_PROMPT):
        ask(proc, selector, transcript, text, expected, prompt)

    send(b"ED C:NOTE.TXT\r", b"\r\n*", b"*")
    send(b"I\r", b"I\r\n", b"I\r\n")
    send(NOTE + b"\x1a", NOTE, b"*")
    send(b"E\r", b"ED: saved and synced")
    send(b"ED C:NOTE.TXT\r", b"use #A", b"*")
    send(b"#A\r", b"#A", b"*")
    send(b"#T\r", NOTE, b"*")
    send(b"Q\r", b"Q")
    send(b"PIP D:NOTE.TXT=C:NOTE.TXT\r", b"PIP: copied and synced")
    send(b"TYPE D:NOTE.TXT\r", NOTE)
    send(b"PIP D:NOTE.TXT=C:NOTE.TXT\r", b"PIP: destination already exists")
    send(b"PIP D:BIG.BIN=C:BIG.BIN\r", b"PIP: copied and synced")
    send(b"ED C:EDIT.TXT\r", b"use #A", b"*")
    send(b"#A\r", b"#A", b"*")
    send(b"I\r", b"I\r\n", b"I\r\n")
    send(APPEND + b"\x1a", APPEND, b"*")
    send(b"E\r", b"ED: saved and synced")
    send(b"TYPE C:EDIT.TXT\r", OLD + APPEND)
    send(b"SYNC\r", b"SYNC: media synced")


def extract(disk, name, output):
    cpmtools("cpmcp", [disk.resolve(), f"0:{name}", output.resolve()])
    return output.read_bytes()


def check_file(disk, name, expected, work):
    output = work / f"{disk.stem}-{name}"
    if extract(disk, name, output) != record_data(expected):
        raise ValueError(f"{name} in {disk} does not match the expected records")


def run_case(work, case):
    work.mkdir()
    images = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    source_files = {**seeds("C"), "BIG.BIN": BINARY, "EDIT.TXT": OLD}
    destination_files = seeds("D")
    if case != "success":
        source_files["NOTE.TXT"] = NOTE
    if case in ("full", "partial"):
        free_blocks = 1 if case == "partial" else 0
        filled = BLOCKS - DIRECTORY_BLOCKS - 1 - free_blocks
        destination_files["FILL.BIN"] = b"U" * (filled * BLOCK_BYTES)
    files = seeds("A")
    files["SYNC.ARM"] = Path("build/apps/SYNC.ARM").read_bytes()
    for name in ("ED.ARM", "PIP.ARM"):
        files[name] = (Path("build/apps/phase09") / name).read_bytes()
    for drive, entries in (("A", files), ("C", source_files), ("D", destination_files)):
        images[DRIVES[drive]] = work / DRIVES[drive]
        images[DRIVES[drive]].write_bytes(image_bytes(entries))

    card = work / "card.img"
    make_card(card, images)
    if case == "read-only":
        mtools("mattrib", "-i", card, "+r", f"::/DISKS/{DRIVES['D']}")

    def failure(proc, selector, transcript):
        text = b"PIP D:NOTE.TXT=C:NOTE.TXT\r"
        error = b"PIP: destination disk is full"
        if case == "read-only":
            error = b"PIP: destination drive is read-only"
        if case == "partial":
            text = b"PIP D:BIG.BIN=C:BIG.BIN\r"
        ask(proc, selector, transcript, text, error)
        ask(proc, selector, transcript, b"TYPE C:NOTE.TXT\r", NOTE)
        if case == "partial":
            ask(proc, selector, transcript, b"PIP D:NOTE.TXT=C:NOTE.TXT\r", b"PIP: copied and synced")
        else:
            ask(proc, selector, transcript, b"ED D:FAIL.TXT\r", b"\r\n*", b"*")
            ask(proc, selector, transcript, b"I\r", b"I\r\n", b"I\r\n")
            ask(proc, selector, transcript, NOTE + b"\x1a", NOTE, b"*")
            ask(proc, selector, transcript, b"E\r", error.replace(b"PIP:", b"ED:"), b"*")
            ask(proc, selector, transcript, b"Q\r", b"Q")
        ask(proc, selector, transcript, b"SYNC\r", b"SYNC: media synced")

    regression("ccp", card=card, log=Path("build") / f"utilities-{case}-uart.log",
               dialogue=success if case == "success" else failure)
    if case == "success":
        def cold_reopen(proc, selector, transcript):
            ask(proc, selector, transcript, b"TYPE D:NOTE.TXT\r", NOTE)
        regression("ccp", card=card, log=Path("build/utilities-cold-uart.log"), dialogue=cold_reopen)

    source = work / "source.dsk"
    destination = work / "destination.dsk"
    for drive, output in (("C", source), ("D", destination)):
        mtools("mcopy", "-i", card, f"::/DISKS/{DRIVES[drive]}", output)
    check_file(source, "NOTE.TXT", NOTE, work)
    expected_names = set(destination_files)
    if case in ("success", "partial"):
        expected_names.add("NOTE.TXT")
        check_file(destination, "NOTE.TXT", NOTE, work)
    if case == "success":
        expected_names.add("BIG.BIN")
        check_file(source, "EDIT.TXT", OLD + APPEND, work)
        check_file(source, "EDIT.BAK", OLD, work)
        check_file(source, "BIG.BIN", BINARY, work)
        check_file(destination, "BIG.BIN", BINARY, work)
        if set(independent_names(source)) != set(source_files) | {"NOTE.TXT", "EDIT.BAK"}:
            raise ValueError("source drive directory contains unexpected changes")
    elif source.read_bytes() != images[DRIVES["C"]].read_bytes():
        raise ValueError(f"{case} destination error changed the source image")
    if case == "read-only" and destination.read_bytes() != images[DRIVES["D"]].read_bytes():
        raise ValueError("read-only destination image changed")
    if case in ("full", "partial"):
        check_file(destination, "FILL.BIN", destination_files["FILL.BIN"], work)
    if set(independent_names(destination)) != expected_names:
        raise ValueError(f"{case} left an unexpected file on the destination drive")
    print(f"PASS ED/PIP {case}, independent cpmtools verification")


def main():
    validate(BOOT)
    with tempfile.TemporaryDirectory(dir="build") as temp:
        for case in ("success", "full", "partial", "read-only"):
            run_case(Path(temp) / case, case)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
