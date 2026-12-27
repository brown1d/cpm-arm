# SPDX-License-Identifier: GPL-3.0-or-later
"""Run native BASIC through the CCP and verify its CP/M files."""
import selectors
import subprocess
import tempfile
import time
from pathlib import Path

from basic import basic_files
from disks import BLOCKS, BLOCK_BYTES, DIRECTORY_BLOCKS, DRIVES, OUTPUT, image_bytes, record_data, seeds
from microemacs import read_entry
from project import validate
from qemu import BOOT, CCP_PROMPT, qemu_command, regression, verify_boot
from qemu_keyboard import Qmp, read_uart
from qemu_microemacs import BP, send
from qemu_storage import make_card, mtools

OK = b"Ok\r\n"
SOURCE = b"10 FOR I=1 TO 3\r\n20 PRINT I*I\r\n30 NEXT I\r\n"
SQUARES = b" 1 \r\n 4 \r\n 9 \r\n"


def command(proc, selector, transcript, text, expected=b"", prompt=OK):
    data = send(proc, selector, transcript, text + b"\r", prompt)
    if expected not in data:
        raise ValueError(f"{text!r} expected {expected!r}, got {data!r}")


def release_basic(proc, selector, transcript):
    def run(text, expected=b"", prompt=OK):
        command(proc, selector, transcript, text, expected, prompt)

    run(b"B:", b"", BP)
    run(b"BASIC SQUARES.BAS", SQUARES)
    run(b'SAVE "C:SQUARES.BAS",A', b"media synced")
    run(b"SYSTEM", b"", BP)
    run(b"A:", b"", CCP_PROMPT)


def cold_basic(proc, selector, transcript):
    command(proc, selector, transcript, b"B:", prompt=BP)
    command(proc, selector, transcript, b"BASIC C:SQUARES.BAS", SQUARES)
    command(proc, selector, transcript, b"SYSTEM", prompt=BP)
    command(proc, selector, transcript, b"A:", prompt=CCP_PROMPT)


def extra(proc, selector, transcript):
    release_basic(proc, selector, transcript)
    command(proc, selector, transcript, b"B:", prompt=BP)
    command(proc, selector, transcript, b"BASIC", b"CP/M-ARM BASIC")

    def run(text, expected=b"", prompt=OK):
        command(proc, selector, transcript, text, expected, prompt)

    run(b"PRINT 1/2+2^3*2", b" 16.5 ")
    run(b"PRINT 1/0", b"Division by zero")
    run(b"X%=32768", b"Integer overflow")
    run(b"PRINT " + b"(" * 20 + b"1" + b")" * 20, b"Expression too complex")
    run(b'LOAD "C:SQUARES.BAS"')
    run(b'LOAD "C:INVALID.BAS"', b"Malformed numbered source")
    run(b"RUN", SQUARES)
    run(b"20 PRINT I")
    run(b"20")
    run(b"LIST", b"10 FOR I=1 TO 3\r\n30 NEXT I")
    run(b"NEW")
    for line in (b'10 DIM A(4):DATA "Native",3', b"20 READ A$,A(3)",
                 b"30 IF A(3)>2 THEN GOSUB 70", b"40 END",
                 b'70 PRINT A$+" BASIC":RETURN'):
        run(line)
    run(b"RUN", b"Native BASIC")
    run(b'OPEN "O",#1,"C:TEXT.TXT"')
    run(b'PRINT #1,"Sequential data"')
    run(b"CLOSE #1")
    run(b'OPEN "C:TEXT.TXT" FOR INPUT AS #1')
    run(b"PRINT EOF(1)", b" 0 ")
    run(b"LINE INPUT #1,A$")
    run(b"PRINT A$", b"Sequential data")
    run(b"PRINT EOF(1)", b"-1 ")
    run(b"CLOSE #1")
    run(b"NEW")
    run(b'10 PRINT "Spinning";:GOTO 10')
    send(proc, selector, transcript, b"RUN\r", b"Spinning")
    result = send(proc, selector, transcript, b"\x03", OK)
    if b"Break in 10" not in result:
        raise ValueError("Ctrl-C did not break into BASIC")
    run(b"LIST", b'10 PRINT "Spinning";:GOTO 10')
    run(b"SYSTEM", b"", BP)


