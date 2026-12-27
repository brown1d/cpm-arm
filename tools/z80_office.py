# SPDX-License-Identifier: GPL-3.0-or-later
"""Stage a private B: disk and test CP/M-80 WordStar and SuperCalc2 on QEMU."""

import argparse
import shutil
import subprocess
import tempfile
import time
from pathlib import Path
from zipfile import ZipFile

from disks import DISKDEFS, DRIVES, GAMES_IMAGE, publish
from project import IMAGE, digest, require
from qemu import regression
from qemu_storage import make_card, mtools
from release import release_path, verify_release

SIMH = """diskdef office-simh
  seclen 128
  tracks 254
  sectrk 32
  blocksize 2048
  maxdir 256
  skew 17
  boottrk 6
  os 2.2
end
"""
ARCHIVES = ("ws33", "supercalc")
NOTE = b"FEAT-05 WORDSTAR QEMU"
WORDSTAR = b"MicroPro WordStar  Release 3.30"
SUPERCALC = b'for HELP or "return" to start.'
FORMULA_RESULT = b"        2        3        5"
PROMPT = b"\r\nB>"


def cpmt(tool, fmt, *args, work):
    return subprocess.check_output([tool, "-f", fmt, *args], cwd=work)


def stage(root, work, sources):
    """Import user 0 files while preserving all entries on the original B:."""
    (work / "diskdefs").write_text(DISKDEFS + "\n" + SIMH, encoding="ascii")
    base = root / "SD" / "DISKS" / DRIVES["B"]
    target = work / base.name
    shutil.copyfile(base, target)
    listing = cpmt("cpmls", "cpm-arm", target, work=work).decode().splitlines()
    existing = {line.upper() for line in listing if line and not line.endswith(":")}
    for name, source in zip(ARCHIVES, sources, strict=True):
        print(f"{source.name} SHA-256 {digest(source)}", flush=True)
        raw = work / f"{name}.raw"
        with ZipFile(source) as archive:
            record = archive.getinfo(f"{name}.dsk")
            require(record.file_size == 254 * 32 * 137, f"unexpected SIMH image size for {name}")
            sectors = archive.read(record)
        raw.write_bytes(b"".join(sectors[i + 3:i + 131] for i in range(0, len(sectors), 137)))
        extracted = work / name
        extracted.mkdir()
        cpmt("cpmcp", "office-simh", raw, "0:*", extracted, work=work)
        files = sorted(extracted.iterdir())
        require(files, f"no user 0 files in {name}")
        for file in files:
            filename = file.name.upper()
            require(filename not in existing, f"B: already contains {filename}")
            cpmt("cpmcp", "cpm-arm", target, file, f"0:{filename}", work=work)
            checked = work / "check.dat"
            cpmt("cpmcp", "cpm-arm", target, f"0:{filename}", checked, work=work)
            require(checked.read_bytes() == file.read_bytes(), f"record mismatch for {filename}")
            checked.unlink()
            existing.add(filename)
    require({"WS.COM", "WSOVLY1.OVR", "WSMSGS.OVR", "SC2.COM", "SC2.OVL"} <= existing,
            "missing executable or overlay")
    return target


def step(proc, selector, transcript, keys, expected, timeout=12):
    start = len(transcript)
    proc.stdin.write(keys)
    deadline = time.monotonic() + timeout
    while expected not in transcript[start:] and time.monotonic() < deadline:
        if selector.select(0.1):
            chunk = proc.stdout.read(8192)
            if not chunk:
                break
            transcript.extend(chunk)
    if expected not in transcript[start:]:
        raise ValueError(f"expected {expected!r} after {keys!r}: {transcript[start:][-400:]!r}")


