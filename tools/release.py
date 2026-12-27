# SPDX-License-Identifier: GPL-3.0-or-later
"""Assemble and verify the versioned local Pi kit and source-only distribution."""

import argparse
import hashlib
import json
import re
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

from basic import ARCHIVE as BASIC_ARCHIVE, FILES as BASIC_FILES, LICENSE as BASIC_LICENSE
from basic import basic_files, check_source as check_basic_source
from disks import GAMES_IMAGE, GAMES_TERMINAL_INI, TERMINAL_APPS, TERMINAL_COLOR_DEFAULT, TERMINAL_INI
from disks import DEFAULT_APPS, DEVELOPMENT_APPS, SDK_FILES, DISKDEFS, DRIVES, IMAGE_BYTES, INI, NATIVE_SOURCES, NATIVE_TOOLS
from disks import Z80_DEMOS, image_bytes, native_sources, record_data, seeds
from games import FROTZ, FROTZ_SHA, GUIDE, NOTICES, STORIES, STORY_ROOT
from games import games_files, inspect_disk, story_files, validate_story
from microemacs import ARCHIVE as EDITOR_ARCHIVE, SHA256 as EDITOR_SHA, SOURCE as EDITOR_SOURCE, editor_files
from project import ARCHIVES, BOOT, FIRMWARE, FW, GCC_VERSION, IMAGE, build_id, digest
from project import require, validate, validate_boot_files

RELEASES = Path("build/releases")
APPS = (*DEFAULT_APPS, "ABITEST.ARM")
PHASE09_APPS = ("HELLO.ARM", "THUMB.ARM", "BIOSTEST.ARM", "ABITEST.ARM", "ED.ARM", "PIP.ARM", "SYNC.ARM")
DR_UTILITY_SET = "digital-research"
NATIVE_TOOLCHAIN = 2
TERMINAL_VERSION = 2
Z80_VERSION = 1
Z80_DOCS = {"docs/z80.md": "docs/z80.md", "notices/Z80EMU.txt": "cpm/z80core/NOTICE.txt"}
RESIDENT_SERVICES = ("docs/monitor.md", "docs/network-plan.md", "cpm/monitor_abi.h", "cpm/aux_abi.h")
TERMINAL_KIT_DOCS = ("docs/terminal.md", "cpm/terminal_abi.h", "tests/terminal_probe.c")
GAMES_KIT_FILES = {f"SD/DISKS/{GAMES_IMAGE}", "docs/games.md", "notices/Frotz-COPYING",
                   "notices/Frotz-AUTHORS", "notices/Zork-LICENSE"}
EDITOR_KIT_FILES = {"docs/microemacs.md", "notices/MicroEMACS-UNLICENSE"}
BASIC_KIT_FILES = {"docs/basic.md", "notices/Microsoft-BASIC-MIT"}
EDITOR_NAMES = {"EMACS.ARM", "EMACS.HLP", "EMACS.TXT", "EMACS.LIC"}
NATIVE_KIT_DOCS = ("docs/native-tools.md", "docs/native-tools-plan.md",
                   *(f"tests/toolchain/{file}" for file in NATIVE_SOURCES.values()))
DEVELOPMENT_KIT_DOCS = ("docs/development.md", "sdk/README.md",
                        *(f"CPM-SDK/{name}" for name in sorted(SDK_FILES)))
PROBE = b"!" + bytes(126) + b"Z"
SD_BOOT = (*FIRMWARE, "config.txt", "cmdline.txt", IMAGE)
KIT_DOCS = ("docs/arm-abi.md", "docs/compatibility.md", "docs/release-matrix.md", "docs/utilities.md",
            "apps/arm/hello.S", "apps/arm/biostest.S", "apps/arm/header.inc", "apps/arm/image.ld",
            "cpm/arm_abi.h", "tests/native_abi.S",
            "tests/reference/z80/hello.asm", "tests/reference/z80/biostest.asm",
            "tests/reference/m68k/hello.s", "tests/reference/m68k/biostest.s")
SD_FILES = tuple(f"SD/{name}" for name in (*SD_BOOT, "CPM.INI"))
SD_FILES += tuple(f"SD/DISKS/{name}" for name in DRIVES.values())
KIT_FILES = {*SD_FILES, *KIT_DOCS, "INSTALL.md", "LICENSE", "BUILD.json", "diskdefs",
             "notices/SOURCES.md", "notices/Circle-LICENSE", "notices/Circle-CREDITS",
             "notices/FatFs-LICENSE"}
