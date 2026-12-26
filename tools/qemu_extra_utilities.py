# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise native STAT, DUMP, COPY, and the DDT-ARM image monitor."""

import subprocess
import tempfile
from pathlib import Path

from disks import DRIVES, OUTPUT, image_bytes, seeds
from project import BOOT, validate
from qemu import CCP_PROMPT, regression
from qemu_ccp import command, independent_names
from qemu_storage import make_card, mtools

PROGRAMS = ("STAT.ARM", "DUMP.ARM", "COPY.ARM", "DDT.ARM")
BYTES = bytes(range(256))


def ask(proc, selector, transcript, text, expected, prompt=CCP_PROMPT, timeout=10):
    response = command(proc, selector, transcript, text, prompt, timeout)
    if expected not in response:
        raise ValueError(f"{text!r}: expected {expected!r}, got {response!r}")
    return response


def dialogue(proc, selector, transcript):
    def send(text, expected, prompt=CCP_PROMPT, timeout=10):
        return ask(proc, selector, transcript, text, expected, prompt, timeout)

    send(b"STAT\r", b"Space:")
    send(b"STAT C:\r", b"C: RW, Free Space:     8,152k")
    send(b"STAT README.TXT\r", b"README.TXT")
    dump = send(b"DUMP BYTES.BIN\r", b"000000F0: F0 F1 F2 F3")
    lines = [line for line in dump.splitlines() if b": " in line and line[:8].isalnum()]
    decoded = b"".join(bytes.fromhex(line[10:].partition(b"|")[0].decode()) for line in lines)
    if decoded != BYTES:
        raise ValueError("DUMP bytes differ from the binary fixture")
    send(b"DUMP ABSENT.BIN\r", b"file not found")
    monitor = b"\r\n-"
    send(b"DDT HELLO.ARM\r", b"ENTRY 00400118 ARM", monitor)
    send(b"D 400100,400103\r", b"00400100: 04 F0 9F E5", monitor)
    send(b"S 400118 AA\r", monitor, monitor)
    send(b"D 400118,400118\r", b"00400118: AA", monitor)
    send(b"S 400100 00\r", b"outside image payload", monitor)
    send(b"D FFFFFFFF,FFFFFFFF\r", b"range outside loaded image", monitor)
    send(b"E THUMB.ARM\r", b"ENTRY 00400118 THUMB", monitor)
    send(b"Q\r", CCP_PROMPT)
    send(b"HELLO DAVID\r", b"Hello, DAVID")
    send(b"COPY A:=C:\r", b"distinct destination")
    send(b"COPY D:=D:\r", b"distinct destination")
    confirmation = b"Type OVERWRITE D: to continue: "
    send(b"COPY D:=C:\r", confirmation, confirmation)
    send(b"N\r", b"cancelled")
    send(b"DIR D:\r", b"DRIVE-D  TXT")
    send(b"TYPE D:NOTE.TXT\r", b"No file")
    send(b"COPY D:=C:\r", confirmation, confirmation)
    send(b"OVERWRITE D:\r", b"disk copied and synced", timeout=120)
    send(b"TYPE D:NOTE.TXT\r", b"Raw disk copy fixture")


def run(work, read_only):
    work.mkdir()
    system = {**seeds("A"), "BYTES.BIN": BYTES}
    for name in PROGRAMS:
        system[name] = (Path("build/dr-apps") / name).read_bytes()
    for name in ("HELLO.ARM", "THUMB.ARM"):
        system[name] = (Path("build/apps") / name).read_bytes()
    images = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    for drive, files in (("A", system), ("C", {**seeds("C"), "NOTE.TXT": b"Raw disk copy fixture\r\n"})):
        name = DRIVES[drive]
        images[name] = work / name
        images[name].write_bytes(image_bytes(files))
    card = work / "card.img"
    make_card(card, images)

    def protected(proc, selector, transcript):
        ask(proc, selector, transcript, b"STAT D:\r", b"D: RO")
        ask(proc, selector, transcript, b"COPY D:=C:\r", b"destination drive is read-only")

    if read_only:
        mtools("mattrib", "-i", card, "+r", "::/DISKS/DEV.DSK")
    label = "read-only" if read_only else "success"
    regression("ccp", card=card, log=Path(f"build/dr-extra-{label}-uart.log"),
               dialogue=protected if read_only else dialogue)
    for drive in "ACD":
        name = DRIVES[drive]
        restored = work / f"{drive}.dsk"
        mtools("mcopy", "-i", card, f"::/DISKS/{name}", restored)
        expected = images[DRIVES["C"]] if drive == "D" and not read_only else images[name]
        if restored.read_bytes() != expected.read_bytes():
            raise ValueError(f"unexpected disk records on {drive}:")
        if drive == "D" and not read_only and "NOTE.TXT" not in independent_names(restored):
            raise ValueError("cpmtools could not find the copied note")
    print(f"PASS STAT/DUMP/COPY/DDT-ARM suite: {label}")


def main():
    validate(BOOT)
    with tempfile.TemporaryDirectory(dir="build") as temporary:
        run(Path(temporary) / "success", False)
        run(Path(temporary) / "protected", True)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
