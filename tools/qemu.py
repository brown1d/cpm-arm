# SPDX-License-Identifier: GPL-3.0-or-later
import argparse
import re
import selectors
import subprocess
import time
from pathlib import Path

from project import BOOT, IMAGE, build_id, validate


BOOT_END = b"READY\n\r"
ECHO_BANNER = b"Echo console\r\n"
CCP_BANNER = b"CP/M-ARM\r\n"
CCP_PROMPT = b"\r\nA>"
CONSOLE_INPUT = b"\x7fabx\x7fc\r\nrr\x03z\n"
CONSOLE_OUTPUT = b"abx\b \bc\r\nrr^C\r\nz\r\n"


def qemu_command(serial, kernel=BOOT / IMAGE):
    cmd = ["qemu-system-aarch64", "-M", "raspi3b", "-display", "none", "-monitor", "none",
           "-serial", serial, "-device",
           "loader,file=build/entry.bin,addr=0x4000000,cpu-num=0,force-raw=on",
           "-device", f"loader,file={kernel},addr=0x8000,force-raw=on"]
    for cpu in range(1, 4):
        cmd += ["-device", f"loader,addr=0x4000000,cpu-num={cpu}"]
    return cmd


def read_until(proc, selector, data, done, timeout=10):
    deadline = time.monotonic() + timeout
    while not done(data) and len(data) < 16384 and time.monotonic() < deadline:
        if selector.select(0.1):
            block = proc.stdout.read(1024)
            if not block:
                break
            data.extend(block)


def verify_boot(data, identifier=None):
    end = data.find(BOOT_END)
    if end < 0:
        raise ValueError("missing READY")
    end += len(BOOT_END)
    text = data[:end].decode("ascii").replace("\r", "")
    if not re.fullmatch(r"CP/M-ARM build=" + re.escape(identifier or build_id()) +
                        r" AArch32\nlogger: Circle 51\.1\.1 started on Raspberry Pi 3 Model B 1GB\n"
                        r"Board=Raspberry Pi 3 Model B RAM=1024 MiB ARM=[1-9][0-9]* MiB\nREADY\n", text):
        raise ValueError("unexpected boot transcript")
    print(text, end="")
    print("PASS raspi3b UART")
    return end


def regression(mode, *, card=None, expected_storage=None, log=None, dialogue=None,
               kernel=BOOT / IMAGE, identifier=None, devices=(), descriptors=()):
    if log is None:
        log = Path("build/uart.log" if mode == "boot" else "build/console-uart.log")
    cmd = qemu_command("stdio", kernel) + list(devices)
    if card is not None:
        cmd += ["-drive", f"if=sd,format=raw,file={card}"]
    data = bytearray()
    with subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          bufsize=0, pass_fds=descriptors) as proc, selectors.DefaultSelector() as selector:
        selector.register(proc.stdout, selectors.EVENT_READ)
        try:
            read_until(proc, selector, data, lambda data: BOOT_END in data or b"FAIL" in data)
            end = verify_boot(data, identifier)
            if mode in ("console", "ccp"):
                marker = ECHO_BANNER if mode == "console" else CCP_BANNER
                read_until(proc, selector, data, lambda data: marker in data[end:])
                banner = data.find(marker, end)
                if banner < 0:
                    raise ValueError(f"unexpected console banner {bytes(data[end:])!r}")
                if expected_storage is not None:
                    actual = data[end:banner].decode("ascii").replace("\r", "").splitlines()
                    if actual != expected_storage:
                        raise ValueError(f"unexpected storage diagnostic {actual!r}, expected {expected_storage!r}")
                end = banner + len(marker)
                if mode == "console":
                    proc.stdin.write(CONSOLE_INPUT)
                    read_until(proc, selector, data, lambda data: len(data) >= end + len(CONSOLE_OUTPUT))
                    if data[end:] != CONSOLE_OUTPUT:
                        raise ValueError(f"unexpected echo {bytes(data[end:])!r}")
                    print("PASS raspi3b serial fallback")
                else:
                    read_until(proc, selector, data, lambda data: data.endswith(CCP_PROMPT))
                    if not data.endswith(CCP_PROMPT):
                        raise ValueError(f"CCP never reached A>: {bytes(data[end:])!r}")
                    if dialogue is not None:
                        dialogue(proc, selector, data)
        except (OSError, ValueError) as error:
            raise SystemExit(f"FAIL {error}, see {log}") from None
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=2)
            except subprocess.TimeoutExpired:
                proc.kill()
            log.write_bytes(data)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("mode", nargs="?", default="boot", choices=("boot", "console", "interactive"))
    args = parser.parse_args()
    validate(BOOT)
    if args.mode == "interactive":
        return subprocess.call(qemu_command("mon:stdio"))
    regression(args.mode)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
