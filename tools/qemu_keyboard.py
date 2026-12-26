# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the Pi USB HID keyboard, observing its bytes through UART."""
import json
import selectors
import subprocess
import time
import tempfile
from pathlib import Path

from project import BOOT, validate
from qemu import ECHO_BANNER, qemu_command, verify_boot


class Qmp:
    def __init__(self, proc, selector):
        self.proc = proc
        self.selector = selector
        greeting = self.receive()
        if "QMP" not in greeting:
            raise ValueError(f"invalid QMP greeting: {greeting}")
        self.command("qmp_capabilities")

    def receive(self):
        if not self.selector.select(10):
            raise ValueError("QMP response timed out")
        return json.loads(self.proc.stdout.readline())

    def command(self, name, arguments=None):
        self.proc.stdin.write(json.dumps({"execute": name, "arguments": arguments or {}}).encode() + b"\n")
        while True:
            message = self.receive()
            if "return" in message:
                return message["return"]
            if "error" in message:
                raise ValueError(f"{name}: {message['error']}")

    def key(self, name, down):
        self.command("input-send-event", {"events": [
            {"type": "key", "data": {"key": {"type": "qcode", "data": name}, "down": down}}
        ]})


def read_uart(uart, transcript, condition, timeout=10):
    deadline = time.monotonic() + timeout
    while not condition(transcript) and time.monotonic() < deadline:
        chunk = uart.read(1024)
        if chunk:
            transcript.extend(chunk)
            if len(transcript) > 16384:
                raise ValueError("unexpected continuous serial output")
        else:
            time.sleep(0.01)


def keyboard_dialogue(uart, qmp, transcript):
    def expect(expected):
        start = len(transcript)
        read_uart(uart, transcript, lambda data: len(data) >= start + len(expected))
        actual = bytes(transcript[start:])
        if actual != expected:
            raise ValueError(f"expected keyboard bytes {expected!r}, got {actual!r}")

    def quiet():
        start = len(transcript)
        read_uart(uart, transcript, lambda data: len(data) != start, timeout=0.55)
        if len(transcript) != start:
            raise ValueError(f"unexpected keyboard bytes after release: {bytes(transcript[start:])!r}")

    def tap(key, expected):
        qmp.key(key, True)
        expect(expected)
        qmp.key(key, False)

    def hold(key, unit):
        qmp.key(key, True)
        start = len(transcript)
        count = len(unit) * 3
        read_uart(uart, transcript, lambda data: len(data) >= start + count, timeout=3)
        result = bytes(transcript[start:])
        if len(result) < count or result != unit * (len(result) // len(unit)):
            raise ValueError(f"expected repeated {unit!r} while held, got {result!r}")
        qmp.key(key, False)
        quiet()

    tap("ret", b"\r\n")
    quiet()
    for _ in range(5):
        tap("ret", b"\r\n")
        time.sleep(0.03)
    quiet()
    hold("ret", b"\r\n")
    hold("a", b"a")
    tap("backspace", b"\b \b")
    quiet()

    qmp.key("ret", True)
    expect(b"\r\n")
    qmp.command("device_del", {"id": "keyboard"})
    quiet()
    qmp.command("device_add", {"driver": "usb-kbd", "id": "replacement"})
    # Give the Pi USB host time to enumerate and register the new device.
    read_uart(uart, transcript, lambda _: False, timeout=1)
    tap("ret", b"\r\n")
    quiet()


def main():
    validate(BOOT)
    transcript = bytearray()
    log = Path("build/keyboard-uart.log")
    with tempfile.TemporaryDirectory(dir="build") as temp:
        path = Path(temp) / "serial.log"
        path.touch()
        cmd = [*qemu_command(f"file:{path}"), "-qmp", "stdio", "-device", "usb-kbd,id=keyboard"]
        with path.open("rb", buffering=0) as uart, \
                subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                 bufsize=0) as proc, selectors.DefaultSelector() as selector:
            selector.register(proc.stdout, selectors.EVENT_READ)
            try:
                qmp = Qmp(proc, selector)
                read_uart(uart, transcript, lambda data: ECHO_BANNER in data)
                verify_boot(transcript)
                if not transcript.endswith(ECHO_BANNER):
                    raise ValueError("missing echo console")
                keyboard_dialogue(uart, qmp, transcript)
            except (OSError, ValueError) as error:
                raise SystemExit(f"FAIL {error}, see {log}") from None
            finally:
                proc.terminate()
                try:
                    proc.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    proc.kill()
                log.write_bytes(transcript)
    print("PASS raspi3b USB ENTER taps, hold/release, printable repeat and reconnect")


if __name__ == "__main__":
    main()
