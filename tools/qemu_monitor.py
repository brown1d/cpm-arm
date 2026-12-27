# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the resident CCP monitor and persistent network configuration."""
import selectors
import subprocess
import time
from pathlib import Path
import tempfile

from disks import DRIVES, INI, OUTPUT, image_bytes, seeds
from qemu import CCP_PROMPT, qemu_command, regression, verify_boot
from qemu_microemacs import send
from qemu_keyboard import Qmp, read_uart
from qemu_storage import make_card, mtools
from qemu_z80 import monitor_files

PROMPT = b"MON> "


def usb_check(work, card, fixture):
    stick = work / "usb.img"
    with stick.open("xb") as disk:
        disk.truncate(64 * 1024 * 1024)
    mtools("mformat", "-i", stick, "-F", "-c", "1", "::")
    mtools("mcopy", "-i", stick, fixture, "::/")
    log = work / "usb-uart"
    log.touch()
    cmd = [*qemu_command(f"file:{log}"), "-qmp", "stdio", "-device", "usb-kbd",
           "-drive", f"if=sd,format=raw,file={card}",
           "-drive", f"if=none,format=raw,file={stick},id=stick",
           "-device", "usb-storage,drive=stick,id=flash"]
    transcript = bytearray()
    with (subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as proc,
          selectors.DefaultSelector() as selection, log.open("rb", buffering=0) as serial):
        selection.register(proc.stdout, selectors.EVENT_READ)
        try:
            qmp = Qmp(proc, selection)

            def wait(prompt, start):
                read_uart(serial, transcript, lambda data: prompt in data[start:])
                if prompt not in transcript[start:]:
                    raise ValueError(f"expected {prompt!r}: {transcript[start:][-600:]!r}")
                return transcript[start:]

            def key(name, shift=False):
                if shift: qmp.key("shift", True)
                qmp.key(name, True)
                time.sleep(.035)
                qmp.key(name, False)
                if shift: qmp.key("shift", False)
                time.sleep(.035)

            def type_line(text, prompt, marker=b""):
                start = len(transcript)
                for c in text.lower() + "\r":
                    key({" ": "spc", "\r": "ret", ":": "semicolon", "/": "slash",
                         ".": "dot"}.get(c, c), c == ":")
                if marker not in wait(prompt, start):
                    raise ValueError(f"Missing {marker!r} after {text}")

            def pause():
                start = len(transcript)
                qmp.key("ctrl", True)
                qmp.key("alt", True)
                key("pause")
                qmp.key("alt", False)
                qmp.key("ctrl", False)
                wait(PROMPT, start)

            wait(CCP_PROMPT, 0)
            verify_boot(transcript)
            type_line("MON", PROMPT)
            type_line("VOLUMES", PROMPT, b"USB: device present")
            type_line("IMAGES USB:/", PROMPT, b"OTHER.DSK")
            type_line("ATTACH C: USB:/OTHER.DSK", PROMPT, b"Image attached")
            type_line("CONT", CCP_PROMPT)
            type_line("TYPE C:OTHER.TXT", CCP_PROMPT, b"New B disk marker")
            type_line("MON", PROMPT)
            type_line("EJECT USB:", PROMPT, b"Safe to remove USB media")
            type_line("CONT", CCP_PROMPT)
            qmp.command("device_del", {"id": "flash"})
            time.sleep(1)
            qmp.command("blockdev-add", {"driver": "raw", "node-name": "stick2",
                                        "file": {"driver": "file", "filename": str(stick.resolve())}})
            qmp.command("device_add", {"driver": "usb-storage", "drive": "stick2", "id": "flash2"})
            time.sleep(1)
            type_line("MON", PROMPT)
            type_line("ATTACH D: USB:/OTHER.DSK", PROMPT, b"Image attached")
            type_line("CONT", CCP_PROMPT)
            qmp.command("device_del", {"id": "flash2"})
            time.sleep(1)
            type_line("MON", PROMPT)
            type_line("DISKS", PROMPT, b"D: (unmounted)")
            type_line("BOOT", CCP_PROMPT)
            for command, state in (("SPIN", b" ARM"), ("THSPIN", b" Thumb")):
                type_line(command, b"CPU SPIN")
                pause()
                type_line("REGS", PROMPT, b"R4=12345678")
                type_line("REGS", PROMPT, state)
                type_line("CONT", b"\r\n")
                pause()
                type_line("REGS", PROMPT, b"R4=12345678")
                type_line("BOOT", CCP_PROMPT)
            type_line("ZSPIN", b"Z80 CPU SPIN")
            pause()
            type_line("REGS", PROMPT, b"Z80 paused at a service boundary")
            type_line("CONT", b"\r\n")
            pause()
            type_line("BOOT", CCP_PROMPT)
            type_line("ZWAIT", b"Z80 WAITING")
            pause()
            type_line("REGS", PROMPT, b"Z80 paused at a service boundary")
            type_line("CONT", b"\r\n")
            start = len(transcript)
            key("x")
            if b"Z80 INPUT OK" not in wait(CCP_PROMPT, start):
                raise ValueError("Z80 input failed after monitor CONT")
            type_line("DIR", CCP_PROMPT, b"ZWAIT")
            type_line("SPIN REQUEST", PROMPT, b"resident monitor (paused)")
            type_line("BOOT", CCP_PROMPT)
        finally:
            proc.terminate()
            proc.wait(timeout=5)
            Path("build/monitor-usb-uart.log").write_bytes(transcript)
    print("PASS QEMU USB FAT32 attach/eject and ARM/Thumb/Z80 break and continue")


