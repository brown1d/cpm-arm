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


def serial(work, mode, size, config, label, *, color="WHITE", invalid=False, fallback=False):
    work.mkdir()
    card = sd_card(work, config)
    log = Path(f"build/terminal-{label}-uart.log")

    def dialogue(proc, selector, transcript):
        def send(command, expected):
            return ask(proc, selector, transcript, command.encode() + b"\r", expected, timeout=15)

        settings = send("TERM", f"{mode} {size}".encode())
        assert f"Color {color}\r\n".encode() in settings
        for selected in ("AMBER", "WHITE", "GREEN"):
            reply = send(f"TERM COLOR {selected}", f"\r\n{selected}\r\n".encode())
            assert b"\x1b" not in reply and b"\x9b" not in reply
        send("TERM COLOR PURPLE", b"use TERM COLOR")
        send("TERM COLOR GREEN EXTRA", b"use TERM COLOR")
        send("TERM COLOR", b"\r\nGREEN\r\n")
        if fallback:
            assert b"CONSOLE grid exceeds display; using 80x25" in transcript
        if invalid:
            for diagnostic in (b"invalid terminal", b"invalid columns", b"invalid rows",
                               b"invalid or duplicate color", b"unknown or malformed setting"):
                assert b"CONSOLE " + diagnostic in transcript
        send("TYPE README.TXT", b"This is the drive A disk fixture.")
        send("TERM BADMODE", b"use TERM")
        for requested in MODES:
            send(f"TERM {requested}", f"{requested} {size}".encode())
            send("TERM COLOR", b"\r\nGREEN\r\n")
            reply = send("TERMTEST", b"TERMTEST PASS")
            if requested == "VT320":
                assert reply.count(b"\x9bc") == 1 and b"\x9b?63;14c" not in reply
            elif requested == "VT102":
                assert reply.count(b"\x1b[c") == 1 and b"\x1b[?6c" not in reply
            elif requested == "VT52":
                assert reply.count(b"\x1bZ") == 1 and b"\x1b/K" not in reply
        send("TERM", f"ADM3A {size}".encode())

    regression("ccp", card=card, log=log, dialogue=dialogue)


def screenshot(qmp, path, rows, normal, bold):
    qmp.command("screendump", {"filename": str(path.resolve())})
    data = path.read_bytes()
    magic, dimensions, scale, pixels = data.split(b"\n", 3)
    assert magic == b"P6" and scale == b"255", "unexpected framebuffer dump format"
    width, height = map(int, dimensions.split())
    assert len(pixels) == width * height * 3
    # Circle Font8x16 includes three extra rows for line spacing.
    font_width, font_height = 8, 19
    grid_scale = min(width // (80 * font_width), height // (rows * font_height))
    cw, ch = ((font_width * grid_scale, font_height * grid_scale) if grid_scale else
              (min(font_width, width // 80), min(font_height, height // rows)))
    left, top = (width - cw * 80) // 2, (height - ch * rows) // 2

    def cell(x, y):
        return [pixels[offset:offset + 3] for row in range(top + y * ch, top + (y + 1) * ch)
                for col in range(left + x * cw, left + (x + 1) * cw)
                for offset in [3 * (row * width + col)]]

    black = bytes(3)
    assert pixels[:3] == black, "framebuffer border is not black"
    for col, colors in enumerate(({normal}, {black}, {normal, black}, {bold, black},
                                  {normal, black}, {black})):
        actual = set(cell(col, 0))
        assert actual == colors, f"cell {col} expected {colors!r}, got {actual!r}"
    assert cell(4, 0)[-2 * cw:-cw] == [normal] * cw, "underline is missing"
    assert cell(0, 1)[-cw:] == [normal] * cw, "cursor is missing"
    return [pixel != black for col in range(6) for pixel in cell(col, 0)]

def local(work, rows, *, bgr=False, bootargs=None, label=""):
    work.mkdir()
    card = sd_card(work, INI + f"\n[console]\nterminal=VT320\nrows={rows}\n")
    path = work / "serial.log"
    path.touch()
    suffix = f"-{label}" if label else ""
    log = Path(f"build/terminal-usb{suffix}-uart.log")
    cmd = [*qemu_command(f"file:{path}"), "-qmp", "stdio", "-device", "usb-kbd,id=keyboard",
           "-drive", f"if=sd,format=raw,file={card}"]
    if bgr:
        cmd += ["-global", "bcm2835-fb.pixo=0"]
    if bootargs:
        # QEMU takes the mailbox command line from -append and requires -kernel.
        # The existing loader still sets the CPUs' entry points.
        cmd += ["-kernel", "build/entry.bin", "-append", bootargs]
    data = bytearray()
    with path.open("rb", buffering=0) as uart, \
            subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as proc, \
            selectors.DefaultSelector() as selector:
        selector.register(proc.stdout, selectors.EVENT_READ)
        try:
            qmp = Qmp(proc, selector)
            if bootargs:
                assert qmp.command("qom-get", {"path": "/machine/soc", "property": "command-line"}) == bootargs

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
            for mode in (() if label else MODES):
                command(f"TERM {mode}", f"{mode} 80x{rows}".encode())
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
            command("TERM VT320", f"VT320 80x{rows}".encode())
            command("TERMTEST SCREEN", b"SCREEN READY")
            mask = screenshot(qmp, Path(f"build/terminal-demo{suffix}.ppm"), rows, bytes((191,) * 3), bytes((238,) * 3))
            for name, normal, bold in (("AMBER", (224, 150, 48), (255, 194, 85)),
                                       ("GREEN", (77, 194, 95), (131, 238, 147))):
                start = len(data)
                key("ret")
                expect(f"SCREEN {name}".encode(), start)
                result = screenshot(qmp, Path(f"build/terminal-{name.lower()}{suffix}.ppm"), rows, bytes(normal), bytes(bold))
                assert result == mask, "color switch changed rendered text"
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
        serial(work / "24", "VT320", "80x24", INI + "\n[console]\nterminal=VT320\nrows=24\ncolor=AMBER\n", "24", color="AMBER")
        serial(work / "25", "VT320", "80x25", INI + "\n[console]\nterminal=VT320\nrows=25\ncolor=GREEN\n", "25", color="GREEN")
        config = INI + "\n[console]\nterminal=ADM-3A\ncolumns=100\nrows=30\n"
        serial(work / "wide", "ADM3A", "100x30", config, "wide")
        config = INI + "\n[console]\nterminal=bad\ncolumns=999\nrows=bad\ncolor=AMBER\ncolor=GREEN\nunknown=x\n"
        serial(work / "invalid", "VT102", "80x25", config, "invalid", invalid=True)
        config = INI + "\n[console]\nterminal=VT52\ncolumns=132\nrows=40\ncolor=AMBER\n"
        serial(work / "fallback", "VT52", "80x25", config, "fallback", color="AMBER", fallback=True)
        local(work / "usb", 24)
        local(work / "usb-bgr", 25, bgr=True, label="bgr")
        local(work / "usb-firmware", 25, bgr=True, bootargs="bcm2708_fb.fbswap=1",
              label="firmware-bgr")
        local(work / "usb-override", 25, bgr=True, bootargs="bcm2708_fb.fbswap=0 fborder=bgr",
              label="override-bgr")
    print("PASS QEMU terminal model, HDMI palettes (RGB/BGR), USB keys and UART reply ownership")


if __name__ == "__main__":
    main()
