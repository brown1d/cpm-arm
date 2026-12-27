# SPDX-License-Identifier: GPL-3.0-or-later
"""Run native transients through the production CCP on a disposable card."""

import struct
import subprocess
import tempfile
from pathlib import Path

from disks import DRIVES, OUTPUT, image_bytes, seeds
from project import BOOT, validate
from qemu import BOOT_END, CCP_PROMPT, regression
from qemu_ccp import card_digest, command
from qemu_storage import make_card

APPS = Path("build/apps")
LOG = Path("build/native-uart.log")


def replace_word(image, offset, value):
    return image[:offset] + struct.pack("<I", value) + image[offset + 4:]


def fixture():
    hello = (APPS / "HELLO.ARM").read_bytes()
    return {
        **seeds("A"),
        "HELLO.ARM": hello,
        "THUMB.ARM": (APPS / "THUMB.ARM").read_bytes(),
        "BIOSTEST.ARM": (APPS / "BIOSTEST.ARM").read_bytes(),
        "ABITEST.ARM": (APPS / "ABITEST.ARM").read_bytes(),
        "PROBE.DAT": b"!" + bytes(126) + b"Z",
        "BADHEAD.ARM": replace_word(hello, 16, 0),
        "BADARCH.ARM": replace_word(hello, 4, 0),
        "BADADDR.ARM": replace_word(hello, 8, 0x00400200),
        "OVERSIZE.ARM": replace_word(hello, 20, 0x01000000),
        "BADENTRY.ARM": replace_word(hello, 12, 0x0040011a),
        "WRAP.ARM": replace_word(hello, 12, 0xffffffff),
        "NOCODE.ARM": replace_word(hello, 12, 0x00400104),
        "SHORT.ARM": replace_word(hello, 20, 129),
        "EXTRA.ARM": hello + bytes(128),
        "COMONLY.COM": hello,
    }


def dialogue(proc, selector, transcript):
    def expect(text, output):
        result = command(proc, selector, transcript, text + b"\r", CCP_PROMPT)
        if result.partition(b"\r\r\n")[2] != output + CCP_PROMPT:
            raise ValueError(f"{text!r}: expected {output!r}, got {result!r}")

    expect(b"HELLO DAVID", b"Hello, DAVID\r\n")
    expect(b"HELLO DAVID", b"Hello, DAVID\r\n")
    expect(b"THUMB DAVID", b"Hello, DAVID\r\n")
    expect(b"BIOSTEST", b"B")
    expect(b"ABITEST PROBE.DAT SECOND.DAT", b"ABI OK\r\n")
    for text, error in (
        (b"BADHEAD", b"Insufficient memory or bad file header"),
        (b"BADARCH", b"Wrong architecture"),
        (b"BADADDR", b"Wrong region"),
        (b"OVERSIZE", b"ARM image exceeds TPA"),
        (b"BADENTRY", b"Invalid ARM entry point"),
        (b"WRAP", b"Invalid ARM entry point"),
        (b"NOCODE", b"Invalid ARM entry point"),
        (b"SHORT", b"Read error on program load"),
        (b"EXTRA", b"Insufficient memory or bad file header"),
        (b"COMONLY", b"Wrong architecture for Z80 COM"),
        (b"COMONLY.COM", b"Wrong architecture for Z80 COM"),
    ):
        expect(text, error)
    expect(b"HELLO.ARM DAVID", b"Hello, DAVID\r\n")
    if transcript.count(BOOT_END) != 1:
        raise ValueError("warm boot reset the board")


def main():
    validate(BOOT)
    files = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    with tempfile.TemporaryDirectory(dir="build") as directory:
        temp = Path(directory)
        system = temp / "system.dsk"
        system.write_bytes(image_bytes(fixture()))
        card = temp / "native.img"
        make_card(card, {**files, DRIVES["A"]: system}, read_only=True)
        before = card_digest(card)
        regression("ccp", card=card, log=LOG, dialogue=dialogue)
        if card_digest(card) != before:
            raise ValueError("native tests changed the scratch card")
    print("PASS native ARM and Thumb, base-page ABI, BIOS and executable rejection")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
