# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare the QEMU COM fixtures with Digital Research CP/M 2.2 under CPMemu."""

import os
import pty
import select
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from qemu_z80 import SOURCE, hello, host_files


def check(reference, work, transcript):
    for name in ("cpmemu", "cpmdisk", "system.bin", "system/shutdown.com"):
        target = work / Path(name).name
        shutil.copy2(reference / name, target)

    def disk(*args):
        subprocess.run(["./cpmdisk", *args], cwd=work, check=True)

    for name in ("cpmdisk.bin", "cpmdisk2.bin"):
        disk("init", "-f", name)
    for name, contents in (("GHELLO.COM", hello()), ("FILES.COM", host_files()),
                           ("SOURCE.DAT", SOURCE)):
        (work / name).write_bytes(contents)
    disk("write", "GHELLO.COM", "shutdown.com")
    disk("write", "-u", "1", "FILES.COM", "SOURCE.DAT")

    master, slave = pty.openpty()
    try:
        with subprocess.Popen(["./cpmemu"], stdin=slave, stdout=slave, stderr=slave,
                              cwd=work) as process:
            def wait(prompt, start, timeout=15):
                deadline = time.monotonic() + timeout
                while not transcript[start:].endswith(prompt):
                    remaining = deadline - time.monotonic()
                    if remaining <= 0 or not select.select([master], [], [], remaining)[0]:
                        raise ValueError(f"Missing {prompt!r}: {transcript[start:]!r}")
                    transcript.extend(os.read(master, 8192))
                return transcript[start:]

            def command(text, result=b"", prompt=b"A>"):
                start = len(transcript)
                os.write(master, text + b"\r")
                output = wait(prompt, start)
                if result not in output or b"Z80 PROBE FAILED" in output:
                    raise ValueError(f"{text!r}: {output!r}")

            try:
                wait(b"A>", 0)
                command(b"GHELLO C:FILE.TXT IN", b"Z80 ABI OK")
                command(b"USER 1")
                command(b"FILES", b"Z80 SHARED FILES OK")
                command(b"USER 0")
                command(b"SHUTDOWN", b"Saving RAM disk",
                        prompt=b"CP/M emulator will shutdown now.\r\r\n")
                process.wait(timeout=5)
            finally:
                if process.poll() is None:
                    process.kill()
    finally:
        os.close(slave)
        os.close(master)

    disk("read", "-f", "cpmdisk2.bin", "-u", "1", "COPY.DAT")
    if (work / "COPY.DAT").read_bytes() != SOURCE:
        raise ValueError("CP/M 2.2 copy differs from the expected record bytes")


def main(reference):
    transcript = bytearray()
    log = Path("build/z80-cpmemu-reference.log")
    log.parent.mkdir(exist_ok=True)
    try:
        with tempfile.TemporaryDirectory() as directory:
            check(reference, Path(directory), transcript)
    finally:
        log.write_bytes(transcript)
    print("PASS CP/M 2.2 reference entry, console, cross-drive copy and random read")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: python3 tools/z80_reference.py /path/to/built/cpmemu")
    main(Path(sys.argv[1]).resolve())
