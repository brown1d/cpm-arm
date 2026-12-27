# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the installed CP/M-ARM interpreter and real binary saves."""
import os
import re
import subprocess
import tempfile
from pathlib import Path

from disks import (BLOCK_BYTES, BLOCKS, DIRECTORY_BLOCKS, DRIVES, GAMES_IMAGE,
                   GAMES_TERMINAL_INI, OUTPUT, image_bytes, record_data)
from games import games_files, inspect_disk, STORY_ROOT
from qemu import BOOT_END, CCP_PROMPT, read_until, regression
from qemu_ccp import command
from qemu_storage import make_card, mtools

EP = b"\r\nE>"
TITLES = (
    ("ZORK1", b"West of House", b"north", b"North of House"),
    ("ZORK2", b"Inside the Barrow", b"south", b"Narrow Tunnel"),
)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def at_game(proc, selector, transcript, text, expected=b"", prompt=b">"):
    if prompt == b">":
        start = len(transcript)
        proc.stdin.write(text + b"\r")

        def ready(seen):
            data = seen[start:]
            return bool(data) and (data.endswith(b">") or
                                   re.search(rb">\r\n\[[^\r\n]*\]\r\n\Z", data))

        read_until(proc, selector, transcript, ready)
        output = bytes(transcript[start:])
        require(ready(transcript), f"{text!r} did not reach the game prompt: {output!r}")
        require(not output.endswith(EP), f"{text!r} exited the interpreter")
    else:
        output = command(proc, selector, transcript, text + b"\r", prompt)
    require(expected in output, f"{text!r}: expected {expected!r}, got {output!r}")
    return output


def enter(proc, selector, transcript, title, expected, *, plain=True):
    text = f"FROTZ {title}.Z3" + (" PLAIN" if plain else "")
    return at_game(proc, selector, transcript, text.encode(), expected)


def quit_game(proc, selector, transcript):
    at_game(proc, selector, transcript, b"quit\ryes", b"", EP)


