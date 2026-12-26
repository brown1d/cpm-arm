# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify and prepare the pinned TinyCC source for the compile-only port."""
import hashlib
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile

ARCHIVE = Path("vendor/tinycc-0.9.27.tgz")
SHA256 = "439760025dcb2df0281566bb2b98fead52cb6bafa697f2147d94d2222ef71363"
PATCH = Path("vendor/tinycc-cpm.patch").resolve()
OUTPUT = Path("build/tinycc-src")
STAMP = OUTPUT / "stamp"


def prepare():
    if hashlib.sha256(ARCHIVE.read_bytes()).hexdigest() != SHA256:
        raise ValueError("TinyCC archive checksum mismatch")
    with tempfile.TemporaryDirectory(dir="build") as temp:
        with tarfile.open(ARCHIVE) as tar:
            tar.extractall(temp, filter="data")
        source = Path(temp) / "tinycc-release_0_9_27"
        subprocess.run(["patch", "-s", "-F", "0", "-p1", "-i", PATCH], cwd=source, check=True)
        if OUTPUT.exists():
            shutil.rmtree(OUTPUT)
        source.rename(OUTPUT)
    STAMP.write_text(SHA256 + "\n")


if __name__ == "__main__":
    prepare()
