# SPDX-License-Identifier: GPL-3.0-or-later
"""Build ARM programs inside the CCP and inspect the resulting files with GNU tools."""
import re
import subprocess
import tempfile
from pathlib import Path

from disks import BLOCKS, BLOCK_BYTES, DIRECTORY_BLOCKS, DISKDEFS, DRIVES, FORMAT, OUTPUT, image_bytes, record_data, seeds
from project import BOOT, validate
from qemu import regression
from qemu_ccp import independent_names
from qemu_extra_utilities import ask
from qemu_storage import make_card, mtools

PROGRAMS = ("ASARM.ARM", "LOARM.ARM", "ARARM.ARM")
FIXTURES = Path("tests/toolchain")


def tool(name, *args, cwd=None):
    return subprocess.check_output([name, *args], cwd=cwd)


def arm(name, *args, cwd=None):
    return tool(f"arm-none-eabi-{name}", *args, cwd=cwd)


def host_inputs(work):
    inputs = {}
    for name in ("hello", "print", "more", "unused"):
        obj = work / f"{name}.o"
        arm("as", "-march=armv7-a", "-mfloat-abi=soft", "-o", obj, FIXTURES / f"{name}.s")
        inputs[f"{name.upper()}.S"] = (FIXTURES / f"{name}.s").read_bytes()
    arm("ar", "rcsD", work / "host.a", work / "print.o", work / "unused.o")
    inputs.update({
        "HOST.A": (work / "host.a").read_bytes(),
        "HOSTMORE.O": (work / "more.o").read_bytes(),
        "BROKEN.A": b"!<arch>\n" + b"x" * 60,
        "BAD.S": b".text\na: nop\na: nop\n",
        "HUGE.S": b".bss\n.space 0x01000000\n",
        "OVER.S": b".global tool_puts\n.text\nbl tool_puts\n",
        "OPCODE.S": b".text\nclz r0, r0\n",
        "IMMED.S": b".text\nldr r0, [r1, #4096]\n",
    })
    overflow = work / "far.s"
    overflow.write_text(".global tool_puts\n.set tool_puts,0x08000000\n")
    arm("as", "-march=armv7-a", "-o", work / "far.o", overflow)
    inputs["FAR.O"] = (work / "far.o").read_bytes()
    hard = work / "hard.s"
    hard.write_text(".eabi_attribute 28, 1\n.text\nnop\n")
    arm("as", "-march=armv7-a", "-o", work / "hard.o", hard)
    inputs["HARD.O"] = (work / "hard.o").read_bytes()
    thumb = work / "thumb.s"
    thumb.write_text(".syntax unified\n.thumb\n.text\n.thumb_func\nthumb_code:\n bx lr\n nop\n")
    arm("as", "-march=armv7-a", "-o", work / "thumb.o", thumb)
    inputs["THUMBCOD.O"] = (work / "thumb.o").read_bytes()
    return inputs


def dialogue(proc, selector, transcript):
    def send(text, expected):
        return ask(proc, selector, transcript, (text + "\r").encode(), expected.encode(), timeout=25)

    for name in ("HELLO", "PRINT", "MORE", "UNUSED"):
        send(f"ASARM {name}.S", "object saved and synced")
    send("ASARM BAD.S", "BAD.S:3: ASARM: duplicate label")
    send("ASARM OPCODE.S", "OPCODE.S:2: ASARM: unsupported A32 instruction")
    send("ASARM IMMED.S", "IMMED.S:2: ASARM: invalid operands")
    send("ASARM HUGE.S", "object saved and synced")
    send("ASARM OVER.S", "object saved and synced")
    send("LOARM HELLO.ARM=HELLO.O,PRINT.O,MORE.O", "executable and map synced")
    send("HELLO DAVID", "Hello, DAVID")
    send("HELLO E", "Hello, E")
    send("LOARM MIXED.ARM=HELLO.O,PRINT.O,HOSTMORE.O", "executable and map synced")
    send("MIXED DAVID", "Hello, DAVID")
    send("LOARM C:BAD.ARM=HELLO.O", "tool_puts: LOARM: undefined symbol")
    send("LOARM HELLO.ARM=HELLO.O,HELLO.O", "_start: LOARM: duplicate symbol")
    send("HELLO DAVID", "Hello, DAVID")
    send("LOARM C:BAD.ARM=HELLO.O,PRINT.O,MORE.O,HUGE.O", "overlap transient stack")
    send("LOARM C:BAD.ARM=HELLO.O,FAR.O", "A32 branch relocation out of range")
    send("LOARM C:BAD.ARM=HELLO.O,HARD.O", "unsupported ARM calling convention")
    send("LOARM C:BAD.ARM=HELLO.O,PRINT.O,MORE.O,THUMBCOD.O", "unsupported Thumb")
    send("ARARM R LIBTEST.A PRINT.O UNUSED.O", "archive synced")
    send("ARARM R LIBMORE.A MORE.O", "archive synced")
    send("ARARM T LIBTEST.A", "PRINT.O\r\nUNUSED.O")
    send("ARARM R LIBTEST.A PRINT.O", "archive synced")
    send("ARARM R FIRST.A PRINT.O UNUSED.O", "archive synced")
    send("ARARM X LIBTEST.A C:PRINT.O C:UNUSED.O", "A>")
    send("ARARM X LIBTEST.A C:PRINT.O", "overwrite an existing file")
    send("LOARM LIBRUN.ARM=HELLO.O,LIBMORE.A,LIBTEST.A", "executable and map synced")
    send("LIBRUN DAVID", "Hello, DAVID")
    send("LOARM HOSTRUN.ARM=HELLO.O,LIBMORE.A,HOST.A", "executable and map synced")
    send("HOSTRUN E", "Hello, E")
    send("ARARM X HOST.A C:UNUSED.O", "overwrite an existing file")
    send("ARARM X HOST.A B:PRINT.O B:UNUSED.O", "A>")
    send("ARARM T BROKEN.A", "invalid archive member header")
    send("ARARM R BROKEN.A PRINT.O", "invalid archive member header")
    send("ARARM R LIBTEST.A ABSENT.O", "input file not found")
    send("ARARM R D:LOCKED.A PRINT.O", "read-only")
    send("ARARM D LIBTEST.A MISSING.O", "member not found")
    send("ARARM D LIBTEST.A UNUSED.O", "archive synced")
    send("ARARM T LIBTEST.A", "PRINT.O")
    send("SYNC", "media synced")


