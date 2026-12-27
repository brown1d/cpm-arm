# SPDX-License-Identifier: GPL-3.0-or-later
"""Prepare the pinned MicroEMACS source for native or host builds."""

import argparse
import hashlib
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

from disks import DIRECTORY_OFFSET, DISKDEFS, DRIVES, FORMAT, IMAGE_BYTES
from disks import image_bytes, publish, record_data, seeds

ROOT = Path("build/microemacs")
SOURCE = ROOT / "source-tree"
ARCHIVE = Path("vendor/microemacs-3.6.tar.gz")
REVISION = "59db2c63d1c9b9286a787cd8592698e7df6651b5"
SHA256 = "199199e9791124d5d2ac9b2de53653cc60e64fd21fb90a692ee5228f215d0974"


def prepare():
    if hashlib.sha256(ARCHIVE.read_bytes()).hexdigest() != SHA256:
        raise ValueError("MicroEMACS source archive SHA-256 mismatch")
    ROOT.mkdir(parents=True, exist_ok=True)
    patch = Path("apps/microemacs/upstream.patch").resolve()
    with tempfile.TemporaryDirectory(dir=ROOT) as temp:
        with tarfile.open(ARCHIVE) as archive:
            archive.extractall(temp, filter="data")
        upstream = Path(temp) / f"MicroEMACS-{REVISION}"
        source = upstream / "src"
        subprocess.run(["patch", "-s", "-F", "0", "-p1", "-i", patch], cwd=source, check=True)
        (source / "config.h").write_text("/* Native CP/M build */\n", encoding="ascii")
        shutil.copyfile(upstream / "UNLICENSE", source / "UNLICENSE")
        if SOURCE.exists():
            shutil.rmtree(SOURCE)
        source.rename(SOURCE)
    (ROOT / "source").touch()


def cpm_text(path):
    return path.read_text(encoding="ascii").replace("\n", "\r\n").encode("ascii")


def documentation_files(license_path=None):
    license_path = license_path or SOURCE / "UNLICENSE"
    return {"EMACS.HLP": cpm_text(Path("apps/microemacs/EMACS.HLP")),
            "EMACS.TXT": cpm_text(Path("apps/microemacs/EMACS.TXT")),
            "EMACS.LIC": cpm_text(license_path)}


def editor_files():
    return {"EMACS.ARM": (ROOT / "EMACS.ARM").read_bytes(), **documentation_files()}


def disk_entries(image, work):
    result = set()
    listing = subprocess.check_output(["cpmls", "-f", FORMAT, image], cwd=work, text=True)
    user = 0
    for row in listing.splitlines():
        row = row.strip()
        if row.endswith(":") and row[:-1].isdigit():
            user = int(row[:-1])
        elif row:
            result.add((user, row.upper()))
    return result


def read_entry(image, work, user, name):
    path = work / "extracted"
    subprocess.run(["cpmcp", "-f", FORMAT, image, f"{user}:{name}", path], cwd=work, check=True)
    result = path.read_bytes()
    path.unlink()
    return result


def verify_editor_disk(image, files):
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / "diskdefs").write_text(DISKDEFS, encoding="ascii")
        image = image.resolve()
        if image.stat().st_size != IMAGE_BYTES:
            raise ValueError("wrong CP/M application disk size")
        entries = disk_entries(image, work)
        for name, data in files.items():
            if (0, name) not in entries or read_entry(image, work, 0, name) != record_data(data):
                raise ValueError(f"incorrect application disk records: {name}")


def applications_disk(original=None, replace=False, *, files=None):
    additions = editor_files() if files is None else files
    if original is None:
        data = image_bytes({**seeds("B"), **additions})
    else:
        if original.stat().st_size != IMAGE_BYTES:
            raise ValueError("input B: image is not 8 MiB")
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            (work / "diskdefs").write_text(DISKDEFS, encoding="ascii")
            output = work / "upgrade.dsk"
            shutil.copyfile(original, output)
            entries = disk_entries(output, work)
            for name, content in additions.items():
                address = "0:" + name
                if (0, name) in entries:
                    if read_entry(output, work, 0, name) == record_data(content):
                        continue
                    if not replace:
                        raise ValueError(f"{address} already exists; review and use --replace on a copy")
                    subprocess.run(["cpmrm", "-f", FORMAT, output, address], cwd=work, check=True)
                source = work / name
                source.write_bytes(record_data(content))
                subprocess.run(["cpmcp", "-f", FORMAT, output, source, address], cwd=work, check=True)
            verify_editor_disk(output, additions)
            data = output.read_bytes()
    tag = hashlib.sha256(data).hexdigest()[:12]
    path = Path("build/applications") / f"apps-{tag}" / DRIVES["B"]
    publish(path, data)
    print(f"PASS staged {path}")
    return path


def check():
    verify_editor_disk(applications_disk(), {**seeds("B"), **editor_files()})
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / "diskdefs").write_text(DISKDEFS, encoding="ascii")
        fixture = bytearray(image_bytes({"KEEP.TXT": b"Local user file", "EMACS.TXT": b"Old editor guide"}))
        fixture[DIRECTORY_OFFSET] = 3
        fixture[DIRECTORY_OFFSET + 9] |= 0x80  # CP/M read-only file attribute
        original = work / "original.dsk"
        original.write_bytes(fixture)
        try:
            applications_disk(original)
        except ValueError as error:
            if "0:EMACS.TXT already exists" not in str(error):
                raise
        else:
            raise ValueError("application upgrade accepted a collision without permission")
        upgraded = applications_disk(original, replace=True).resolve()
        first_entry = slice(DIRECTORY_OFFSET, DIRECTORY_OFFSET + 32)
        if (original.read_bytes() != fixture or
                upgraded.read_bytes()[first_entry] != fixture[first_entry] or
                read_entry(upgraded, work, 3, "KEEP.TXT") != record_data(b"Local user file")):
            raise ValueError("application upgrade changed the original or the unrelated user file")
    print("PASS MicroEMACS inventory, records, collision handling and upgrade preservation")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("prepare", "stage", "check"))
    parser.add_argument("image", type=Path, nargs="?")
    parser.add_argument("--replace", action="store_true")
    parser.add_argument("--with-basic", action="store_true")
    args = parser.parse_args()
    try:
        if args.action == "prepare":
            prepare()
        elif args.action == "stage":
            files = editor_files()
            if args.with_basic:
                from basic import basic_files
                files.update(basic_files())
            applications_disk(args.image, args.replace, files=files)
        else:
            check()
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
