# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise FEAT-01 through native CP/M BIOS calls and the Pi USB adapter."""
from pathlib import Path
import selectors
import subprocess
import tempfile
import time

from disks import DRIVES, INI, OUTPUT, image_bytes, seeds
from project import BOOT, validate
from qemu import CCP_PROMPT, qemu_command, regression, verify_boot
from qemu_extra_utilities import ask
from qemu_keyboard import Qmp, read_uart
from qemu_storage import make_card

MODES = ("VT102", "VT52", "VT320", "ADM3A")


def sd_card(work, config):
    system = work / "system.dsk"
    files = seeds("A")
    for name in ("TERM.ARM", "TERMTEST.ARM"):
        files[name] = (Path("build/apps") / name).read_bytes()
    system.write_bytes(image_bytes(files))
    ini = work / "CPM.INI"
    ini.write_text(config, encoding="ascii")
    card = work / "card.img"
    images = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    images[DRIVES["A"]] = system
    make_card(card, images, config=ini)
    return card


def serial(work, mode, size, config, label, *, invalid=False, fallback=False):
    work.mkdir()
    card = sd_card(work, config)
    log = Path(f"build/terminal-{label}-uart.log")

    def dialogue(proc, selector, transcript):
        def send(command, expected):
            return ask(proc, selector, transcript, command.encode() + b"\r", expected, timeout=15)

        send("TERM", f"{mode} {size}".encode())
        if fallback:
            assert b"CONSOLE grid exceeds display; using 80x25" in transcript
        if invalid:
            for diagnostic in (b"invalid terminal", b"invalid columns", b"invalid rows",
                               b"unknown or malformed setting"):
                assert b"CONSOLE " + diagnostic in transcript
        send("TYPE README.TXT", b"This is the drive A disk fixture.")
        send("TERM BADMODE", b"use TERM")
        for requested in MODES:
            send(f"TERM {requested}", f"{requested} {size}".encode())
            reply = send("TERMTEST", b"TERMTEST PASS")
            if requested == "VT320":
                assert reply.count(b"\x9bc") == 1 and b"\x9b?63;14c" not in reply
            elif requested == "VT102":
                assert reply.count(b"\x1b[c") == 1 and b"\x1b[?6c" not in reply
            elif requested == "VT52":
                assert reply.count(b"\x1bZ") == 1 and b"\x1b/K" not in reply
        send("TERM", f"ADM3A {size}".encode())

    regression("ccp", card=card, log=log, dialogue=dialogue)


def screenshot(qmp, path):
    qmp.command("screendump", {"filename": str(path.resolve())})
    data = path.read_bytes()
    magic, dimensions, scale, pixels = data.split(b"\n", 3)
    assert magic == b"P6" and scale == b"255", "unexpected framebuffer dump format"
    width, height = map(int, dimensions.split())
    assert len(pixels) == width * height * 3
    # The probe paints an inverse blank cell at (0,0) and leaves (1,0) black.
    # Circle Font8x16 includes three extra rows for line spacing.
    font_width, font_height = 8, 19
    grid_scale = min(width // (80 * font_width), height // (24 * font_height))
    cw, ch = ((font_width * grid_scale, font_height * grid_scale) if grid_scale else
              (min(font_width, width // 80), min(font_height, height // 24)))
    x = (width - cw * 80) // 2 + cw // 2
    y = (height - ch * 24) // 2 + ch // 2
    a = (y * width + x) * 3
    b = a + cw * 3
    assert min(pixels[a:a + 3]) >= 128 and pixels[b:b + 3] == bytes(3), (
        f"rendered cell mismatch at {width}x{height}: {pixels[a:a + 3]!r}, {pixels[b:b + 3]!r}")


def local(work):
    work.mkdir()
    card = sd_card(work, INI + "\n[console]\nterminal=VT320\nrows=24\n")
    path = work / "serial.log"
    path.touch()
    log = Path("build/terminal-usb-uart.log")
    cmd = [*qemu_command(f"file:{path}"), "-qmp", "stdio", "-device", "usb-kbd,id=keyboard",
           "-drive", f"if=sd,format=raw,file={card}"]
    data = bytearray()
    with path.open("rb", buffering=0) as uart, \
            subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as proc, \
            selectors.DefaultSelector() as selector:
        selector.register(proc.stdout, selectors.EVENT_READ)
        try:
            qmp = Qmp(proc, selector)

            def expect(marker, start):
                read_uart(uart, data, lambda current: marker in current[start:], timeout=15)
                if marker not in data[start:]:
                    raise ValueError(f"USB expected {marker!r}, got {bytes(data[start:])!r}")

            def key(name):
                qmp.key(name, True)
                time.sleep(0.045)
                qmp.key(name, False)
                time.sleep(0.045)

            def command(text, marker):
                start = len(data)
                for ch in text.lower():
                    key("spc" if ch == " " else ch)
                key("ret")
                expect(marker, start)

            expect(CCP_PROMPT, 0)
            verify_boot(data)
            for mode in MODES:
                command(f"TERM {mode}", f"{mode} 80x24".encode())
                expect(CCP_PROMPT, len(data) - 5)
                start = len(data)
                command("TERMTEST LOCAL", b"LOCAL KEYS")
                key("up")
                if mode != "ADM3A":
                    expect(b"LOCAL KEYPAD", start)
                    key("kp_1")
                expect(b"TERMTEST PASS", start)
                expect(CCP_PROMPT, start)
                assert all(reply not in data[start:] for reply in
                           (b"\x1b/K", b"\x1b[?6c", b"\x9b?63;14c")), "local reply leaked to UART"
            command("TERM VT320", b"VT320 80x24")
            command("TERMTEST SCREEN", b"SCREEN READY")
            screenshot(qmp, Path("build/terminal-demo.ppm"))
            start = len(data)
            key("ret")
            expect(CCP_PROMPT, start)
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=2)
            except subprocess.TimeoutExpired:
                proc.kill()
            log.write_bytes(data)


def main():
    validate(BOOT)
    with tempfile.TemporaryDirectory(dir="build") as tmp:
        work = Path(tmp)
        serial(work / "default", "VT102", "80x25", INI, "default")
        serial(work / "24", "VT320", "80x24", INI + "\n[console]\nterminal=VT320\nrows=24\n", "24")
        serial(work / "25", "VT320", "80x25", INI + "\n[console]\nterminal=VT320\nrows=25\n", "25")
        config = INI + "\n[console]\nterminal=ADM-3A\ncolumns=100\nrows=30\n"
        serial(work / "wide", "ADM3A", "100x30", config, "wide")
        config = INI + "\n[console]\nterminal=bad\ncolumns=999\nrows=bad\nunknown=x\n"
        serial(work / "invalid", "VT102", "80x25", config, "invalid", invalid=True)
        config = INI + "\n[console]\nterminal=VT52\ncolumns=132\nrows=40\n"
        serial(work / "fallback", "VT52", "80x25", config, "fallback", fallback=True)
        local(work / "usb")
    print("PASS QEMU terminal model, HDMI framebuffer, USB keys and UART reply ownership")


if __name__ == "__main__":
    main()
