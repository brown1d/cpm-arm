# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the native editor in the CCP and check CP/M records and HDMI."""
import selectors
import subprocess
import tempfile
import time
from pathlib import Path

from disks import BLOCKS, BLOCK_BYTES, DIRECTORY_BLOCKS, DRIVES, INI, OUTPUT
from disks import image_bytes, record_data, seeds
from microemacs import editor_files, read_entry
from qemu import BOOT, CCP_PROMPT, qemu_command, read_until, regression, verify_boot
from qemu_keyboard import Qmp, read_uart
from qemu_storage import make_card, mtools
from project import validate

BP = b"\r\nB>"
SAVED = b"media synced"
RELEASE_TEXT = b"MicroEMACS release check\r\n"
TEXT = b"Alpha\tOne\r\nBeta\r\n"
ARROWS = {"VT102": b"\x1b[B", "VT52": b"\x1bB", "VT320": b"\x9bB", "ADM3A": b"\x0a"}
MODES = tuple(ARROWS)


def send(proc, selector, transcript, data, marker):
    part = bytearray()
    proc.stdin.write(data)
    read_until(proc, selector, part, lambda seen: marker in seen, timeout=12)
    transcript.extend(part)
    if marker not in part:
        raise ValueError(f"{data!r} expected {marker!r}, got {part[-1000:]!r}")
    return bytes(part)


def edit_release(proc, selector, transcript):
    def run(data, marker):
        return send(proc, selector, transcript, data, marker)

    run(b"B:\r", BP)
    run(b"EMACS C:EMTEST.TXT\r", b"New file")
    run(RELEASE_TEXT[:-2] + b"\r\x18\x13", SAVED)
    run(b"\x18\x03", BP)
    run(b"A:\r", CCP_PROMPT)


def setup(work, mode="VT102", size=(80, 25), files=None, *, ro_b=False, ro_c=False):
    board = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    for drive, entries in (
        ("A", {**seeds("A"), "TERM.ARM": Path("build/apps/TERM.ARM").read_bytes()}),
        ("B", {**seeds("B"), **editor_files()}),
        ("C", files if files is not None else {
            "EDIT.TXT": TEXT, "UNTERM.TXT": b"Unterminated", "BAD.TXT": b"A\x1aZ",
        }),
    ):
        name = DRIVES[drive]
        board[name] = work / name
        board[name].write_bytes(image_bytes(entries))
    config = work / "CPM.INI"
    config.write_text(f"{INI}\n[console]\nterminal={mode}\ncolumns={size[0]}\nrows={size[1]}\n")
    card = work / "card.img"
    make_card(card, board, config=config)
    for drive, ro in (("B", ro_b), ("C", ro_c)):
        if ro:
            mtools("mattrib", "-i", card, "+r", f"::/DISKS/{DRIVES[drive]}")
    return card, board


def get_disk(work, card, board, drive):
    extracted = work / f"out-{drive}.dsk"
    mtools("mcopy", "-i", card, f"::/DISKS/{DRIVES[drive]}", extracted)
    if drive != "C" and extracted.read_bytes() != board[DRIVES[drive]].read_bytes():
        raise ValueError(f"Unrelated disk {drive}: changed")
    return extracted


def file_record(work, disk, name, expected):
    (work / "diskdefs").write_bytes((OUTPUT / "diskdefs").read_bytes())
    data = read_entry(disk.resolve(), work, 0, name)
    if data != record_data(expected):
        raise ValueError(f"{name} did not round-trip: {data[:120]!r}")


