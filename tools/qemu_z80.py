# SPDX-License-Identifier: GPL-3.0-or-later
"""Boot the Z80-enabled kernel and exercise COM dispatch and the shared disks."""

import struct
import subprocess
import tempfile
from pathlib import Path

from disks import BLOCKS, BLOCK_BYTES, DIRECTORY_BLOCKS, DRIVES, OUTPUT, image_bytes, seeds
from project import BOOT, validate
from qemu import BOOT_END, CCP_PROMPT, regression
from qemu_ccp import command, cpmtools
from qemu_storage import make_card

LOG = Path("build/z80-uart.log")
SOURCE = b"".join(struct.pack("<H", record) * 64 for record in range(132))


class COM:
    """Emit the few Z80 opcodes used by the original test programs."""

    def __init__(self):
        self.code = bytearray()
        self.labels = {}
        self.references = []

    def op(self, codes):
        self.code.extend(bytes.fromhex(codes))

    def label(self, name):
        self.labels[name] = 0x100 + len(self.code)

    def operand(self, opcode, address):
        self.op(opcode)
        if isinstance(address, str):
            self.references.append((len(self.code), address))
            address = 0
        self.code.extend(struct.pack("<H", address))

    def bdos(self, fn, de=None):
        if de is not None:
            self.operand("11", de)  # LD DE,nn
        self.op(f"0e {fn:02x} cd 05 00")  # LD C,fn; CALL 5

    def equal(self, value):
        self.op(f"fe {value:02x}")  # CP n
        self.operand("c2", "fail")  # JP NZ,fail

    def entry(self, address, value):
        self.operand("3a", address)  # LD A,(nn)
        self.equal(value)

    def fcb(self, label, drive, name):
        stem, ext = name.split(".")
        self.data(label, bytes([drive]) + f"{stem:8}{ext:3}".encode() + bytes(24))

    def data(self, label, data):
        self.label(label)
        self.code.extend(data)

    def finish(self, success):
        self.bdos(9, "success")
        self.op("c9")  # RET to the native CCP via page zero
        self.label("fail")
        self.bdos(9, "error")
        self.bdos(0)
        self.data("success", success + b"\r\n$")
        self.data("error", b"Z80 PROBE FAILED\r\n$")
        return self.assemble()

    def assemble(self):
        for offset, label in self.references:
            struct.pack_into("<H", self.code, offset, self.labels[label])
        return bytes(self.code)


def hello():
    com = COM()
    com.bdos(12)
    com.equal(0x22)
    com.op("7c")  # LD A,H
    com.equal(0)
    com.entry(0x80, 14)
    com.entry(0x81, ord(" "))
    com.entry(0x82, ord("C"))
    com.entry(0x5c, 3)
    com.entry(0x5d, ord("F"))
    com.entry(0x6c, 0)
    com.entry(0x6d, ord("I"))
    return com.finish(b"Z80 ABI OK")


def host_files():
    com = COM()
    com.bdos(17, "source")
    com.op("fe 04")  # search result is a directory slot, not necessarily zero
    com.operand("d2", "fail")
    com.bdos(18)
    com.equal(0xff)
    com.bdos(27)
    com.op("7c b5")  # LD A,H; OR L
    com.operand("ca", "fail")
    com.bdos(31)
    com.op("7e b7")  # LD A,(HL); OR A, nonzero sectors per track
    com.operand("ca", "fail")

    com.bdos(15, "source")
    com.op("fe 04")
    com.operand("d2", "fail")
    com.bdos(22, "dest")
    com.op("fe 04")
    com.operand("d2", "fail")
    com.bdos(26, 0x3000)
    for _ in range(132):
        com.bdos(20, "source")
        com.equal(0)
        com.bdos(21, "dest")
        com.equal(0)
    com.bdos(20, "source")
    com.equal(1)
    for label in ("source", "dest"):
        com.bdos(16, label)
        com.op("fe 04")
        com.operand("d2", "fail")
    com.bdos(35, "dest")
    for byte, value in enumerate((132, 0, 0)):
        com.entry(f"random_{byte}", value)
    com.bdos(15, "dest")
    com.op("fe 04")
    com.operand("d2", "fail")
    com.operand("21", "random_0")  # LD HL,nn
    com.op("36 81")  # LD (HL),129
    com.bdos(33, "dest")
    com.equal(0)
    com.entry(0x3000, 129)
    com.entry(0x3001, 0)
    com.bdos(16, "dest")
    com.op("fe 04")
    com.operand("d2", "fail")
    com.operand("c3", "finish")
    com.fcb("source", 1, "SOURCE.DAT")
    com.fcb("dest", 2, "COPY.DAT")
    for i in range(3):
        com.labels[f"random_{i}"] = com.labels["dest"] + 33 + i
    com.label("finish")
    return com.finish(b"Z80 SHARED FILES OK")


def file_errors():
    com = COM()
    com.bdos(15, "missing")
    com.equal(0xff)
    com.bdos(14, 15)
    com.equal(0xff)
    com.bdos(22, "locked")
    com.equal(0xff)
    com.bdos(26, 0xeff0)
    com.equal(0xff)
    com.bdos(33, "missing")
    com.equal(0xff)
    com.bdos(22, "full")
    com.op("fe 04")
    com.operand("d2", "fail")
    com.bdos(26, 0x3000)
    for _ in range(32):
        com.bdos(21, "full")
        com.equal(0)
    com.bdos(21, "full")
    com.equal(2)
    com.bdos(16, "full")
    com.op("fe 04")
    com.operand("d2", "fail")
    com.operand("c3", "finish")
    com.fcb("missing", 1, "MISSING.DAT")
    com.fcb("locked", 4, "LOCKED.DAT")
    com.fcb("full", 3, "FULL.DAT")
    com.label("finish")
    return com.finish(b"Z80 FILE ERRORS OK")


