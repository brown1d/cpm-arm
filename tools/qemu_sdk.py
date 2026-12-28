# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the shared GNU/native SDK and the native compile/link/run pipeline."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

from disks import BLOCKS, BLOCK_BYTES, DIRECTORY_BLOCKS, DISKDEFS, DRIVES, FORMAT, OUTPUT
from disks import image_bytes, record_data, seeds
from qemu import CCP_PROMPT, read_until, regression
from qemu_extra_utilities import ask
from qemu_storage import make_card, mtools
from sdk import native_runtime_sources, RUNTIME_C

SDK = Path("build/sdk").resolve()
CROSS = Path("build/sdk-test").resolve()
APPS = ("CC", "ASARM", "LOARM", "ARARM", "SIZEARM", "SYNC")


def run(*args, **kwargs):
    return subprocess.check_output(args, **kwargs)


def regular(work, files, dialogue, label, *, extra=None, read_only=False):
    work.mkdir()
    (work / "diskdefs").write_text(DISKDEFS)
    system = work / DRIVES["A"]
    system.write_bytes(image_bytes({**seeds("A"), **files}))
    images = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    images[DRIVES["A"]] = system
    if extra is not None:
        disk_d = work / DRIVES["D"]
        disk_d.write_bytes(image_bytes(extra))
        images[DRIVES["D"]] = disk_d
    card = work / "card.img"
    make_card(card, images)
    if read_only:
        mtools("mattrib", "-i", card, "+r", "::/DISKS/DEV.DSK")
    regression("ccp", card=card, log=Path(f"build/sdk-{label}-uart.log"), dialogue=dialogue)
    for drive in "ACD":
        mtools("mcopy", "-i", card, f"::/DISKS/{DRIVES[drive]}", work / f"{drive}.dsk")
    return card


def extract(work, drive, name):
    output = work / f"{drive}-{name}"
    output.unlink(missing_ok=True)
    run("cpmcp", "-f", FORMAT, work / f"{drive}.dsk", f"0:{name}", output, cwd=work)
    return output


def elf_exact(path):
    data = path.read_bytes()
    offset = int.from_bytes(data[32:36], "little")
    count = int.from_bytes(data[48:50], "little")
    logical = offset + count * 40
    assert data == record_data(data[:logical])
    path.write_bytes(data[:logical])
    return path


def parity_reference(work):
    binary = work / "host-parity"
    compiler = shlex.split(os.environ.get("HOSTCC", "cc"))
    run(*compiler, "-std=c11", "-fno-builtin", "-Wall", "-Wextra", "-Werror",
        "tests/sdk/parity.c", "-o", binary)
    host = run(binary, cwd=work, stderr=subprocess.STDOUT, timeout=30)
    Path("build/sdk-host-parity.log").write_bytes(host)
    references = [host]
    reference = os.environ.get("CPM_GLIBC_REFERENCE")
    if reference:
        glibc = Path(reference).read_bytes()
        if b"REFERENCE glibc" not in glibc.splitlines() or b"PARITY OK" not in glibc.splitlines():
            raise ValueError("Expected a complete glibc transcript from tests/sdk/parity.c")
        references.append(glibc)
    return references


def check_parity(output, references):
    for reference in references:
        prefixes = (b"PARITY ",)
        if b"REFERENCE glibc" in reference.splitlines():
            prefixes += (b"ERRTEXT ",)
        expected = [line for line in reference.splitlines() if line.startswith(prefixes)]
        actual = [line for line in output.splitlines() if line.startswith(prefixes)]
        if actual != expected:
            raise ValueError(f"CLIB parity mismatch: expected {expected!r}; got {actual!r}")