def basic(work, mode, size):
    work.mkdir()
    card, board = setup(work, mode, size, ro_b=True)

    def dialogue(proc, selector, transcript):
        def run(data, marker): return send(proc, selector, transcript, data, marker)

        run(b"B:\r", BP)
        result = run(b"EMACS C:EDIT.TXT\r", b"Alpha")
        if mode in ("VT52", "ADM3A") and b"\x1b[" in result:
            raise ValueError(f"{mode} emitted ANSI")
        run(ARROWS[mode] + b"\x01" + b"X", b"XBeta")
        if work.name == "vt102":
            run(b"\x01\x18L\x19\x18R", b"XBeta")
        run(b"\x1b<\x1bR", b"Replace")
        run(b"Alpha\x1b", b"with")
        run(b"First\x1b", b"substitutions")
        run(b"\x18\x13", SAVED)
        if work.name == "vt102":
            run(b"\x18H", b"MicroEMACS 3.6 for CP/M-ARM")
        run(b"\x18\x03", BP)
        run(b"EMACS C:UNTERM.TXT\r", b"Unterminated")
        run(b"\x1b> EXTRA\x18\x13", SAVED)
        run(b"\x18\x03", BP)
        run(b"EMACS C:BAD.TXT\r", b"Data follows")
        run(b"\x18\x03", BP)
        if work.name == "vt102":
            run(b"EMACS E:MISSING.TXT\r", b"Cannot open")
            run(b"\x18\x03", BP)
        run(b"A:\r", CCP_PROMPT)

    regression("ccp", card=card, dialogue=dialogue, log=Path(f"build/microemacs-{work.name}-uart.log"))
    for drive in DRIVES:
        disk = get_disk(work, card, board, drive)
        if drive == "C":
            file_record(work, disk, "EDIT.TXT", b"First\tOne\r\nXBeta\r\n")
            file_record(work, disk, "UNTERM.TXT", b"Unterminated EXTRA")
            file_record(work, disk, "BAD.TXT", b"A\x1aZ")

    def cold(proc, selector, transcript):
        send(proc, selector, transcript, b"B:\r", BP)
        send(proc, selector, transcript, b"EMACS C:EDIT.TXT\r", b"XBeta")
        send(proc, selector, transcript, b"\x18\x03", BP)

    if work.name == "vt102":
        regression("ccp", card=card, dialogue=cold, log=Path("build/microemacs-cold-uart.log"))


def faults(work, case):
    work.mkdir()
    files = {"NOTE.TXT": b"Original\r\n"}
    if case == "backup":
        files["NOTE.BAK"] = b"Existing backup\r\n"
    if case == "full":
        files["FILL.BIN"] = bytes((BLOCKS - DIRECTORY_BLOCKS - 1) * BLOCK_BYTES)
    card, board = setup(work, files=files, ro_c=(case == "readonly"))

    def dialogue(proc, selector, transcript):
        def run(data, marker): return send(proc, selector, transcript, data, marker)
        run(b"B:\r", BP)
        run(b"EMACS C:NOTE.TXT\r", b"Original")
        run(b"EDIT \x18\x13", b"Cannot write" if case != "full" else b"Save failed")
        run(b"\x18\x03", b"Modified buffers")
        run(b"n", b"\x1b[K")
        run(b"\x18\x03", b"Modified buffers")
        run(b"y", BP)

    regression("ccp", card=card, dialogue=dialogue, log=Path(f"build/microemacs-{case}-uart.log"))
    disk = get_disk(work, card, board, "C")
    if case != "full":
        assert disk.read_bytes() == board[DRIVES["C"]].read_bytes()
    for name, data in files.items():
        file_record(work, disk, name, data)


def large(work):
    work.mkdir()
    text = b"".join(f"Line {i:05d} of the source fixture\r\n".encode() for i in range(3000))
    card, board = setup(work, files={"LARGE.TXT": text})

    def dialogue(proc, selector, transcript):
        def run(data, marker): return send(proc, selector, transcript, data, marker)
        run(b"B:\r", BP)
        run(b"EMACS C:LARGE.TXT\r", b"Line 00000")
        run(b"\x18\x17", b"Write file")
        run(b"C:COPY.TXT\r", SAVED)
        run(b"\x18\x03", BP)

    regression("ccp", card=card, dialogue=dialogue, log=Path("build/microemacs-large-uart.log"))
    disk = get_disk(work, card, board, "C")
    file_record(work, disk, "COPY.TXT", text)
    file_record(work, disk, "LARGE.TXT", text)