SOURCE_DIRS = ("apps", "bios", "cpm", "docs", "platform", "sdk", "tests", "tools")
SOURCE_SUFFIXES = {".c", ".C", ".h", ".H", ".cpp", ".S", ".s", ".asm", ".inc", ".ld", ".py", ".md",
                   ".txt", ".patch"}


def copy_file(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, destination)


def checksums(root, names):
    return "".join(f"{digest(root / name)}  {name}\n" for name in sorted(names))


def inventory(root):
    require(root.is_dir(), f"release directory not found: {root}")
    names = set()
    for path in root.rglob("*"):
        name = path.relative_to(root).as_posix()
        require(not path.is_symlink(), f"unexpected symlink: {name}")
        if not path.is_dir():
            require(path.is_file(), f"unexpected file type: {name}")
            names.add(name)
    return names


def publish(stage, label, *, latest=False):
    manifest = checksums(stage, inventory(stage))
    (stage / "SHA256SUMS").write_text(manifest, encoding="ascii")
    tag = hashlib.sha256(manifest.encode("ascii")).hexdigest()[:12]
    target = RELEASES / f"{label}-{tag}"
    try:
        stage.rename(target)
    except OSError:
        # A parallel or repeated build can produce the same release.
        if not target.is_dir() or target.is_symlink():
            raise
        require(inventory(target) == inventory(stage) and
                (target / "SHA256SUMS").read_bytes() == manifest.encode("ascii") and
                checksums(target, inventory(stage) - {"SHA256SUMS"}) == manifest,
                f"{target} contains changes. Keep it as a backup and move it aside to rebuild.")
    if latest:
        with tempfile.TemporaryDirectory(dir=RELEASES) as directory:
            pointer = Path(directory) / "latest"
            pointer.write_text(target.name + "\n", encoding="ascii")
            pointer.replace(RELEASES / "latest")
    print(f"PASS staged {target}")


def metadata(identifier, apps, utility_set=None, native_toolchain=None, terminal=None, games=None, editor=None, basic=None, resident=None, z80=None):
    result = {"build_id": identifier, "target": "Raspberry Pi 3B/3B+ AArch32", "gcc": GCC_VERSION,
            "circle": ARCHIVES["circle"][0], "cpm_m3": ARCHIVES["cpm-m3"][0], "firmware": FW,
            "applications": apps}
    if utility_set is not None:
        result["utility_set"] = utility_set
    if native_toolchain is not None:
        result["native_toolchain"] = native_toolchain
    if terminal is not None:
        result["terminal"] = terminal
    if games is not None:
        result["games"] = games
    if editor is not None:
        result["microemacs"] = editor
    if basic is not None:
        result["basic"] = basic
    if resident is not None:
        result["resident_services"] = resident
    if z80 is not None:
        result["z80"] = z80
    return result


