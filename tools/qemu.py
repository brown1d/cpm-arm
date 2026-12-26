# SPDX-License-Identifier: GPL-3.0-or-later
import re, selectors, subprocess, time
from pathlib import Path
from project import BOOT, IMAGE, build_id, validate

validate(BOOT)
expected = build_id()
cmd = ["qemu-system-aarch64", "-M", "raspi3b", "-display", "none", "-monitor", "none",
       "-serial", "stdio", "-device", "loader,file=build/entry.bin,addr=0x4000000,cpu-num=0,force-raw=on",
       "-device", f"loader,file={BOOT/IMAGE},addr=0x8000,force-raw=on"]
for cpu in range(1, 4):
    cmd += ["-device", f"loader,addr=0x4000000,cpu-num={cpu}"]
log = Path("build/uart.log")
data = bytearray()
with subprocess.Popen(cmd, stdout=subprocess.PIPE, bufsize=0) as proc, selectors.DefaultSelector() as sel:
    try:
        sel.register(proc.stdout, selectors.EVENT_READ)
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline and len(data) < 16384:
            if not sel.select(0.1):
                continue
            block = proc.stdout.read(1024)
            if not block:
                break
            data.extend(block)
            if b"READY\n" in data or b"FAIL" in data:
                break
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=2)
        except subprocess.TimeoutExpired:
            proc.kill()
        log.write_bytes(data)
text = data.decode("ascii").replace("\r", "")
print(text, end="")
if not re.fullmatch(r"CP/M-ARM build=" + re.escape(expected) +
                    r" AArch32\nlogger: Circle 51\.1\.1 started on Raspberry Pi 3 Model B 1GB\nBoard=Raspberry Pi 3 Model B RAM=1024 MiB ARM=[1-9][0-9]* MiB\nREADY\n", text):
    raise SystemExit("FAIL QEMU startup, see build/uart.log")
print("PASS raspi3b UART")