def diagnostic_story():
    data = bytearray(832)
    data[0] = 3
    for offset, value in {4: 800, 6: 800, 8: 770, 10: 64, 12: 126, 14: 800,
                          24: 832 - 192, 26: len(data) // 2}.items():
        data[offset:offset + 2] = value.to_bytes(2, "big")
    data[18:24] = b"261226"
    data[770:774] = bytes((0, 4, 0, 0))
    text = [ord(c) - 91 if c != " " else 0 for c in "native diagnostic"]
    while len(text) % 3:
        text.append(5)
    data[800] = 0xb2
    cursor = 801
    for i in range(0, len(text), 3):
        word = text[i] * 1024 + text[i + 1] * 32 + text[i + 2]
        if i + 3 == len(text):
            word |= 32768
        data[cursor:cursor + 2] = word.to_bytes(2, "big")
        cursor += 2
    data[cursor:cursor + 2] = b"\xbb\xba"
    data[28:30] = (sum(data[64:]) & 65535).to_bytes(2, "big")
    return bytes(data)


def check_installed(proc, selector, transcript, *, restoring=False):
    command(proc, selector, transcript, b"E:\r", EP)
    for title, opening, move, location in TITLES:
        enter(proc, selector, transcript, title, opening)
        if restoring:
            at_game(proc, selector, transcript, b"restore", b"Ok.")
            at_game(proc, selector, transcript, b"look", location)
        else:
            at_game(proc, selector, transcript, move, location)
            at_game(proc, selector, transcript, b"save", b"Save synced")
        quit_game(proc, selector, transcript)
    command(proc, selector, transcript, b"A:\r", CCP_PROMPT)


def verify_saves(original, saved):
    for name, data in original.items():
        require(saved.get(name) == data, f"game payload changed: {name}")
    require(set(saved) == set(original) | {"ZORK1.SAV", "ZORK2.SAV"},
            "unexpected saves or temporary files")
    for title, *_ in TITLES:
        save = saved[f"{title}.SAV"]
        logical = int.from_bytes(save[4:8], "big") + 8
        story = original[title + ".Z3"]
        require(save.startswith(b"FORM") and save[8:16] == b"IFZSIFhd" and
                save[20:30] == story[2:4] + story[18:24] + story[28:30] and
                logical <= len(save) < logical + 128, f"{title}: invalid Quetzal records")


def test_games(work):
    base = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
    payloads = games_files()
    config = work / "CPM.INI"
    config.write_text(GAMES_TERMINAL_INI, encoding="ascii")

    def card_for(name, files):
        disk = work / f"{name}.dsk"
        disk.write_bytes(image_bytes(files))
        card = work / f"{name}.img"
        make_card(card, {**base, GAMES_IMAGE: disk}, config=config)
        return card

    def boot(case, card, dialogue):
        def run(proc, selector, transcript):
            command(proc, selector, transcript, b"E:\r", EP)
            dialogue(proc, selector, transcript)
            require(transcript.count(BOOT_END) == 1, "unexpected boot during the game")
        regression("ccp", card=card, log=Path("build") / f"games-{case}-uart.log", dialogue=run)

    def extracted(card, name):
        target = work / name
        mtools("mcopy", "-i", card, f"::/DISKS/{GAMES_IMAGE}", target)
        return inspect_disk(target)

    card = card_for("play", payloads)
    for title, opening, move, location in TITLES:
        def save(proc, selector, transcript):
            enter(proc, selector, transcript, title, opening)
            at_game(proc, selector, transcript, move + b"x\x08", location)
            at_game(proc, selector, transcript, b"save", b"Save synced")
            at_game(proc, selector, transcript, b"save", b"Replace E:", b"? ")
            at_game(proc, selector, transcript, b"n")
            at_game(proc, selector, transcript, b"save", b"Replace E:", b"? ")
            at_game(proc, selector, transcript, b"y", b"Save synced")
            at_game(proc, selector, transcript, b"restart", b"Do you wish to restart?")
            at_game(proc, selector, transcript, b"yes", opening)
            at_game(proc, selector, transcript, b"restore", b"Ok.")
            at_game(proc, selector, transcript, b"look", location)
            quit_game(proc, selector, transcript)
        boot(title.lower() + "-save", card, save)

        def restore(proc, selector, transcript):
            enter(proc, selector, transcript, title, opening)
            at_game(proc, selector, transcript, b"restore", b"Ok.")
            at_game(proc, selector, transcript, b"look", location)
            quit_game(proc, selector, transcript)
            command(proc, selector, transcript, b"\x03", EP)
        boot(title.lower() + "-cold", card, restore)

        reference = os.environ.get("FROTZ_REFERENCE")
        if reference:
            result = subprocess.run([reference, "-q", "-p", "-s", "12345",
                                     (STORY_ROOT / f"{title}.Z3").resolve()],
                                    input=move + b"\nlook\nquit\nyes\n",
                                    stdout=subprocess.PIPE, check=True, timeout=10).stdout
            require(opening in result and location in result, f"{title}: host reference differs")
            Path(f"build/games-{title.lower()}-host.log").write_bytes(result)

    saves = extracted(card, "saved.dsk")
    verify_saves({name: record_data(data) for name, data in payloads.items()}, saves)
    for name, image in base.items():
        target = work / name
        mtools("mcopy", "-i", card, f"::/DISKS/{name}", target)
        require(target.read_bytes() == image.read_bytes(), f"{name} changed during the games")

    corrupt = bytearray(payloads["ZORK1.Z3"])
    corrupt[-1] ^= 1
    broken = {
        "BAD.Z3": bytes(corrupt), "DIAG.Z3": diagnostic_story(),
        "ZORK1.SAV": saves["ZORK2.SAV"], "ZORK2.SAV": saves["ZORK2.SAV"][:128],
    }
    bad_card = card_for("invalid", {**payloads, **broken})
    def invalid(proc, selector, transcript):
        at_game(proc, selector, transcript, b"FROTZ BAD.Z3", b"checksum mismatch", EP)
        at_game(proc, selector, transcript, b"FROTZ DIAG.Z3 PLAIN", b"native diagnostic", EP)
        for title, opening, _, _ in TITLES:
            enter(proc, selector, transcript, title, opening)
            at_game(proc, selector, transcript, b"restore", b"Invalid save")
            at_game(proc, selector, transcript, b"look", opening)
            quit_game(proc, selector, transcript)
    boot("invalid", bad_card, invalid)

    files = {name: data for name, data in payloads.items()}
    files["ZORK1.SAV"] = saves["ZORK1.SAV"]
    ro_card = card_for("read-only", files)
    mtools("mattrib", "-i", ro_card, "+r", f"::/DISKS/{GAMES_IMAGE}")
    occupied = sum((len(data) + BLOCK_BYTES - 1) // BLOCK_BYTES for data in files.values())
    full_card = card_for("full", {**files, "FILL.BIN": bytes((BLOCKS - DIRECTORY_BLOCKS - occupied) * BLOCK_BYTES)})

    def failed_save(proc, selector, transcript):
        title, opening, _, location = TITLES[0]
        enter(proc, selector, transcript, title, opening)
        at_game(proc, selector, transcript, b"restore", b"Ok.")
        at_game(proc, selector, transcript, b"look", location)
        at_game(proc, selector, transcript, b"save", b"Replace E:", b"? ")
        result = at_game(proc, selector, transcript, b"y")
        require(b"Save synced" not in result and b"save" in result.lower(),
                f"failed write did not return a save diagnostic: {result!r}")
        quit_game(proc, selector, transcript)

    for case, failed_card in (("read-only", ro_card), ("full", full_card)):
        boot(case, failed_card, failed_save)
        recovered = extracted(failed_card, f"{case}-readback.dsk")
        require(recovered["ZORK1.SAV"] == saves["ZORK1.SAV"] and
                not any(name.endswith(".$$$") for name in recovered),
                "failed replacement changed the existing save or left staging files")

    for cols, rows in ((80, 24), (40, 20), (80, 25)):
        config.write_text(GAMES_TERMINAL_INI.replace("columns=80", f"columns={cols}")
                          .replace("rows=25", f"rows={rows}"), encoding="ascii")
        video_card = card_for(f"video-{cols}x{rows}", payloads)

        def video(proc, selector, transcript):
            start = len(transcript)
            proc.stdin.write(b"FROTZ ZORK1.Z3\r")
            read_until(proc, selector, transcript, lambda data: b"\0338" in data[start:] and
                       (b"Score:" in data[start:] or b"S:" in data[start:]))
            output = bytes(transcript[start:])
            require(f"\033[2;{rows}r".encode() in output and b"\033[1;1H\033[7m" in output and
                    (b"Score:" in output or b"S:" in output), f"invalid ANSI status line: {output!r}")
            command(proc, selector, transcript, b"\x03", EP)
        boot(f"video-{cols}x{rows}", video_card, video)

    print("PASS native Games play, restore, read-only/full disk, story checks and ANSI status geometry")


if __name__ == "__main__":
    try:
        with tempfile.TemporaryDirectory(dir="build") as tmp:
            test_games(Path(tmp))
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
