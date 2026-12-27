# SPDX-License-Identifier: GPL-3.0-or-later
"""Build and independently verify the optional CP/M-ARM Games image."""
import hashlib
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

from disks import DISKDEFS, FORMAT, GAMES_IMAGE, IMAGE_BYTES, image_bytes, publish, record_data

BUILD = Path("build/frotz")
FROTZ = Path("vendor/frotz-2.55.tar.gz")
FROTZ_SHA = "e3d6912ff94bca724759fe59aa222c1ee23aa4d35ffa15a0b40f72f97887d871"
STORY_ROOT = Path("vendor/games")
HITCH_RELEASES = {(47, b"840914"), (56, b"841221"), (58, b"851002"), (59, b"851108")}
STORIES = {
    "ZORK1.Z3": (86742, 0xef9d, "bb0c4775a2332afbaf0bb741fa42f439eff5dd2d7ee4fde74289ca5eaadbc7fa"),
    "ZORK2.Z3": (92216, 0x5d33, "ff64d08c473ccfd899a7b5d38dddcd4ae012a49fa057e082639db4a8f6f77b46"),
}
GUIDE = (b"CP/M-ARM Games\r\n\r\nSelect E: and run FROTZ ZORK1.Z3 or FROTZ ZORK2.Z3.\r\n"
         b"Add PLAIN for a serial terminal without ANSI control support.\r\n"
         b"Use SAVE, RESTORE, RESTART and QUIT in the game. Saves are stored on E:.\r\n"
         b"Ctrl-C returns directly to CP/M. Backspace or Delete edits input.\r\n")
NOTICES = (b"Frotz 2.55 is GPL-2.0-or-later. See the Frotz COPYING and AUTHORS notices.\r\n"
           b"Zork I and II code is MIT licensed, Copyright (c) 2025 Microsoft.\r\n"
           b"These story binaries were built from licensed historicalsource sources.\r\n"
           b"See docs/games.md in the local kit for source revisions and hashes.\r\n")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def prepare():
    if digest(FROTZ) != FROTZ_SHA:
        raise ValueError("Frotz archive SHA-256 mismatch")
    BUILD.mkdir(parents=True, exist_ok=True)
    patch = Path("apps/frotz/upstream.patch").resolve()
    with tempfile.TemporaryDirectory(dir=BUILD) as work:
        with tarfile.open(FROTZ) as archive:
            archive.extractall(work, filter="data")
        source = Path(work, "frotz-2.55")
        subprocess.run(["patch", "-s", "-F", "0", "-p1", "-i", patch], cwd=source, check=True)
        common = source / "src/common"
        (common / "defs.h").write_text("""#define MAX_UNDO_SLOTS 500
#define MAX_FILE_NAME 80
#define TEXT_BUFFER_SIZE 512
#define INPUT_BUFFER_SIZE 200
#define STACK_SIZE 1024
#define PATH_MAX 15
#define NO_SOUND
#define NO_GRAPHICS
""", encoding="ascii")
        (common / "hash.h").write_text("/* Frotz 2.55 release archive */\n", encoding="ascii")
        destination = BUILD / source.name
        if destination.exists():
            shutil.rmtree(destination)
        source.rename(destination)
    (BUILD / "source").touch()


def validate_story(name, data):
    length, checksum, expected = STORIES[name]
    if (len(data) != length or data[0] != 3 or data[2:4] != bytes(2) or
            data[18:24] != b"261226" or int.from_bytes(data[26:28], "big") * 2 != length or
            int.from_bytes(data[28:30], "big") != checksum or (sum(data[64:]) & 65535) != checksum or
            hashlib.sha256(data).hexdigest() != expected):
        raise ValueError(f"{name} does not match the pinned source build")
    return data


def story_files():
    return {name: validate_story(name, (STORY_ROOT / name).read_bytes()) for name in STORIES}


def games_files():
    return {"FROTZ.ARM": (BUILD / "FROTZ.ARM").read_bytes(), **story_files(),
            "README.TXT": GUIDE, "NOTICES.TXT": NOTICES}