def main():
    images = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    with tempfile.TemporaryDirectory(dir="build") as tmp:
        work = Path(tmp)
        system = work / DRIVES["A"]
        applications = {"SPIN.ARM": "spin", "THSPIN.ARM": "thumbspin", "NETPROBE.ARM": "netprobe"}
        system.write_bytes(image_bytes({**seeds("A"), **monitor_files(), **{
            name: Path(f"build/monitor/{src}.ARM").read_bytes() for name, src in applications.items()
        }}))
        images[DRIVES["A"]] = system
        cfg = work / "CPM.INI"
        cfg.write_text(INI + "\n[network]\ninterface=ethernet\n[aux]\ntransport=tcp\n"
                       "host=192.0.2.1\nport=7000\n", encoding="ascii")
        card = work / "card.img"
        make_card(card, images, config=cfg)
        other = work / "OTHER.DSK"
        other.write_bytes(image_bytes({"OTHER.TXT": b"New B disk marker\r\n"}))
        mtools("mcopy", "-i", card, other, "::/DISKS/")

        def dialogue(proc, selector, transcript):
            def run(command, expected, prompt=PROMPT):
                result = send(proc, selector, transcript, command + b"\r", prompt)
                if expected not in result:
                    raise ValueError(f"{command!r} expected {expected!r}, got {result!r}")
                return result

            run(b"NETPROBE", b"CP/M CLOCK PASS", CCP_PROMPT)
            run(b"MON", b"CP/M resident monitor")
            for command, examples in (
                (b"HELP", (b"MEM 00400100 20", b"IMAGES SD:/DISKS", b"ATTACH C: USB:/USER.DSK",
                           b"SWAP B: SD:/DISKS/OTHER.DSK", b"DETACH B:", b"EJECT USB:")),
                (b"NET CONFIG", (b"NET SET ip 192.0.2.40", b"NET SET ntp_server time.example.net",
                                 b"NET SET ssid \"Workshop Network\"", b"AUX TCP CONNECT 192.0.2.10 7000")),
            ):
                listing = run(command, examples[0]).splitlines()
                command_columns = [line.split(b"  ", 1)[0] for line in listing]
                if any(item not in command_columns for item in examples) or any(len(line) >= 40 for line in listing):
                    raise ValueError(f"{command!r} examples not on separate narrow lines: {listing!r}")
            run(b"DISKS", b"B: SD:/DISKS/APPS.DSK RW")
            run(b"NET STATUS", b"NET ethernet dhcp")
            run(b"AUX STATUS", b"CTS=0 RTS=0")
            run(b"MEM 0 10", b"MEM requires TPA")
            run(b"MEM 00400000 4", b"00400000")
            run(b"DETACH A:", b"Detach failed")
            run(b"SWAP B: SD:/DISKS/SYSTEM.DSK", b"Attach failed")
            run(b"SWAP B: SD:/DISKS/OTHER.DSK", b"Image attached")
            run(b"NET SET interface off", b"Setting staged")
            run(b"AUX OFF", b"AUX route selected")
            run(b"NET APPLY", b"Network configuration applied")
            run(b"NET SAVE", b"CPM.INI saved")
            run(b"CONT", b"", CCP_PROMPT)
            run(b"TYPE B:OTHER.TXT", b"New B disk marker", CCP_PROMPT)

        regression("ccp", card=card, log=Path("build/monitor-uart.log"), dialogue=dialogue)

        def cold(proc, selector, transcript):
            send(proc, selector, transcript, b"MON\r", PROMPT)
            for command, marker in ((b"NET STATUS", b"NET off"), (b"AUX STATUS", b"AUX off")):
                result = send(proc, selector, transcript, command + b"\r", PROMPT)
                if marker not in result:
                    raise ValueError(f"Saved profile failed: {result!r}")
            send(proc, selector, transcript, b"CONT\r", CCP_PROMPT)

        regression("ccp", card=card, log=Path("build/monitor-cold-uart.log"), dialogue=cold)
        usb_check(work, card, other)
    print("PASS resident CCP monitor, safe SD swap, offline startup and persisted network profile")


if __name__ == "__main__":
    main()
