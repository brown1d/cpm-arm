# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the normal Pi kernel against disposable FAT32 cards in QEMU."""

import hashlib
import shutil
import subprocess
import tempfile
from pathlib import Path

from disks import DRIVES, GAMES_IMAGE, GAMES_INI, OUTPUT, RECORD_BYTES, RECORDS_PER_TRACK, TRACKS
from project import BOOT, validate
from qemu import regression


def mtools(tool, *args):
    subprocess.run([tool, *args], check=True)


def sample(path):
    """Read the host image at the same four record positions as the Pi."""
    positions = (0, RECORDS_PER_TRACK - 1, RECORDS_PER_TRACK, TRACKS * RECORDS_PER_TRACK - 1)
    digest = 2166136261
    with path.open("rb") as image:
        for index in positions:
            image.seek(index * RECORD_BYTES)
            record = image.read(RECORD_BYTES)
            if len(record) != RECORD_BYTES:
                raise ValueError(f"short sample from {path}")
            for byte in record:
                digest = ((digest ^ byte) * 16777619) & 0xffffffff
    return f"{digest:08x}"


def make_card(destination, images, read_only=False, *, config=OUTPUT / "CPM.INI"):
    # QEMU raspi3b requires a power-of-two SD size. One-sector clusters keep
    # this small card above FAT32's minimum cluster count.
    with destination.open("xb") as card:
        card.truncate(64 * 1024 * 1024)
    mtools("mformat", "-i", destination, "-F", "-c", "1", "::")
    mtools("mmd", "-i", destination, "::/DISKS")
    mtools("mcopy", "-i", destination, config, "::/")
    for name, source in images.items():
        mtools("mcopy", "-i", destination, source, f"::/DISKS/{name}")
    if read_only:
        mtools("mattrib", "-i", destination, "+r", "::/DISKS/SYSTEM.DSK")

def check_card(name, card, lines):
    with card.open("rb") as contents:
        before = hashlib.file_digest(contents, "sha256").digest()
    log = Path("build") / f"storage-{name}-uart.log"
    mode = "ccp" if "sample=" in lines[0] else "console"
    regression(mode, card=card, expected_storage=lines, log=log)
    with card.open("rb") as contents:
        if hashlib.file_digest(contents, "sha256").digest() != before:
            raise ValueError(f"startup modified the {name} SD image")
    print(f"PASS raspi3b storage {name}")


def main():
    validate(BOOT)
    for tool in ("mformat", "mmd", "mcopy", "mattrib"):
        if shutil.which(tool) is None:
            raise ValueError(f"{tool} is required for qemu-storage. Install GNU mtools and retry.")
    images = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    expected = {drive: sample(images[name]) for drive, name in DRIVES.items()}

    with tempfile.TemporaryDirectory(dir="build") as tmp:
        work = Path(tmp)
        truncated = work / "short.dsk"
        truncated.write_bytes(b"short disk")
        cases = (
            ("full", images, False, [
                f"DISK {drive}: read/write sample={fingerprint}" for drive, fingerprint in expected.items()
            ] + ["DISK E: missing"]),
            ("partial", {DRIVES["A"]: images[DRIVES["A"]], DRIVES["B"]: truncated}, True, [
                f"DISK A: read-only sample={expected['A']}", "DISK B: wrong image size",
                "DISK C: missing", "DISK D: missing", "DISK E: missing"
            ]),
            ("missing-a", {DRIVES["B"]: images[DRIVES["B"]]}, False, [
                "DISK A: missing (image)"
            ]),
        )
        for name, files, read_only, lines in cases:
            card = work / f"{name}.img"
            make_card(card, files, read_only)
            check_card(name, card, lines)
        rejected = work / "fat16.img"
        with rejected.open("xb") as card:
            card.truncate(64 * 1024 * 1024)
        mtools("mformat", "-i", rejected, "-c", "4", "::")
        check_card("fat16", rejected, ["DISK A: unavailable (expected FAT32)"])
        from qemu_ccp import command, independent_names
        from disks import image_bytes
        from qemu import CCP_PROMPT

        config = work / "CPM.INI"
        config.write_text(GAMES_INI, encoding="ascii")
        games = work / "games.dsk"
        marker = b"CP/M-ARM drive E marker\r\n"
        games.write_bytes(image_bytes({"MARKER.TXT": marker}))
        mounted = [f"DISK {drive}: read/write sample={fingerprint}"
                   for drive, fingerprint in expected.items()]
        for case, fixture in (("mapped-missing", None), ("truncated", truncated),
                              ("read-only", games), ("writable", games)):
            card = work / f"e-{case}.img"
            files = {**images, GAMES_IMAGE: fixture} if fixture is not None else images
            make_card(card, files, config=config)
            status = {"mapped-missing": "missing", "truncated": "wrong image size",
                      "read-only": f"read-only sample={sample(games)}",
                      "writable": f"read/write sample={sample(games)}"}[case]
            if case == "read-only":
                mtools("mattrib", "-i", card, "+r", f"::/DISKS/{GAMES_IMAGE}")
            if case in ("mapped-missing", "truncated"):
                check_card("e-" + case, card, [*mounted, "DISK E: " + status])
                continue

            def dialogue(proc, selector, transcript):
                def send(text, prompt=b"\r\nE>"):
                    return command(proc, selector, transcript, text + b"\r", prompt)

                send(b"E:")
                if marker not in send(b"TYPE MARKER.TXT"):
                    raise ValueError("E: did not read its own marker")
                if case == "writable":
                    send(b"REN NEW.TXT=MARKER.TXT")
                    if marker not in send(b"TYPE NEW.TXT"):
                        raise ValueError("E: did not read the renamed file")
                send(b"A:", CCP_PROMPT)

            regression("ccp", card=card, expected_storage=[*mounted, "DISK E: " + status],
                       dialogue=dialogue, log=Path(f"build/storage-e-{case}-uart.log"))
            for name, original in files.items():
                readback = work / f"{case}-{name}"
                mtools("mcopy", "-i", card, f"::/DISKS/{name}", readback)
                if case == "writable" and name == GAMES_IMAGE:
                    if independent_names(readback) != ["NEW.TXT"]:
                        raise ValueError("rename on E: did not persist")
                elif readback.read_bytes() != original.read_bytes():
                    raise ValueError(f"E: test changed {name}")
            print(f"PASS raspi3b storage e-{case}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
