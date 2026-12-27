# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the native CCP with independent cpmtools observations."""

import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from disks import DRIVES, OUTPUT, generate_dr, image_bytes, seeds
from project import BOOT, validate
from qemu import qemu_command, read_until, regression
from qemu_storage import make_card


def cpmtools(tool, args):
    return subprocess.check_output([tool, "-f", "cpm-arm", *args], cwd=OUTPUT)


def independent_names(image):
    lines = cpmtools("cpmls", [image.resolve()]).decode("ascii").splitlines()
    return sorted(line.upper() for line in lines if line and line != "0:")


def independent_readme(image, destination):
    cpmtools("cpmcp", [image.resolve(), "0:README.TXT", destination.resolve()])
    contents = destination.read_bytes()
    return contents.partition(b"\x1a")[0]


def command(proc, selector, transcript, data, prompt, timeout=10):
    start = len(transcript)
    proc.stdin.write(data)
    read_until(proc, selector, transcript,
               lambda seen: len(seen) > start and seen.endswith(prompt), timeout=timeout)
    result = bytes(transcript[start:])
    if not result.endswith(prompt):
        raise ValueError(f"{data!r} did not reach {prompt!r}: {result!r}")
    return result


def listing(result):
    names = []
    # CCP presents padded 8.3 fields after a drive label and between colons.
    for line in result.decode("ascii").splitlines():
        if not re.match(r"^[A-E]: ", line):
            continue
        for field in line.split(":")[1:]:
            field = field.lstrip()
            basename = field[:8].strip()
            extension = field[8:].strip()
            if basename:
                names.append(f"{basename}.{extension}" if extension else basename)
    return sorted(names)


def run_commands(proc, selector, data, names_a, names_b, readme):
    def send(text, prompt=b"\r\nA>"):
        return command(proc, selector, data, text, prompt)

    result = send(b"DIR\r")
    if listing(result) != names_a:
        raise ValueError(f"DIR A differs from cpmls {names_a}: {result!r}")
    result = send(b"TYPE README.TXT\r")
    if result.partition(b"\r\r\n")[2] != readme + b"\r\nA>":
        raise ValueError(f"TYPE differs from cpmcp: {result!r}")
    send(b"B:\r", b"\r\nB>")
    result = send(b"DIR\r", b"\r\nB>")
    if listing(result) != names_b:
        raise ValueError(f"DIR B differs from cpmls {names_b}: {result!r}")
    send(b"A:\r")
    result = send(b"TYPE ABSENT.TXT\r")
    if b"No file" not in result:
        raise ValueError(f"missing-file diagnostic: {result!r}")
    result = send(b"XYZZY\r")
    if b"XYZZY?" not in result:
        raise ValueError(f"unknown-command diagnostic: {result!r}")
    result = send(b"\x03")
    if b"^C" not in result or data.count(b"READY\n\r") != 1:
        raise ValueError(f"Ctrl-C did not warm boot to A>: {result!r}")
    result = send(b"DIR\r")
    if listing(result) != names_a:
        raise ValueError(f"DIR after warm boot differs from cpmls: {result!r}")
    send(b"USER 1\r", b"\r\n1A>")
    result = send(b"DIR\r", b"\r\n1A>")
    if b"No file" not in result or listing(result):
        raise ValueError(f"DIR in empty user area 1: {result!r}")
    send(b"USER 0\r")


def card_digest(path):
    with path.open("rb") as card:
        return hashlib.file_digest(card, "sha256").digest()


def main(mode, private_games=None):
    validate(BOOT)
    tools = ["mformat", "mmd", "mcopy"]
    if mode == "ccp":
        tools += ["cpmls", "cpmcp"]
    for tool in tools:
        if shutil.which(tool) is None:
            raise ValueError(f"Missing {tool}. Install mtools and cpmtools for the QEMU CCP check.")

    fixtures = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    if mode in ("interactive-games", "interactive", "dr-interactive") and os.environ.get("CPM_MICROEMACS") == "1":
        from basic import basic_files
        from microemacs import applications_disk, editor_files
        fixtures[DRIVES["B"]] = applications_disk(files={**editor_files(), **basic_files()})
    with tempfile.TemporaryDirectory(dir="build") as tmp:
        work = Path(tmp)
        card = work / "card.img"
        if mode == "interactive-games":
            from disks import GAMES_IMAGE, GAMES_TERMINAL_INI, IMAGE_BYTES
            from games import games_disk
            config = work / "CPM.INI"
            config.write_text(GAMES_TERMINAL_INI, encoding="ascii")
            games = Path(private_games) if private_games else games_disk()
            if games.stat().st_size != IMAGE_BYTES:
                raise ValueError("use an 8 MiB CP/M-ARM Games disk")
            make_card(card, {**fixtures, DRIVES["A"]: generate_dr(), GAMES_IMAGE: games},
                      config=config)
            return subprocess.call(qemu_command("mon:stdio") +
                                   ["-drive", f"if=sd,format=raw,file={card}"])
        if mode in ("interactive", "dr-interactive"):
            make_card(card, {**fixtures, DRIVES["A"]: generate_dr()})
            return subprocess.call(qemu_command("mon:stdio") +
                                   ["-drive", f"if=sd,format=raw,file={card}"])

        make_card(card, fixtures)
        changed = work / "changed.dsk"
        files = seeds("A")
        files["README.TXT"] = b"".join(
            f"Changed disk fixture line {index:02d}\r\n".encode("ascii") for index in range(1, 13)
        )
        files["README.TXT"] += b"\x1a" + b"Hidden bytes beyond CP/M text EOF.\r\n" * 5
        files["NEWFILE.TXT"] = b"Changes came from the mounted disk.\r\n"
        changed.write_bytes(image_bytes(files))
        changed_card = work / "changed.img"
        make_card(changed_card, {**fixtures, DRIVES["A"]: changed})

        names_b = independent_names(fixtures[DRIVES["B"]])
        for label, disk, stage in (("original", fixtures[DRIVES["A"]], card),
                                   ("changed", changed, changed_card)):
            names_a = independent_names(disk)
            readme = independent_readme(disk, work / f"{label}-readme.txt")

            def dialogue(proc, selector, transcript):
                run_commands(proc, selector, transcript, names_a, names_b, readme)

            log = Path("build") / f"ccp-{label}-uart.log"
            before = card_digest(stage)
            regression("ccp", card=stage, log=log, dialogue=dialogue)
            if card_digest(stage) != before:
                raise ValueError(f"read-only CCP test changed the {label} scratch card")
            print(f"PASS CCP {label} fixture, cpmtools comparison, user areas, diagnostics and warm boot")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main(*sys.argv[1:]))
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