def local_release(base_only=False):
    validate(BOOT)
    RELEASES.mkdir(parents=True, exist_ok=True)
    identifier = build_id()
    with tempfile.TemporaryDirectory(dir=RELEASES) as temporary:
        stage = Path(temporary) / "local"
        for name in SD_BOOT:
            copy_file(BOOT / name, stage / "SD" / name)
        for name in ("LICENSE", *KIT_DOCS, *NATIVE_KIT_DOCS, *TERMINAL_KIT_DOCS, *RESIDENT_SERVICES):
            copy_file(Path(name), stage / name)
        for dest, source in Z80_DOCS.items():
            copy_file(Path(source), stage / dest)
        for name in ("docs/development.md", "sdk/README.md"):
            copy_file(Path(name), stage / name)
        for name, source in SDK_FILES.items():
            copy_file(Path(source), stage / "CPM-SDK" / name)
        for name, source in (("INSTALL.md", "docs/install-release.md"),
                             ("notices/SOURCES.md", "docs/release-sources.md"),
                             ("notices/Circle-LICENSE", "deps/circle/LICENSE"),
                             ("notices/Circle-CREDITS", "deps/circle/CREDITS"),
                             ("notices/FatFs-LICENSE", "deps/circle/addon/fatfs/LICENSE.txt")):
            copy_file(Path(source), stage / name)
        applications = {name: (Path("build/apps") / name).read_bytes() for name in (*APPS, *NATIVE_TOOLS, *DEVELOPMENT_APPS, *TERMINAL_APPS)}
        ini = TERMINAL_INI if base_only else GAMES_TERMINAL_INI
        (stage / "SD" / "CPM.INI").write_text(ini, encoding="ascii")
        (stage / "diskdefs").write_text(DISKDEFS, encoding="ascii")
        (stage / "SD" / "DISKS").mkdir()
        editor = {} if base_only else editor_files()
        basic = {} if base_only else basic_files()
        for drive, name in DRIVES.items():
            files = seeds(drive)
            if drive == "A":
                files.update(applications)
                files.update(native_sources())
                files.update(Z80_DEMOS)
                files.update({name: (stage / "CPM-SDK" / name).read_bytes()
                              for name in SDK_FILES})
                files["PROBE.DAT"] = PROBE
            if drive == "B":
                files.update(editor)
                files.update(basic)
            (stage / "SD" / "DISKS" / name).write_bytes(image_bytes(files))
        games = None
        if not base_only:
            files = games_files()
            (stage / "SD" / "DISKS" / GAMES_IMAGE).write_bytes(image_bytes(files))
            games = {"frotz": hashlib.sha256(files["FROTZ.ARM"]).hexdigest()}
            frotz_source = Path("build/frotz/frotz-2.55")
            for src, dest in (("docs/games.md", "docs/games.md"),
                              (frotz_source / "COPYING", "notices/Frotz-COPYING"),
                              (frotz_source / "AUTHORS", "notices/Frotz-AUTHORS"),
                              (STORY_ROOT / "LICENSE", "notices/Zork-LICENSE")):
                copy_file(Path(src), stage / dest)
        info = metadata(identifier, {name: hashlib.sha256(data).hexdigest()
                                     for name, data in applications.items()}, DR_UTILITY_SET,
                        NATIVE_TOOLCHAIN, TERMINAL_VERSION, games,
                        {name: [len(data), hashlib.sha256(data).hexdigest()]
                         for name, data in editor.items()} if editor else None,
                        {name: [len(data), hashlib.sha256(data).hexdigest()]
                         for name, data in basic.items()} if basic else None, resident=1, z80=Z80_VERSION)
        if editor:
            copy_file(Path("docs/microemacs.md"), stage / "docs/microemacs.md")
            copy_file(EDITOR_SOURCE / "UNLICENSE", stage / "notices/MicroEMACS-UNLICENSE")
        if basic:
            copy_file(Path("docs/basic.md"), stage / "docs/basic.md")
            copy_file(BASIC_LICENSE, stage / "notices/Microsoft-BASIC-MIT")
        (stage / "BUILD.json").write_text(json.dumps(info, indent=2) + "\n", encoding="ascii")
        verify_contents(stage)
        publish(stage, f"cpm-arm-local-{identifier}", latest=True)


def source_release():
    # An explicit allowlist keeps extracted dependencies and historical binaries outside the bundle.
    names = {Path(name) for name in (".gitignore", "Makefile", "README.md", "LICENSE",
                                   "vendor/circle.tgz", "vendor/firmware/LICENCE.broadcom")}
    names.update(Path("vendor").glob("circle-*.patch"))
    names.update(map(Path, ("vendor/tinycc-0.9.27.tgz", "vendor/tinycc-cpm.patch",
                            "sdk/Dockerfile", "sdk/cpm-sdk.mk")))
    names.add(FROTZ)
    names.add(EDITOR_ARCHIVE)
    names.update((BASIC_ARCHIVE, *(Path("apps/basic") / name for name in BASIC_FILES[1:])))
    check_basic_source()
    names.update(Path("apps/microemacs") / name for name in ("EMACS.HLP", "EMACS.TXT"))
    names.update(STORY_ROOT / name for name in (*story_files(), "LICENSE"))
    for directory in SOURCE_DIRS:
        names.update(path for path in Path(directory).rglob("*")
                     if path.is_file() and (path.suffix in SOURCE_SUFFIXES or path.name == "Makefile")
                     and path.name != "build_id.h" and "__pycache__" not in path.parts)
    require(digest(Path("vendor/circle.tgz")) == ARCHIVES["circle"][1], "bad Circle source archive")
    require(digest(FROTZ) == FROTZ_SHA, "bad Frotz source archive")
    require(digest(EDITOR_ARCHIVE) == EDITOR_SHA, "bad MicroEMACS source archive")
    RELEASES.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=RELEASES) as temporary:
        stage = Path(temporary) / "source"
        for path in sorted(names):
            require(not path.is_symlink(), f"unexpected symlink: {path}")
            copy_file(path, stage / path)
        publish(stage, "cpm-arm-source")


def cpmtools(root, tool, *args):
    return subprocess.check_output([tool, "-f", "cpm-arm", *args], cwd=root)


def extract(root, image, name, output):
    cpmtools(root, "cpmcp", image.resolve(), f"0:{name}", output.resolve())
    return output.read_bytes()