def check_console_scan(proc, selector, uart):
    ask(proc, selector, uart, b"PARITY SCANSTD\r-3.5 4.25 DONE\r",
        b"-3.5 4.25 DONE\r\nConsole read -3.5 4.25 DONE")

    def expect(data):
        start = len(uart)
        read_until(proc, selector, uart, lambda seen: data in seen[start:], timeout=15)
        if data not in uart[start:]:
            raise ValueError(f"Console scan expected {data!r}, got {bytes(uart[start:])!r}")

    proc.stdin.write(b"PARITY TEMP\r")
    expect(b"Enter temperature in C: ")
    proc.stdin.write(b"100")
    expect(b"100")
    proc.stdin.write(b"\r")
    expect(b"\r\nTemperature in F: 212.000000\r\n\r\nA>")
    ask(proc, selector, uart, b"PARITY TEMP\r10x\x080\r",
        b"10x\b \b0\r\nTemperature in F: 212.000000", prompt=CCP_PROMPT)
    ask(proc, selector, uart, b"PARITY TEMP\rno\r",
        b"no\r\nInvalid temperature", prompt=CCP_PROMPT)


def native_dialogue(proc, selector, uart, references):
    def send(command, expected):
        return ask(proc, selector, uart, command.encode() + b"\r", expected.encode(), timeout=70)

    send("GCCSDK DAVID", "SDK DAVID 7")
    send("LOARM GNUNAT.ARM=CRT0.O,GSAMPLE.O,GHELPER.O,CLIB.A", "executable and map synced")
    send("GNUNAT DAVID", "SDK DAVID 7")
    send("CC -V", "TinyCC 0.9.27")
    send("CC -C SAMPLE.C", "SAMPLE.O saved and synced")
    send("CC -C HELPER.C", "HELPER.O saved and synced")
    send("CC -C BAD.C -O SAMPLE.O", "error:")
    send("CC -C MISS.C -O SAMPLE.O", "not found")
    send("CC -C HUGE.C -O SAMPLE.O", "memory full")
    send("CC -C SAMPLE.C -O", "Use CC")
    send("CC -C SAMPLE.C -O D:SAMPLE.O", "Read-only file system")
    send("ASARM CRT0.S NCRT0.O", "object saved and synced")
    send("ASARM NATIVE.S", "object saved and synced")
    send("CC -C STRINGS.C C", "Use CC")
    send("CC -C STRINGS.C", "STRINGS.O saved and synced")
    send("ARARM R LOCAL.A STRINGS.O NATIVE.O", "archive synced")
    send("LOARM NATIVE.ARM=NCRT0.O,SAMPLE.O,HELPER.O,LOCAL.A,CLIB.A", "executable and map synced")
    send("NATIVE DAVID", "SDK DAVID 7")
    send("LOARM MIXED.ARM=NCRT0.O,SAMPLE.O,GHELPER.O,LOCAL.A,CLIB.A", "executable and map synced")
    send("MIXED DAVID", "SDK DAVID 7")
    send("CC -C STREAMS.C", "STREAMS.O saved and synced")
    send("LOARM STREAMS.ARM=CRT0.O,STREAMS.O,CLIB.A", "executable and map synced")
    send("STREAMS", "SDK record boundaries and stdio checks OK")
    send("CC -C CLIBTEST.C", "CLIBTEST.O saved and synced")
    send("LOARM CLIBTEST.ARM=CRT0.O,CLIBTEST.O,CLIB.A", "executable and map synced")
    send("CLIBTEST", "SDK numeric, string, heap and format tests OK")
    send("CC -C STARTUP.C", "STARTUP.O saved and synced")
    send("LOARM STARTUP.ARM=CRT0.O,STARTUP.O,CLIB.A", "executable and map synced")
    send('STARTUP "TWO WORDS" "" END', "SDK startup and quoted arguments OK")
    send("STARTUP LIMIT" + " A" * 32, "SDK argument limit OK")
    send("ASARM PREINIT.S", "object saved and synced")
    send("LOARM PREINIT.ARM=PREINIT.O,STARTUP.O,CLIB.A", "executable and map synced")
    send("PREINIT PREINIT", "SDK pre-start I/O checks OK")
    send("CC -C PARITY.C", "PARITY.O saved and synced")
    send("LOARM PARITY.ARM=CRT0.O,PARITY.O,CLIB.A", "executable and map synced")
    check_parity(send("PARITY", "PARITY OK"), references)
    check_console_scan(proc, selector, uart)
    names = []
    for source in RUNTIME_C:
        target = "C:" + source[:-2] + ".O"
        send(f"CC -C {source} -O {target}", f"{target} saved and synced")
        names.append(target)
    members = ["AEABI.O", *reversed(names)]
    for start in range(0, len(members), 6):
        send("ARARM R C:REBUILD.A " + " ".join(members[start:start + 6]), "archive synced")
    send("LOARM REBUILD.ARM=NCRT0.O,SAMPLE.O,HELPER.O,C:REBUILD.A", "executable and map synced")
    send("REBUILD DAVID", "SDK DAVID 7")
    send("LOARM CLIBTEST.ARM=NCRT0.O,CLIBTEST.O,C:REBUILD.A", "executable and map synced")
    send("CLIBTEST", "SDK numeric, string, heap and format tests OK")
    send("LOARM STREAMS.ARM=NCRT0.O,STREAMS.O,C:REBUILD.A", "executable and map synced")
    send("STREAMS", "SDK record boundaries and stdio checks OK")
    send("LOARM STARTUP.ARM=NCRT0.O,STARTUP.O,C:REBUILD.A", "executable and map synced")
    send('STARTUP "TWO WORDS" "" END', "SDK startup and quoted arguments OK")
    send("LOARM PREINIT.ARM=PREINIT.O,STARTUP.O,C:REBUILD.A", "executable and map synced")
    send("PREINIT PREINIT", "SDK pre-start I/O checks OK")
    send("LOARM PARITY.ARM=NCRT0.O,PARITY.O,C:REBUILD.A", "executable and map synced")
    check_parity(send("PARITY", "PARITY OK"), references)
    check_console_scan(proc, selector, uart)
    send("SYNC", "media synced")


