# SPDX-License-Identifier: GPL-3.0-or-later
"""Package the native BASIC interpreter and check its source provenance."""
from hashlib import sha256
from pathlib import Path
import tarfile

from microemacs import applications_disk, cpm_text, verify_editor_disk

ARCHIVE = Path("vendor/gwbasic-1983.tgz")
REVISION = "edf82c2ebf6bfe099c2054e0ae125c3efe5769c4"
SHA256 = "5826552b79ec7da08249af32386f342df850606aa9fd5673e209f2a98a380df7"
LICENSE = Path("apps/basic/BASIC.LIC")
FILES = ("BASIC.ARM", "BASIC.LIC", "BASIC.TXT", "SQUARES.BAS")


def check_source():
    if sha256(ARCHIVE.read_bytes()).hexdigest() != SHA256:
        raise ValueError("wrong Microsoft GW-BASIC source archive")
    with tarfile.open(ARCHIVE) as archive:
        with archive.extractfile(f"GW-BASIC-{REVISION}/LICENSE") as notice:
            if notice.read().replace(b"\r\n", b"\n") != LICENSE.read_bytes():
                raise ValueError("Microsoft BASIC notice differs from upstream")


def basic_files():
    files = {name: cpm_text(Path("apps/basic") / name) for name in FILES[1:]}
    files["BASIC.ARM"] = Path("build/basic/BASIC.ARM").read_bytes()
    return files


def main():
    check_source()
    files = basic_files()
    verify_editor_disk(applications_disk(files=files), files)
    print("PASS BASIC source archive, B: inventory and exact CP/M records")


if __name__ == "__main__":
    main()
