# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise SIZEARM, relocation and the resident debugger."""
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from disks import DRIVES, OUTPUT, image_bytes, seeds
from qemu import CCP_PROMPT, regression
from qemu_extra_utilities import ask
from qemu_storage import make_card

APPS = ("ASARM", "LOARM", "ARARM", "SIZEARM", "RELOC", "DDT", "HELLO", "THUMB")
DEBUG = b"DBG>"
IMAGE = b"\r\n-"


def dialogue(proc, selector, transcript, expected_sections, listings):
    def send(text, expected, prompt=CCP_PROMPT):
        return ask(proc, selector, transcript, text.encode() + b"\r", expected.encode(), prompt, 20)

    for source in ("DEMO", "PRINT", "MORE"):
        send(f"ASARM {source}.S", "object saved")
    send("ARARM R LIBPRINT.A PRINT.O MORE.O", "archive synced")
    send("SIZEARM LIBPRINT.A", "MORE.O")
    obj = send("SIZEARM DEMO.O", "BSS 16")
    for label, size in expected_sections.items():
        if f"{label} {size}\r\n".encode() not in obj:
            raise ValueError(f"SIZEARM differs from GNU size for {label}")
    send("LOARM -R MAIN.ARM=DEMO.O,LIBPRINT.A", "executable and map synced")
    send("SIZEARM MAIN.ARM", "BSS span 16")
    send("SIZEARM MAIN.ARM BAD.MAP", "invalid or mismatched LOARM map")
    send("SIZEARM SHORT.ARM", "invalid or truncated ARM image")
    send("MAIN DAVID", "Hello, DAVID")
    send("RELOC OTHER.ARM=MAIN.ARM,0X500100", "image synced")
    send("SIZEARM OTHER.ARM", "Load 00500100")
    send("OTHER DAVID", "Hello, DAVID")
    send("RELOC T2MOVE.ARM=T2.ARM,0X500100", "image synced")
    send("SIZEARM T2MOVE.ARM", "Thumb entry 00500128")
    send("T2MOVE DAVID", "Hello, DAVID")
    send("RELOC OTHER.ARM=MAIN.ARM,0X500000", "placement outside TPA")
    send("OTHER DAVID", "Hello, DAVID")
    send("RELOC OTHER.ARM=BADREL.ARM,0X500100", "invalid relocation table")
    send("BADREL", "Program load error")
    send("OTHER DAVID", "Hello, DAVID")
    send("DDT HELLO.ARM", "ENTRY 00400118 ARM", IMAGE)
    listing = send("L", listings["HELLO"][0], IMAGE)
    assert all(line.encode() in listing for line in listings["HELLO"])
    send("Y DEMO.O", "_start", IMAGE)
    send("G DAVID", "A32 PC 00400118", DEBUG)
    send("R", "CPSR=0000001F", DEBUG)
    send("B 00400120", "DBG>", DEBUG)
    send("G", "Breakpoint A32 PC 00400120 WORD E2805080", DEBUG)
    for _ in range(4):
        send("T", "Breakpoint A32 PC", DEBUG)
    send("T", "Hello, ", DEBUG)
    send("G", "Target exited", DEBUG)
    send("Q", "A>")
    send("DDT THUMB.ARM", "ENTRY 00400118 THUMB", IMAGE)
    listing = send("L", listings["THUMB"][0], IMAGE)
    assert all(line.encode() in listing for line in listings["THUMB"])
    send("G DAVID", "THUMB PC 00400118", DEBUG)
    send("T", "Breakpoint THUMB PC 0040011A", DEBUG)
    send("B 0040011D", "DBG>", DEBUG)
    send("C", "DBG>", DEBUG)
    send("T", "Breakpoint THUMB PC 0040011C WORD 0000F100", DEBUG)
    for _ in range(4):
        send("T", "Breakpoint THUMB PC", DEBUG)
    send("T", "Hello, ", DEBUG)
    send("G", "Target exited", DEBUG)
    send("Q", "A>")
    send("HELLO DAVID", "Hello, DAVID")


def main():
    files = seeds("A")
    for name in APPS:
        files[f"{name}.ARM"] = Path(f"build/apps/{name}.ARM").read_bytes()
    for name, source in (("DEMO", "hello"), ("PRINT", "print"), ("MORE", "more")):
        files[f"{name}.S"] = Path(f"tests/toolchain/{source}.s").read_bytes()
    thumb = files["THUMB.ARM"][24:]
    size = 40 + len(thumb)
    files["T2.ARM"] = struct.pack("<10I", 0xe59ff004, 0x004d5241, 0x00400100, 0x00400129,
                                  2, size, size, 0, 0, 0) + thumb
    files["BAD.MAP"] = b"LOARM version 2\r\nBAD\r\n"
    files["SHORT.ARM"] = struct.pack("<III", 0xe59ff004, 0x004d5241, 0x00400100)
    files["BADREL.ARM"] = struct.pack("<12I", 0xe59ff004, 0x004d5241, 0x00400100, 0x00400128,
                                      2, 44, 44, 0, 1, 0, 0xe12fff1e, 4)
    listings = {}
    for program in ("HELLO", "THUMB"):
        disassembly = subprocess.check_output(
            ["arm-none-eabi-objdump", "-d", "--start-address=0x00400118",
             "--stop-address=0x00400124", f"build/apps/{program.lower()}.elf"], text=True)
        lines = []
        for row in disassembly.splitlines():
            match = re.match(r"\s*([a-f0-9]+):\s+([a-f0-9]+(?: [a-f0-9]+)?)\s+([a-z.]+)", row)
            if match:
                address, opcode, mnemonic = match.groups()
                lines.append(f"{int(address, 16):08X} {opcode.replace(' ', '').upper()} {mnemonic}")
        listings[program] = lines[:2] if program == "HELLO" else lines
    with tempfile.TemporaryDirectory(dir="build") as directory:
        work = Path(directory)
        reference = work / "reference.o"
        subprocess.run(["arm-none-eabi-as", "-mcpu=cortex-a53", "tests/toolchain/hello.s",
                        "-o", reference], check=True)
        rows = subprocess.check_output(["arm-none-eabi-size", "-A", reference], text=True)
        labels = {".text": "Text", ".rodata": "Read-only data",
                  ".data": "Writable data", ".bss": "BSS"}
        expected = {}
        for row in rows.splitlines():
            columns = row.split()
            if columns and columns[0] in labels:
                expected[labels[columns[0]]] = int(columns[1])
        assert len(expected) == 4
        system = work / DRIVES["A"]
        system.write_bytes(image_bytes(files))
        images = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
        images[DRIVES["A"]] = system
        card = work / "card.img"
        make_card(card, images)
        regression("ccp", card=card, log=Path("build/devtools-uart.log"), dialogue=lambda p, s, t: dialogue(p, s, t, expected, listings))
    print("PASS SIZEARM, ARM relocation and resident A32/Thumb debugger")


if __name__ == "__main__":
    main()