def fixture(work, mode=None):
    board = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    for drive, entries in (
        ("B", {**seeds("B"), **basic_files()}),
        ("C", {"INVALID.BAS": b"10 PRINT \"Unclosed\r\n"} if mode is None else {
            "KEEP.BAS": SOURCE,
            **({"KEEP.BAK": b"Existing backup\r\n"} if mode == "backup" else {}),
            **({"FILL.BIN": bytes((BLOCKS - DIRECTORY_BLOCKS - 1) * BLOCK_BYTES)} if mode == "full" else {}),
        }),
    ):
        name = DRIVES[drive]
        board[name] = work / name
        board[name].write_bytes(image_bytes(entries))
    card = work / "card.img"
    make_card(card, board)
    if mode == "readonly":
        mtools("mattrib", "-i", card, "+r", f"::/DISKS/{DRIVES['C']}")
    return card


def get_user(work, card):
    (work / "diskdefs").write_bytes((OUTPUT / "diskdefs").read_bytes())
    image = work / "result.dsk"
    mtools("mcopy", "-i", card, f"::/DISKS/{DRIVES['C']}", image)
    return image.resolve()


def faults(work, mode):
    work.mkdir()
    card = fixture(work, mode)

    def dialogue(proc, selector, transcript):
        command(proc, selector, transcript, b"B:", prompt=BP)
        command(proc, selector, transcript, b"BASIC SQUARES.BAS", SQUARES)
        command(proc, selector, transcript, b'SAVE "C:KEEP.BAS",A',
                {"readonly": b"read-only", "full": b"is full", "backup": b"Backup already exists"}[mode])
        command(proc, selector, transcript, b"RUN", SQUARES)
        command(proc, selector, transcript, b"SYSTEM", prompt=BP)

    regression("ccp", card=card, dialogue=dialogue, log=Path(f"build/basic-{mode}-uart.log"))
    image = get_user(work, card)
    if mode == "backup" and read_entry(image, work, 0, "KEEP.BAK") != record_data(b"Existing backup\r\n"):
        raise ValueError("Failed save changed the existing backup")
    if read_entry(image, work, 0, "KEEP.BAS") != record_data(SOURCE):
        raise ValueError("Failed save changed the original CP/M file")


def usb_console(work, card):
    uart = work / "usb-uart.log"
    uart.touch()
    args = [*qemu_command(f"file:{uart}"), "-qmp", "stdio", "-device", "usb-kbd",
            "-drive", f"if=sd,format=raw,file={card}"]
    transcript = bytearray()
    with (
        uart.open("rb", buffering=0) as console,
        selectors.DefaultSelector() as selector,
        subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as proc,
    ):
        selector.register(proc.stdout, selectors.EVENT_READ)
        try:
            qmp = Qmp(proc, selector)

            def expect(marker, start=0):
                read_uart(console, transcript, lambda data: marker in data[start:])
                if marker not in transcript[start:]:
                    raise ValueError(f"USB BASIC expected {marker!r}: {transcript[start:][-400:]!r}")

            def type_keys(line, marker):
                start = len(transcript)
                for char in line.lower() + "\r":
                    key = {" ": "spc", ".": "dot", ":": "semicolon", "\r": "ret"}.get(char, char)
                    if char == ":":
                        qmp.key("shift", True)
                    qmp.key(key, True)
                    time.sleep(.035)
                    qmp.key(key, False)
                    if char == ":":
                        qmp.key("shift", False)
                    time.sleep(.035)
                expect(marker, start)

            expect(CCP_PROMPT)
            verify_boot(transcript)
            type_keys("B:", BP)
            type_keys("BASIC SQUARES.BAS", SQUARES + OK)
            type_keys("PRINT 7", b" 7 \r\n" + OK)
            type_keys("SYSTEM", BP)
        finally:
            proc.terminate()
            proc.wait(timeout=5)
            Path("build/basic-usb-uart.log").write_bytes(transcript)


def main():
    validate(BOOT)
    with tempfile.TemporaryDirectory(dir="build") as temporary:
        work = Path(temporary)
        card = fixture(work)
        regression("ccp", card=card, dialogue=extra, log=Path("build/basic-uart.log"))
        regression("ccp", card=card, dialogue=cold_basic, log=Path("build/basic-cold-uart.log"))
        usb_console(work, card)
        image = get_user(work, card)
        for name, expected in (("SQUARES.BAS", SOURCE), ("TEXT.TXT", b"Sequential data\r\n")):
            if read_entry(image, work, 0, name) != record_data(expected):
                raise ValueError(f"Wrong stored records: {name}")
        for mode in ("readonly", "full", "backup"):
            faults(work / mode, mode)
    print("PASS native BASIC arithmetic, control flow, text files, break, save failures and cold boot")


if __name__ == "__main__":
    main()