def framebuffer(path, cols=80, rows=24):
    magic, dimensions, scale, pixels = path.read_bytes().split(b"\n", 3)
    assert magic == b"P6" and scale == b"255"
    width, height = map(int, dimensions.split())
    factor = min(width // (cols * 8), height // (rows * 19))
    cw, ch = (8 * factor, 19 * factor) if factor else (min(8, width // cols), min(19, height // rows))
    left, top = (width - cw * cols) // 2, (height - ch * rows) // 2
    return tuple(pixels[(y * width + left) * 3:(y * width + left + cw * 12) * 3]
                 for y in range(top, top + ch * 2))


def usb(work):
    work.mkdir()
    card, board = setup(work, size=(80, 24), files={"EDIT.TXT": b"Alpha\r\nBeta\r\n"})
    uart_path = work / "uart.log"
    uart_path.touch()
    cmd = [*qemu_command(f"file:{uart_path}"), "-qmp", "stdio", "-device", "usb-kbd",
           "-drive", f"if=sd,format=raw,file={card}"]
    data = bytearray()
    with uart_path.open("rb", buffering=0) as uart, \
            subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as proc, \
            selectors.DefaultSelector() as selector:
        selector.register(proc.stdout, selectors.EVENT_READ)
        qmp = Qmp(proc, selector)

        def key(name, modifier=None):
            if modifier: qmp.key(modifier, True)
            qmp.key(name, True)
            time.sleep(.035)
            qmp.key(name, False)
            if modifier: qmp.key(modifier, False)
            time.sleep(.035)

        def expect(marker, start):
            read_uart(uart, data, lambda seen: marker in seen[start:], timeout=12)
            if marker not in data[start:]:
                raise ValueError(f"USB expected {marker!r}, got {data[start:][-600:]!r}")

        def command(text, marker):
            start = len(data)
            for c in text.lower():
                if c == ":": key("semicolon", "shift")
                else: key({" ": "spc", ".": "dot"}.get(c, c))
            key("ret")
            expect(marker, start)

        try:
            expect(CCP_PROMPT, 0)
            verify_boot(data)
            expected = None
            for mode in MODES:
                command(f"TERM {mode}", CCP_PROMPT)
                command("B:", BP)
                command("EMACS C:EDIT.TXT", b"Beta")
                start = len(data)
                key("down")
                key("a", "ctrl")
                key("x")
                expect(b"xBeta", start)
                image = Path(f"build/microemacs-{mode.lower()}-hdmi.ppm")
                qmp.command("screendump", {"filename": str(image.resolve())})
                actual = framebuffer(image)
                assert any(any(row) for row in actual)
                if expected is not None and actual != expected:
                    raise ValueError(f"USB HDMI text/cursor differs for {mode}")
                expected = actual
                if mode == MODES[-1]:
                    start = len(data)
                    key("x", "ctrl")
                    key("s", "ctrl")
                    expect(SAVED, start)
                    start = len(data)
                    key("x", "ctrl")
                    key("c", "ctrl")
                    expect(BP, start)
                else:
                    start = len(data)
                    key("x", "ctrl")
                    key("c", "ctrl")
                    expect(b"Modified buffers", start)
                    start = len(data)
                    key("y")
                    expect(BP, start)
                command("A:", CCP_PROMPT)
        finally:
            proc.terminate()
            proc.wait(timeout=2)
            Path("build/microemacs-usb-uart.log").write_bytes(data)
    file_record(work, get_disk(work, card, board, "C"), "EDIT.TXT", b"Alpha\r\nxBeta\r\n")


def main():
    validate(BOOT)
    with tempfile.TemporaryDirectory(dir="build") as tmp:
        work = Path(tmp)
        for mode in MODES:
            basic(work / mode.lower(), mode, (80, 25))
        for mode, size in (("VT52", (132, 25)), ("VT320", (132, 40)), ("ADM3A", (40, 12))):
            basic(work / f"{mode.lower()}-{size[0]}x{size[1]}", mode, size)
        for case in ("readonly", "backup", "full"):
            faults(work / case, case)
        large(work / "large")
        usb(work / "usb")
    print("PASS MicroEMACS native text, file safety, cold boot, USB and four HDMI terminal modes")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError, AssertionError) as error:
        raise SystemExit(str(error)) from None