def names_on_disk(root, image):
    rows = cpmtools(root, "cpmls", image.resolve()).decode("ascii").splitlines()
    return sorted(row.strip().upper() for row in rows if row.strip() and row.strip() != "0:")


def verify_program(data, checksum, name):
    require(len(data) >= 24, f"short header: {name}")
    _, tag, region, entry, version, length = struct.unpack_from("<6I", data)
    address = entry & ~1
    alignment = 2 if entry & 1 else 4
    require(tag == 0x004D5241 and region == 0x00400100 and version == 1 and
            24 <= length <= min(len(data), 0x013FC000 - region) and
            address % alignment == 0 and region + 24 <= address <= region + length - alignment,
            f"invalid ARM header: {name}")
    require(data == record_data(data[:length]) and
            hashlib.sha256(data[:length]).hexdigest() == checksum, f"program contents differ: {name}")


def verify_contents(root):
    require((root / "diskdefs").read_bytes() == DISKDEFS.encode("ascii"), "incorrect disk geometry")
    validate_boot_files(root / "SD")
    lines = (root / "SD" / "cmdline.txt").read_text(encoding="ascii").splitlines()
    maps = [option[7:] for line in lines for option in line.split() if option.startswith("keymap=")]
    require(len(lines) <= 1 and len(maps) <= 1 and
            all(key in ("DE", "DV", "ES", "FR", "IT", "UK", "US") for key in maps),
            "use one supported Circle keymap on a single cmdline.txt line")
    info = json.loads((root / "BUILD.json").read_text(encoding="ascii"))
    require(isinstance(info, dict) and isinstance(info.get("build_id"), str) and
            re.fullmatch(r"p[0-9]{2}-[0-9a-f]{12}", info["build_id"]), "invalid build ID")
    programs = info.get("applications")
    utility_set = info.get("utility_set")
    names = APPS if utility_set == DR_UTILITY_SET else PHASE09_APPS
    terminal = info.get("terminal")
    games = info.get("games")
    editor = info.get("microemacs")
    basic = info.get("basic")
    resident = info.get("resident_services")
    z80 = info.get("z80")
    require(z80 is None or (type(z80) is int and z80 == Z80_VERSION), "invalid Z80 version")
    require(resident is None or (type(resident) is int and resident == 1), "invalid resident services version")
    require(terminal is None or (type(terminal) is int and terminal in (1, TERMINAL_VERSION)),
            "invalid terminal version")
    require(games is None or (terminal in (1, TERMINAL_VERSION) and isinstance(games, dict) and
            set(games) == {"frotz"} and isinstance(games["frotz"], str) and
            re.fullmatch(r"[0-9a-f]{64}", games["frotz"])), "invalid Games metadata")
    for package, expected in ((editor, EDITOR_NAMES), (basic, set(BASIC_FILES))):
        require(package is None or (terminal in (1, TERMINAL_VERSION) and isinstance(package, dict) and
                set(package) == expected and all(isinstance(fields, list) and len(fields) == 2 and
                type(fields[0]) is int and 0 < fields[0] <= IMAGE_BYTES and isinstance(fields[1], str) and
                re.fullmatch(r"[0-9a-f]{64}", fields[1]) for fields in package.values())),
                "invalid B: add-on metadata")
    ini = GAMES_TERMINAL_INI if games else TERMINAL_INI if terminal else INI
    if terminal == 1:
        ini = ini.removesuffix(TERMINAL_COLOR_DEFAULT)
    require((root / "SD" / "CPM.INI").read_bytes() == ini.encode("ascii"), "incorrect CPM.INI")
    if terminal:
        names = (*names, *TERMINAL_APPS)
    native_toolchain = info.get("native_toolchain")
    require(native_toolchain is None or (type(native_toolchain) is int and
            native_toolchain in (1, NATIVE_TOOLCHAIN) and utility_set == DR_UTILITY_SET),
            "invalid native toolchain version")
    if native_toolchain:
        names = (*names, *NATIVE_TOOLS)
    if native_toolchain == NATIVE_TOOLCHAIN:
        names = (*names, *DEVELOPMENT_APPS)
    require((utility_set is None or utility_set == DR_UTILITY_SET) and
            isinstance(programs, dict) and set(programs) == set(names) and
            info == metadata(info["build_id"], programs, utility_set, native_toolchain, terminal, games, editor, basic, resident, z80),
            "invalid release metadata")
    banner = f"CP/M-ARM build={info['build_id']} AArch32\n".encode("ascii")
    require(banner in (root / "SD" / IMAGE).read_bytes(),
            "kernel does not contain the release build ID")

    for tool in ("cpmls", "cpmcp"):
        require(shutil.which(tool), f"{tool} is required to verify the CP/M images")
    with tempfile.TemporaryDirectory() as temp:
        for drive, filename in DRIVES.items():
            image = root / "SD" / "DISKS" / filename
            require(image.stat().st_size == IMAGE_BYTES, f"wrong image size: {filename}")
            files = seeds(drive)
            applications = programs if drive == "A" else {}
            if drive == "A":
                files["PROBE.DAT"] = PROBE
                if z80:
                    files.update(Z80_DEMOS)
                if native_toolchain:
                    files.update({name: (root / "tests/toolchain" / file).read_bytes()
                                  for name, file in NATIVE_SOURCES.items()})
                if native_toolchain == NATIVE_TOOLCHAIN:
                    files.update({name: (root / "CPM-SDK" / name).read_bytes()
                                  for name in SDK_FILES})
            additions = {**(editor or {}), **(basic or {})} if drive == "B" else {}
            require(names_on_disk(root, image) == sorted([*files, *applications, *additions]),
                    f"incorrect directory: drive {drive}")
            for name, data in files.items():
                require(extract(root, image, name, Path(temp) / name) == record_data(data),
                        f"incorrect records: {drive}:{name}")
            for name, checksum in applications.items():
                verify_program(extract(root, image, name, Path(temp) / name), checksum, name)
            for name, (length, checksum) in additions.items():
                records = extract(root, image, name, Path(temp) / name)
                data = records[:length]
                require(len(data) == length and records == record_data(data) and
                        hashlib.sha256(data).hexdigest() == checksum, f"incorrect add-on records: {name}")
                if name.endswith(".ARM"):
                    verify_program(records, checksum, name)
    if games:
        records = inspect_disk(root / "SD" / "DISKS" / GAMES_IMAGE)
        require("FROTZ.ARM" in records, "Games interpreter is missing")
        verify_program(records.pop("FROTZ.ARM"), games["frotz"], "FROTZ.ARM")
        for name, (length, _, _) in STORIES.items():
            data = records.pop(name, b"")
            require(data == record_data(validate_story(name, data[:length])),
                    f"incorrect binary padding for {name}")
        require(records == {"README.TXT": record_data(GUIDE), "NOTICES.TXT": record_data(NOTICES)},
                "incorrect Games inventory or records")
    return info