def extract(work, drive, name):
    local = work / f"{drive}-{name}"
    local.unlink(missing_ok=True)
    tool("cpmcp", "-f", FORMAT, work / f"{drive}.dsk", f"0:{name}", local, cwd=work)
    return local.read_bytes()


def elf_bytes(records):
    # Both assemblers place the section table last in these fixtures.
    end = int.from_bytes(records[32:36], "little") + 40 * int.from_bytes(records[48:50], "little")
    return records[:end]


def elf_metadata(obj):
    sections, symbols, relocations = {}, {}, []
    output = arm("readelf", "-SWsr", obj).decode().splitlines()
    for line in output:
        section = re.match(r"\s*\[\s*(\d+)\]\s+(\.\S+)\s+(.*)", line)
        if section:
            index, name, fields = section.groups()
            columns = fields.split()
            sections[index] = (name, int(columns[3], 16), int(columns[-1]))
        fields = line.split()
        if len(fields) == 8 and fields[0].endswith(":") and fields[4] in ("GLOBAL", "WEAK"):
            _, value, size, kind, bind, _, index, name = fields
            symbols[name] = (int(value, 16), int(size), kind, bind,
                             sections.get(index, (index,))[0])
        if len(fields) >= 5 and fields[2].startswith("R_ARM_"):
            relocations.append((fields[0], fields[2], fields[3], fields[4]))
    payload = {name: (size, align) for name, size, align in sections.values()
               if name in (".text", ".rodata", ".data", ".bss") and size}
    return payload, symbols, relocations


def archive_bytes(records):
    end = 8
    while end < len(records):
        if records[end] == 26:
            break
        length = int(records[end + 48:end + 58])
        end += 60 + length + (length & 1)
    assert records == record_data(records[:end])
    return records[:end]