def warm(proc, selector, transcript):
    def send(keys, expected):
        step(proc, selector, transcript, keys, expected)

    send(b"B:\r", PROMPT)
    send(b"WS\r", WORDSTAR)
    send(b"N", b"Name of file to edit?")
    send(b"OFFICE.TXT\r", b"INSERT ON")
    send(NOTE + b"\r", NOTE)
    send(b"\x0bX", PROMPT)
    send(b"TYPE OFFICE.TXT\r", PROMPT)
    require(NOTE in transcript[transcript.rfind(b"TYPE OFFICE.TXT"):], "WordStar saved text missing")
    send(b"SC2\r", SUPERCALC)
    send(b"\r", b"Last Col/Row")
    send(b"2\r", b"Form=2")
    send(b"3\r", b"Form=3")
    send(b"+A1+B1\r", FORMULA_RESULT)
    send(b"/S", b"Enter File Name")
    send(b"OFFICE\r", b"V(alues)")
    send(b"A", b"Saving...")
    send(b"/Q", b"EXIT SuperCalc2?")
    send(b"Y", PROMPT)
    send(b"A:SYNC\r", PROMPT)
    require(b"media synced" in transcript[transcript.rfind(b"A:SYNC"):], "SYNC did not confirm")


def cold(proc, selector, transcript):
    def send(keys, expected):
        step(proc, selector, transcript, keys, expected)

    send(b"B:\r", PROMPT)
    send(b"WS\r", WORDSTAR)
    send(b"N", b"Name of file to edit?")
    send(b"OFFICE.TXT\r", NOTE)
    send(b"\x0bX", PROMPT)
    send(b"SC2\r", SUPERCALC)
    send(b"\r", b"Last Col/Row")
    send(b"/L", b"Enter File Name")
    send(b"OFFICE\r", b"C(onsolidate)")
    send(b"A", FORMULA_RESULT)
    send(b"/Q", b"EXIT SuperCalc2?")
    send(b"Y", PROMPT)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("wordstar", type=Path)
    parser.add_argument("supercalc", type=Path)
    parser.add_argument("--release")
    parser.add_argument("--output", type=Path, default=Path("build-local/z80-office/verified/APPS.DSK"))
    args = parser.parse_args()

    root = release_path(args.release).resolve()
    info = verify_release(root)
    require(info.get("z80"), "select a Z80-enabled SD kit")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    sd = root / "SD"
    with tempfile.TemporaryDirectory(dir=args.output.parent) as directory:
        work = Path(directory).resolve()
        apps = stage(root, work, (args.wordstar, args.supercalc))
        config = work / "CPM.INI"
        config.write_text((sd / "CPM.INI").read_text().replace("columns=80", "columns=132")
                          .replace("rows=25", "rows=24"), encoding="ascii")
        images = {name: sd / "DISKS" / name for name in DRIVES.values()}
        if info.get("games"):
            images[GAMES_IMAGE] = sd / "DISKS" / GAMES_IMAGE
        images[DRIVES["B"]] = apps
        scratch = work / "scratch.img"
        make_card(scratch, images, config=config)
        for dialogue, log in ((warm, "office-uart.log"), (cold, "office-cold-uart.log")):
            regression("ccp", card=scratch, dialogue=dialogue, log=args.output.parent / log,
                       kernel=sd / IMAGE, identifier=info["build_id"])
        saved = work / "saved.dsk"
        mtools("mcopy", "-i", scratch, f"::/DISKS/{DRIVES['B']}", saved)
        note = work / "note.txt"
        sheet = work / "sheet.cal"
        cpmt("cpmcp", "cpm-arm", saved, "0:OFFICE.TXT", note, work=work)
        cpmt("cpmcp", "cpm-arm", saved, "0:OFFICE.CAL", sheet, work=work)
        require(note.read_bytes().partition(b"\x1a")[0] == NOTE + b"\r\n",
                "independent WordStar record comparison failed")
        require(sheet.stat().st_size > 0, "SuperCalc worksheet is empty")
        publish(args.output, apps.read_bytes())
        print(f"PASS WordStar and SuperCalc2 save and cold reopen. Staged {args.output}")
        print(f"Private B: SHA-256 {digest(args.output)}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