def release_path(argument):
    if argument:
        return Path(argument)
    pointer = RELEASES / "latest"
    require(pointer.is_file(), "no staged local release. Run make release first.")
    name = pointer.read_text(encoding="ascii").strip()
    require(re.fullmatch(r"cpm-arm-local-p[0-9]{2}-[0-9a-f]{12}-[0-9a-f]{12}", name),
            "invalid latest release pointer")
    return RELEASES / name


def verify_release(root):
    actual = inventory(root)
    require("BUILD.json" in actual, "release metadata is missing")
    info = json.loads((root / "BUILD.json").read_text(encoding="ascii"))
    require(isinstance(info, dict), "invalid release metadata")
    expected = KIT_FILES | {"SHA256SUMS"}
    if info.get("terminal") in (1, TERMINAL_VERSION):
        expected |= set(TERMINAL_KIT_DOCS)
    if info.get("native_toolchain") in (1, NATIVE_TOOLCHAIN):
        expected |= set(NATIVE_KIT_DOCS)
    if info.get("native_toolchain") == NATIVE_TOOLCHAIN:
        expected |= set(DEVELOPMENT_KIT_DOCS)
    if info.get("games") is not None:
        expected |= GAMES_KIT_FILES
    if info.get("microemacs") is not None:
        expected |= EDITOR_KIT_FILES
    if info.get("basic") is not None:
        expected |= BASIC_KIT_FILES
    if info.get("resident_services") == 1:
        expected |= set(RESIDENT_SERVICES)
    if info.get("z80") == Z80_VERSION:
        expected |= set(Z80_DOCS)
    require(actual == expected,
            f"release inventory differs (missing {sorted(expected - actual)}, extra {sorted(actual - expected)})")
    recorded = (root / "SHA256SUMS").read_bytes()
    require(checksums(root, expected - {"SHA256SUMS"}).encode("ascii") == recorded, "release checksum mismatch")
    info = verify_contents(root)
    print(f"PASS verified {root} ({info['build_id']})")
    return info


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("stage", "source", "verify"))
    parser.add_argument("directory", nargs="?")
    parser.add_argument("--base-only", action="store_true")
    args = parser.parse_args()
    if args.action == "stage":
        local_release(args.base_only)
    elif args.action == "source":
        source_release()
    else:
        verify_release(release_path(args.directory))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from None