def games_disk():
    data = image_bytes(games_files())
    tag = hashlib.sha256(data).hexdigest()[:12]
    path = Path("build/games") / f"games-{tag}" / GAMES_IMAGE
    publish(path, data)
    print(f"PASS staged {path}")
    return path


def inspect_disk(image):
    if image.stat().st_size != IMAGE_BYTES:
        raise ValueError(f"wrong image size: {image}")
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        (work / "diskdefs").write_text(DISKDEFS, encoding="ascii")
        names = subprocess.check_output(["cpmls", "-f", FORMAT, image.resolve()], cwd=work, text=True)
        records = {}
        for line in names.splitlines():
            if not line or line == "0:":
                continue
            name = line.upper()
            extracted = work / "file"
            subprocess.run(["cpmcp", "-f", FORMAT, image.resolve(), f"0:{name}", extracted],
                           cwd=work, check=True)
            records[name] = extracted.read_bytes()
            extracted.unlink()
    return records


def check_disk():
    image = games_disk()
    expected = {name: record_data(data) for name, data in games_files().items()}
    if inspect_disk(image) != expected:
        raise ValueError("Games disk does not match the pinned payloads")
    print("PASS independent Games disk record and inventory check")


def import_hitch(story, image):
    data = story.read_bytes()
    if len(data) < 64 or data[0] != 3 or data[1] & 1:
        raise ValueError("supply a version 3 Hitchhiker's story file")
    version = int.from_bytes(data[2:4], "big"), data[18:24]
    length = 2 * int.from_bytes(data[26:28], "big")
    checksum = int.from_bytes(data[28:30], "big")
    if version not in HITCH_RELEASES:
        raise ValueError("the story header does not identify a supported Hitchhiker's release")
    if (not 64 <= length <= len(data) < length + 128 or
            any(byte not in (0, 26) for byte in data[length:]) or
            (sum(data[64:length]) & 65535) != checksum):
        raise ValueError("Hitchhiker's story has an invalid length, padding or checksum")
    if image is None:
        image = games_disk()
    if image.stat().st_size != IMAGE_BYTES:
        raise ValueError("use an 8 MiB CP/M-ARM Games disk")
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        (work / "diskdefs").write_text(DISKDEFS, encoding="ascii")
        disk = work / GAMES_IMAGE
        shutil.copyfile(image, disk)
        command = ["cpmcp", "-f", FORMAT, disk]
        name = "0:HITCH.Z3"
        contents = subprocess.check_output(["cpmls", "-f", FORMAT, disk], cwd=work, text=True)
        user = 0
        names = set()
        for entry in contents.upper().splitlines():
            if entry.endswith(":") and entry[:-1].isdigit():
                user = int(entry[:-1])
            elif user == 0:
                names.add(entry)
        readback = work / "readback.z3"
        if "HITCH.Z3" not in names:
            payload = work / "input.z3"
            payload.write_bytes(record_data(data[:length]))
            subprocess.run([*command, payload, name], cwd=work, check=True)
        subprocess.run([*command, name, readback], cwd=work, check=True)
        imported = readback.read_bytes()
        if (imported[:length] != data[:length] or len(imported) != ((length + 127) & ~127) or
                any(byte not in (0, 26) for byte in imported[length:])):
            raise ValueError("HITCH.Z3 differs on the Games disk; the input disk was preserved")
        output = disk.read_bytes()
    tag = hashlib.sha256(output).hexdigest()[:12]
    dest = Path("build/games") / f"private-{tag}" / GAMES_IMAGE
    publish(dest, output)
    print(f"PASS staged private {dest}")
    return dest


if __name__ == "__main__":
    try:
        actions = {"prepare": prepare, "stories": story_files, "stage": games_disk, "check": check_disk}
        if len(sys.argv) == 2 and sys.argv[1] in actions:
            actions[sys.argv[1]]()
        elif len(sys.argv) in (3, 4) and sys.argv[1] == "hitch" and sys.argv[2]:
            import_hitch(Path(sys.argv[2]), Path(sys.argv[3]) if len(sys.argv) == 4 else None)
        else:
            raise ValueError("expected prepare, stories, stage, check or hitch STORY [GAMES_DISK]")
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
