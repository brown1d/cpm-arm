# SPDX-License-Identifier: GPL-3.0-or-later
"""Check PIP's AUX devices on a dedicated PL011, with CCP input over USB."""
import selectors
import socket
import subprocess
import tempfile
import time
from pathlib import Path

from disks import DISKDEFS, DRIVES, OUTPUT, TERMINAL_INI, image_bytes, record_data, seeds
from microemacs import read_entry
from project import validate
from qemu import BOOT, qemu_command, regression
from qemu_keyboard import Qmp
from qemu_storage import make_card, mtools
from qemu_utilities import ask

TEXT = b"UART text round trip\r\n"


def console_profile(card):
    def dialogue(proc, selector, transcript):
        ask(proc, selector, transcript, b"PIP C:REJECT.TXT=RDR:\r", b"UART READER/PUNCH is disabled")
        ask(proc, selector, transcript, b"PIP PUN:=WIRE.TXT\r", b"UART READER/PUNCH is disabled")
    regression("ccp", card=card, dialogue=dialogue, log=Path("build/aux-console-uart.log"))


def transfer_profile(card, serial_log):
    port, guest = socket.socketpair()
    with port, guest:
        command = [*qemu_command("chardev:aux"), "-chardev", f"socket,id=aux,fd={guest.fileno()}",
                   "-qmp", "stdio", "-device", "usb-kbd",
                   "-drive", f"if=sd,format=raw,file={card}"]
        with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              bufsize=0, pass_fds=(guest.fileno(),)) as proc, \
                selectors.DefaultSelector() as selector:
            guest.close()
            try:
                selector.register(proc.stdout, selectors.EVENT_READ)
                qmp = Qmp(proc, selector)

                def type_keys(text):
                    special = {":": ("semicolon", True), "=": ("equal", False),
                               " ": ("spc", False), ".": ("dot", False)}
                    for char in text.lower() + "\r":
                        key, shift = special.get(char, ("ret" if char == "\r" else char, False))
                        if shift:
                            qmp.key("shift", True)
                        qmp.key(key, True)
                        time.sleep(.035)
                        qmp.key(key, False)
                        if shift:
                            qmp.key("shift", False)
                        time.sleep(.035)

                def expect_punch(expected):
                    port.settimeout(10)
                    data = bytearray()
                    while len(data) < len(expected):
                        part = port.recv(4096)
                        if not part:
                            raise ValueError("UART closed during PIP punch")
                        data.extend(part)
                    serial_log.extend(data)
                    if data != expected:
                        raise ValueError(f"Unexpected UART bytes: {data!r}, expected {expected!r}")
                    port.settimeout(.3)
                    try:
                        extra = port.recv(4096)
                    except TimeoutError:
                        return
                    serial_log.extend(extra)
                    raise ValueError(f"Unexpected data after PIP punch: {extra!r}")

                time.sleep(2)
                type_keys("PIP PUN:=WIRE.TXT")
                expect_punch(TEXT)
                type_keys("PIP C:READ.TXT=RDR:")
                port.sendall(TEXT + b"\x1a")
                time.sleep(.5)
                type_keys("PIP AXO:=C:READ.TXT")
                expect_punch(TEXT)
                type_keys("PIP C:AXI.TXT=AXI:")
                port.sendall(b"AXI text\r\n\x1a")
                time.sleep(.5)
                type_keys("PIP AXO:=C:AXI.TXT")
                expect_punch(b"AXI text\r\n")
            finally:
                proc.terminate()
                proc.wait(timeout=5)


def main():
    validate(BOOT)
    serial_log = bytearray()
    try:
        with tempfile.TemporaryDirectory(dir="build") as temp:
            work = Path(temp)
            (work / "diskdefs").write_text(DISKDEFS, encoding="ascii")
            images = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
            system = work / DRIVES["A"]
            system.write_bytes(image_bytes({**seeds("A"), "WIRE.TXT": TEXT,
                                            "PIP.ARM": Path("build/apps/PIP.ARM").read_bytes()}))
            images[DRIVES["A"]] = system
            card = work / "console.img"
            make_card(card, images)
            console_profile(card)
            original = work / "unmodified-user.dsk"
            mtools("mcopy", "-i", card, f"::/DISKS/{DRIVES['C']}", original)
            if original.read_bytes() != images[DRIVES["C"]].read_bytes():
                raise ValueError("Disabled READER changed the destination disk")

            card = work / "transfer.img"
            config = work / "CPM.INI"
            config.write_text(TERMINAL_INI + "uart=transfer\n", encoding="ascii")
            make_card(card, images, config=config)
            transfer_profile(card, serial_log)
            extracted = work / "user.dsk"
            mtools("mcopy", "-i", card, f"::/DISKS/{DRIVES['C']}", extracted)
            for name, expected in (("READ.TXT", TEXT), ("AXI.TXT", b"AXI text\r\n")):
                if read_entry(extracted.resolve(), work, 0, name) != record_data(expected):
                    raise ValueError(f"Independent CP/M record comparison failed: {name}")
    finally:
        Path("build/aux-transfer-wire.bin").write_bytes(serial_log)
    print("PASS UART isolation, CP/M PIP READER/PUNCH aliases and independent CP/M records")


if __name__ == "__main__":
    main()