def bios_test():
    com = COM()
    # Discover the BIOS table through the WBOOT vector, then tail-jump to it.
    for function, bc, status in ((9, 0, None), (10, 0, None), (11, 0, None),
                                 (12, 0x3000, None), (13, 0, 0), (14, 0, 1),
                                 (11, 128, None), (13, 0, 1), (4, 0x42, None)):
        name = f"bios_{len(com.code)}"
        com.operand("01", bc)  # LD BC,nn
        com.operand("cd", name)
        if status is not None:
            com.equal(status)
        com.operand("c3", name + "_done")
        com.label(name)
        com.op("2a 01 00")  # LD HL,(0001h)
        com.operand("11", 3 * (function - 1))
        com.op("19 e9")  # ADD HL,DE; JP (HL)
        com.label(name + "_done")
    com.entry(0x3000, 0)
    return com.finish(b"Z80 BIOS OK")


def monitor_files():
    spin = COM()
    spin.bdos(9, "ready")
    spin.op("18 fe")  # JR to self
    spin.data("ready", b"Z80 CPU SPIN\r\n$")

    wait = COM()
    wait.bdos(9, "ready")
    wait.bdos(1)
    wait.equal(ord("x"))
    wait.operand("c3", "finish")
    wait.data("ready", b"Z80 WAITING\r\n$")
    wait.label("finish")
    return {"ZSPIN.COM": spin.assemble(), "ZWAIT.COM": wait.finish(b"Z80 INPUT OK")}


def dialogue(proc, selector, transcript):
    def check(line, content, prompt=CCP_PROMPT):
        result = command(proc, selector, transcript, line + b"\r", prompt)
        if content not in result or b"Z80 PROBE FAILED" in result:
            raise ValueError(f"{line!r}: expected {content!r}, got {result!r}")

    check(b"HELLO DAVID", b"Hello, DAVID")
    check(b"HELLO.COM C:FILE.TXT IN", b"Z80 ABI OK")
    check(b"B:GHELLO C:FILE.TXT IN", b"Z80 ABI OK")
    check(b"GBIOS", b"BZ80 BIOS OK")
    check(b"FALSE", b"Insufficient memory or bad file header")
    check(b"RENAMED.COM", b"Wrong architecture for Z80 COM")
    check(b"TOOBIG", b"Z80 COM exceeds guest memory")
    check(b"EMPTY", b"Empty Z80 COM")
    check(b"HALT", b"Z80 HALT")
    check(b"PORT", b"Unsupported Z80 operation")
    check(b"ERRORS", b"Z80 FILE ERRORS OK")
    check(b"USER 1", b"1A>", b"\r\n1A>")
    check(b"FILES", b"Z80 SHARED FILES OK", b"\r\n1A>")
    check(b"B:", b"1B>", b"\r\n1B>")
    check(b"DIR", b"COPY", b"\r\n1B>")
    check(b"USER 0", b"B>", b"\r\nB>")
    check(b"A:", b"A>")
    check(b"HELLO DAVID", b"Hello, DAVID")
    if transcript.count(BOOT_END) != 1:
        raise ValueError("guest exit reset the board")


def main():
    validate(BOOT)
    hello_arm = Path("build/apps/HELLO.ARM").read_bytes()
    with tempfile.TemporaryDirectory(dir="build") as directory:
        work = Path(directory)
        system, apps = work / "system.dsk", work / "apps.dsk"
        system.write_bytes(image_bytes({
            **seeds("A"), "HELLO.ARM": hello_arm, "HELLO.COM": hello(),
            "FALSE.ARM": hello_arm[:16] + bytes(4) + hello_arm[20:], "FALSE.COM": hello(),
            "RENAMED.COM": hello_arm, "GBIOS.COM": bios_test(), "TOOBIG.COM": bytes(65536),
            "ERRORS.COM": file_errors(), "EMPTY.COM": b"", "HALT.COM": b"\x76", "PORT.COM": b"\xd3\x01",
        }))
        apps.write_bytes(image_bytes({**seeds("B"), "GHELLO.COM": hello()}))
        for name, data in (("SOURCE.DAT", SOURCE), ("FILES.COM", host_files())):
            source = work / name
            source.write_bytes(data)
            cpmtools("cpmcp", [system.resolve(), source.resolve(), f"1:{name}"])
        files = {filename: OUTPUT / "DISKS" / filename for filename in DRIVES.values()}
        crowded = work / "crowded.dsk"
        crowded.write_bytes(image_bytes({
            "FILL.DAT": bytes((BLOCKS - DIRECTORY_BLOCKS - 1) * BLOCK_BYTES),
        }))
        files.update({DRIVES["A"]: system, DRIVES["B"]: apps, DRIVES["C"]: crowded})
        card = work / "card.img"
        make_card(card, files)
        subprocess.run(["mattrib", "-i", str(card), "+r", f"::DISKS/{DRIVES['D']}"], check=True)
        regression("ccp", card=card, log=LOG, dialogue=dialogue)
        for disk, source_name in (("A", "SOURCE.DAT"), ("B", "COPY.DAT")):
            dumped = work / f"{disk}.dsk"
            subprocess.run(["mcopy", "-i", str(card), f"::DISKS/{DRIVES[disk]}", str(dumped)], check=True)
            destination = work / f"{disk}.dat"
            cpmtools("cpmcp", [dumped.resolve(), f"1:{source_name}", destination.resolve()])
            if destination.read_bytes() != SOURCE:
                raise ValueError(f"Incorrect post-sync records on {disk}:")
    print("PASS Z80 COM launch, ARM priority, BDOS files, BIOS and independent image checks")


if __name__ == "__main__":
    main()