def check_host(work):
    native = {}
    for name in ("HELLO", "PRINT", "MORE", "UNUSED"):
        records = extract(work, "A", f"{name}.O")
        obj = work / f"native-{name}.o"
        obj.write_bytes(elf_bytes(records))
        assert records == record_data(obj.read_bytes())
        for section in (".text", ".rodata", ".data"):
            original, rebuilt = work / "gnu-section", work / "native-section"
            gnu = work / f"{name.lower()}.o"
            if section.encode() not in arm("readelf", "-SW", gnu):
                continue
            for input_file, output in ((gnu, original), (obj, rebuilt)):
                arm("objcopy", "-O", "binary", "-j", section, input_file, output)
            if original.read_bytes() != rebuilt.read_bytes():
                raise ValueError(f"{name} {section} machine/data bytes differ from GNU")
        symbols = arm("readelf", "-WsrA", obj)
        (Path("build") / f"toolchain-{name.lower()}-readelf.log").write_bytes(symbols)
        (Path("build") / f"toolchain-{name.lower()}-objdump.log").write_bytes(arm("objdump", "-dr", obj))
        expected = elf_metadata(work / f"{name.lower()}.o")
        actual = elf_metadata(obj)
        if actual != expected:
            raise ValueError(f"{name}: ELF sections, symbols or relocations differ: {actual!r} != {expected!r}")
        native[name] = obj
    arm("ld", "-r", "-o", work / "combined.o", native["HELLO"], native["PRINT"], work / "more.o")
    final = work / "host-linked.elf"
    arm("ld", "--defsym=__bss_end=_end", "-Ttext=0x400118", "-e", "_start",
        "-o", final, native["HELLO"], native["PRINT"], work / "more.o")
    assert b"_start" in arm("readelf", "-sW", final)

    for filename, listing in (("FIRST.A", b"PRINT.O\nUNUSED.O\n"), ("LIBTEST.A", b"PRINT.O\n")):
        ar = work / filename
        records = extract(work, "A", filename)
        ar.write_bytes(archive_bytes(records))
        assert arm("ar", "t", ar) == listing
        assert b"tool_puts in PRINT.O" in arm("nm", "-s", ar)
        assert arm("ar", "p", ar, "PRINT.O") == native["PRINT"].read_bytes()
        if b"UNUSED" in listing:
            assert arm("ar", "p", ar, "UNUSED.O") == native["UNUSED"].read_bytes()
    assert extract(work, "C", "PRINT.O") == record_data(native["PRINT"].read_bytes())
    assert extract(work, "C", "UNUSED.O") == record_data(native["UNUSED"].read_bytes())
    assert extract(work, "B", "PRINT.O") == record_data((work / "print.o").read_bytes())
    assert extract(work, "B", "UNUSED.O") == record_data((work / "unused.o").read_bytes())
    assert extract(work, "A", "BROKEN.A") == record_data(b"!<arch>\n" + b"x" * 60)
    for name in ("LIBRUN", "HOSTRUN"):
        listing = extract(work, "A", f"{name}.MAP")
        assert b"LIBMORE.A(MORE.O)" in listing and b"UNUSED" not in listing.upper()
        assert b"BSS " in listing and b"STACK 013FC000" in listing
    expected = extract(work, "A", "HELLO.ARM")
    for name in ("LIBRUN.ARM", "HOSTRUN.ARM", "MIXED.ARM"):
        assert extract(work, "A", name) == expected
    assert all(not name.startswith("BAD.") for name in independent_names(work / "C.dsk"))


def full_rewrite(work, system, archive):
    source = work / "full.dsk"
    files = {"LOCKED.A": archive, "KEEP.ARM": b"original executable",
             "KEEP.MAP": b"original map"}
    available = BLOCKS - DIRECTORY_BLOCKS - len(files)
    files["FILL.BIN"] = bytes(available * BLOCK_BYTES)
    source.write_bytes(image_bytes(files))
    one_free = work / "one-free.dsk"
    one_free.write_bytes(image_bytes({**files, "FILL.BIN": bytes((available - 1) * BLOCK_BYTES)}))
    card = work / "full-card.img"
    make_card(card, {DRIVES["A"]: system, DRIVES["B"]: source, DRIVES["D"]: one_free})

    def attempt(proc, selector, transcript):
        ask(proc, selector, transcript, b"ASARM PRINT.S\r", b"object saved and synced")
        ask(proc, selector, transcript, b"ARARM R B:LOCKED.A PRINT.O\r", b"destination disk is full")
        for name in ("HELLO", "MORE"):
            ask(proc, selector, transcript, f"ASARM {name}.S\r".encode(), b"object saved and synced")
        ask(proc, selector, transcript, b"LOARM D:KEEP.ARM=HELLO.O,PRINT.O,MORE.O\r",
            b"destination disk is full")

    regression("ccp", card=card, log=Path("build/toolchain-full-uart.log"), dialogue=attempt)
    for drive in "BD":
        image = work / f"{drive}.dsk"
        mtools("mcopy", "-o", "-i", card, f"::/DISKS/{DRIVES[drive]}", image)
        assert independent_names(image) == sorted(files)
        for name in ("LOCKED.A", "KEEP.ARM", "KEEP.MAP"):
            assert extract(work, drive, name) == record_data(files[name])


def main():
    validate(BOOT)
    with tempfile.TemporaryDirectory(dir="build") as temp:
        work = Path(temp).resolve()
        (work / "diskdefs").write_text(DISKDEFS)
        system = {**seeds("A"), **host_inputs(work)}
        for name in (*PROGRAMS, "SYNC.ARM"):
            system[name] = (Path("build/apps") / name).read_bytes()
        src = work / "system.dsk"
        src.write_bytes(image_bytes(system))
        images = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
        images[DRIVES["A"]] = src
        card = work / "card.img"
        make_card(card, images)
        mtools("mattrib", "-i", card, "+r", "::/DISKS/DEV.DSK")
        regression("ccp", card=card, log=Path("build/toolchain-uart.log"), dialogue=dialogue)
        for drive, name in DRIVES.items():
            mtools("mcopy", "-i", card, f"::/DISKS/{name}", work / f"{drive}.dsk")
        assert (work / "D.dsk").read_bytes() == images[DRIVES["D"]].read_bytes()
        check_host(work)
        full_rewrite(work, src, system["HOST.A"])
    print("PASS phases 11–13: native assembly, linking, archives and GNU interoperability")


if __name__ == "__main__":
    main()