def check_archive(path, exact_objects):
    records = path.read_bytes()
    end = 8
    while end < len(records) and records[end] != 26:
        size = int(records[end + 48:end + 58])
        end += 60 + size + (size & 1)
    assert records == record_data(records[:end])
    path.write_bytes(records[:end])
    for obj, original in exact_objects.items():
        assert run("arm-none-eabi-ar", "p", path, obj) == original.read_bytes()


def main():
    with tempfile.TemporaryDirectory(dir="build") as temp:
        work = Path(temp).resolve()
        references = parity_reference(work)
        files = {f"{name}.ARM": Path(f"build/apps/{name}.ARM").read_bytes() for name in APPS}
        files.update(native_runtime_sources())
        files["AEABI.O"] = (SDK / "aeabi.o").read_bytes()
        for name in ("CRT0.O", "CLIB.A"):
            files[name] = (SDK / name).read_bytes()
        for header in (SDK / "include").glob("*.h"):
            files[header.name.upper()] = header.read_bytes()
        names = {"SAMPLE.C": "sample.c", "HELPER.C": "HELPER.C", "DEMO.H": "DEMO.H",
                 "CRT0.S": "CRT0.S", "STRINGS.C": "strings.c"}
        files.update({name: (Path("sdk") / file).read_bytes() for name, file in names.items()})
        files.update({"GCCSDK.ARM": (CROSS / "SAMPLE.ARM").read_bytes(),
                      "GSAMPLE.O": (CROSS / "SAMPLE.O").read_bytes(),
                      "GHELPER.O": (CROSS / "HELPER.O").read_bytes(),
                      "BAD.C": b"int main( {\n",
                      "HUGE.C": b"unsigned char huge[20000000] = { 1 };\n",
                      "MISS.C": b'#include "ABSENT.H"\n',
                      "STREAMS.C": Path("tests/sdk/streams.c").read_bytes(),
                      "CLIBTEST.C": Path("tests/sdk/clib.c").read_bytes(),
                      "STARTUP.C": Path("tests/sdk/startup.c").read_bytes(),
                      "PREINIT.S": Path("tests/sdk/preinit.s").read_bytes(),
                      "PARITY.C": Path("tests/sdk/parity.c").read_bytes(),
                      "STAGED.$$$": b"keep\r\n",
                      "NATIVE.S": b".global native_marker\n.text\nnative_marker: bx lr\n"})
        for name in ("LINSDK", "CTNSDK"):
            candidate = Path("build") / name.lower() / "SAMPLE.ARM"
            if candidate.exists():
                files[f"{name}.ARM"] = candidate.read_bytes()
        native = work / "native"
        def exercise(proc, selector, uart):
            native_dialogue(proc, selector, uart, references)
            for name in ("LINSDK", "CTNSDK"):
                if f"{name}.ARM" in files:
                    ask(proc, selector, uart, f"{name} DAVID\r".encode(), b"SDK DAVID 7", timeout=70)
        card = regular(native, files, exercise, "native", read_only=True)

        def cold(proc, selector, uart):
            ask(proc, selector, uart, b"NATIVE DAVID\r", b"SDK DAVID 7")
        regression("ccp", card=card, log=Path("build/sdk-cold-uart.log"), dialogue=cold)
        assert extract(native, "C", "SDK.TXT").read_bytes() == record_data(b"DAVID 7\r\n")
        records = bytearray(i & 255 for i in range(260))
        records[127] = 0x91
        assert extract(native, "C", "BYTES.DAT").read_bytes() == record_data(records)
        assert b"heap " in Path("build/sdk-native-uart.log").read_bytes()

        objects = {name: elf_exact(extract(native, "A", name)) for name in
                   ("SAMPLE.O", "HELPER.O", "NCRT0.O", "STRINGS.O", "NATIVE.O")}
        archive = extract(native, "A", "LOCAL.A")
        check_archive(archive, {name: objects[name] for name in ("STRINGS.O", "NATIVE.O")})
        rebuilt_archive = extract(native, "C", "REBUILD.A")
        check_archive(rebuilt_archive, {
            name: elf_exact(extract(native, "C", name))
            for name in (source[:-2] + ".O" for source in RUNTIME_C)
        })
        executables = {}
        for command, libraries in (("GNULINK", [archive, SDK / "CLIB.A"]),
                                   ("GNURBLD", [rebuilt_archive])):
            elf = work / f"{command}.ELF"
            run("arm-none-eabi-ld", "--no-warn-rwx-segments", "--gc-sections", "-T", SDK / "cpm.ld",
                "-o", elf, SDK / "HEAD.O", objects["NCRT0.O"], objects["SAMPLE.O"], objects["HELPER.O"],
                *libraries)
            assert not run("arm-none-eabi-nm", "-u", elf)
            output = work / f"{command}.ARM"
            run("arm-none-eabi-objcopy", "-O", "binary", "-j", ".image", elf, output)
            executables[output.name] = output.read_bytes()
        reports = run("arm-none-eabi-readelf", "-WhrsA", objects["SAMPLE.O"])
        assert b"Version5 EABI" in reports and re.search(rb"R_ARM_(PC24|CALL)", reports)
        Path("build/sdk-tinycc-readelf.log").write_bytes(reports)
        def gnu(proc, selector, uart):
            for name in executables:
                ask(proc, selector, uart, f"{name[:-4]} DAVID\r".encode(), b"SDK DAVID 7")
        regular(work / "gnu", executables, gnu, "gnu-link")
        assert extract(work / "gnu", "C", "SDK.TXT").read_bytes() == record_data(b"DAVID 7\r\n")

        full = {"KEEP.O": b"prior bytes",
                "FILL.BIN": bytes((BLOCKS - DIRECTORY_BLOCKS - 1) * BLOCK_BYTES)}
        def errors(proc, selector, uart):
            ask(proc, selector, uart, b"CC -C SAMPLE.C -O D:KEEP.O\r", b"No space left on device", timeout=70)
        regular(work / "full", files, errors, "full", extra=full)
        assert extract(work / "full", "D", "KEEP.O").read_bytes() == record_data(full["KEEP.O"])
    print("PASS native TinyCC, shared CLIB, GNU/native linking and staged file errors")


if __name__ == "__main__":
    main()
