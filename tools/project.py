# SPDX-License-Identifier: GPL-3.0-or-later
from pathlib import Path
import hashlib, re, shlex, shutil, subprocess, sys, tarfile, tempfile, urllib.request

PI = Path("platform/pi3")
BOOT = Path("build/boot")
IMAGE = "kernel8-32.img"
CIRCLE = "20bc3101116de089a9a6deb6d5d909725cbf26be"
M3 = "88d3425f9fca587e1741565b0a7aac04a0db22e8"
FW = "0641c5bf25d185d5bf25d8dcafd1da6dc8fdbf68"
CIRCLE_LIB = Path("deps/circle/lib")
M3_OS = Path("deps/cpm-m3/CPM-M3/target/os")
M3_PATCHES = tuple(
    (M3_OS / path, Path("cpm") / patch)
    for path, patch in (("dri-68k/ccp.c", "m3-ccp.patch"), ("dri-68k/conbdos.c", "m3-conbdos.patch"),
                        ("glue/calledbydri.c", "m3-calledbydri.patch"))
)
CIRCLE_PATCHES = (
    ("exceptionstub.S", Path("vendor/circle-monitor-irq.patch"),
     "d54831b7890141cb1dabf64f6aea6f110bd7d65f3d8a7a7044fe8afefc5de331",
     "8e1282cfeb5b5da76fb486d159751ff4a6f75ccdf7c6e953d13bd3a6ce4fe476"),
    ("pagetable.cpp", Path("vendor/circle-executable-tpa.patch"),
     "39eebd62da531c08dd5b8baf3800466baf19212d8d6b28247cdb85cdb9dc8aee",
     "5aed1026a6896ee7921ce22eef4cb1b49b11b5f4edd317733700e67a347f716a"),
    ("input/keyboardbehaviour.cpp", Path("vendor/circle-keyboard-repeat.patch"),
     "eba23e10f710f5fa3110f16c10bd0f9453719d2da29fb563d3de5ee2b4ea92dd",
     "56486d07f5a0adb64a5ff09262a5c7779f42efe654e102b609a755cfab516424"),
    ("input/keymap.cpp", Path("vendor/circle-terminal-keys.patch"),
     "b7c5bc809d07018237696e0211b4eb55b3fffe7feb8007600b9a357482274004",
     "2d6a8065080fd0a6bef9eec74fa02e7c1f27c2ca3e207ce43bfbbebd4bbcad6a"),
    ("usb/usbhiddevice.cpp", Path("vendor/circle-hid-report-failure.patch"),
     "f0f2175e08211f2db36093e2d882f6ad9aa73de4875a6ee66ac51a2b6fb6b43e",
     "1cd57a9dee1371e2695ab786b85b5fe042790a802fe60585654fed19be6d06f4"),
    ("usb/usbkeyboard.cpp", Path("vendor/circle-keyboard-release.patch"),
     "18577d811eb5e1543dee4c24ecedec79895c2b77321321478b76daf52b3bcf84",
     "915762d85f0e4ee2ad3f9f8582c52072a5de30d08fce1366b38b8847bc0dc1c2"),
    ("usb/dwhcidevice.cpp", Path("vendor/circle-usb-disconnect.patch"),
     "236c051c82181ef8f77bab20b09bc1585d3c4e70109ab1c5fa6cf11ef553b72c",
     "1aaf85daaded5fe1103b269e1df19766c02130a5be4338af2eba9679334ce36d"),
)
# The previous local repeat patch may already be applied in an existing build.
PREVIOUS_CIRCLE_PATCHES = {
    "input/keyboardbehaviour.cpp": "dce2cc6757b2eabe275610045c053ebbf260b74bcdbd7fcaf41e1d782ff60208",
}
ARCHIVES = {
    "circle": (CIRCLE, "f62c543d60a04b5a759ebf1e68e763026afafa944c112a2fb93f071e832204bb"),
    "cpm-m3": (M3, "b1b9ed05937d7e45fcff4ead029e6b6ee2fd683274612a344699e7520caf54d7"),
}
FIRMWARE = {
    "LICENCE.broadcom": "c7283ff51f863d93a275c66e3b4cb08021a5dd4d8c1e7acc47d872fbe52d3d6b",
    "bootcode.bin": "4948532b1c5b60935388301715154ad8d3ed394727568d830ea883468a3f5ef9",
    "fixup.dat": "bf23063135feaba121b2a8340cc1d25425d921551c8cb3446efd21f3aa50f396",
    "start.elf": "14d54df30f437e2120dd99f81ae0427ad033a7ed258e20b366a5ffcff5633e35",
}

def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def require(ok, msg):
    if not ok:
        raise ValueError(msg)

def unpack(name):
    revision, expected = ARCHIVES[name]
    archive = Path("vendor", name + ".tgz")
    if name == "cpm-m3" and not archive.exists():
        url = "https://codeload.github.com/johnsonjh/cpm-m3/tar.gz/" + M3
        with urllib.request.urlopen(url, timeout=60) as response:
            data = response.read()
        require(hashlib.sha256(data).hexdigest() == expected, "M3 checksum mismatch")
        archive.write_bytes(data)
    require(digest(archive) == expected, f"bad archive {name}")
    dest = Path("deps", name)
    dest.parent.mkdir(exist_ok=True)
    stamp = dest / ".revision"
    if dest.exists():
        require(stamp.is_file() and stamp.read_text() == revision, f"stale {dest}, move it aside")
        return
    with tempfile.TemporaryDirectory(dir="deps") as tmp:
        with tarfile.open(archive) as tar:
            tar.extractall(tmp, filter="data")
        Path(tmp, name + "-" + revision).rename(dest)
    stamp.write_text(revision)

def output(*args):
    return subprocess.check_output(args, text=True).strip()

def apply_circle_patch(source, patch, original, expected):
    checksum = digest(source)
    if checksum == expected:
        return
    with tempfile.TemporaryDirectory(dir=source.parent) as tmp:
        base = source
        path = source.relative_to(CIRCLE_LIB).as_posix()
        if checksum == PREVIOUS_CIRCLE_PATCHES.get(path):
            base = Path(tmp) / "pristine.cpp"
            with tarfile.open("vendor/circle.tgz") as tar:
                member = tar.extractfile(f"circle-{CIRCLE}/lib/{path}")
                base.write_bytes(member.read())
        require(digest(base) == original, f"unexpected local changes to {source}")
        patched = Path(tmp) / source.name
        result = subprocess.run(["patch", "-s", "-F", "0", "-o", str(patched), str(base), str(patch)])
        require(result.returncode == 0 and digest(patched) == expected, f"failed to apply {patch}")
        patched.replace(source)

def prepare_m3():
    require(Path("vendor/cpm-m3.tgz").is_file(),
            "Missing vendor/cpm-m3.tgz. Run make audit to fetch and verify the pinned CP/M-M3 archive.")
    unpack("cpm-m3")
    destination = Path("build/cpm-m3")
    destination.mkdir(parents=True, exist_ok=True)
    for source, patch in M3_PATCHES:
        with tempfile.TemporaryDirectory(dir=destination) as tmp:
            patched = Path(tmp) / source.name
            result = subprocess.run(["patch", "-s", "-F", "0", "-o", str(patched), str(source), str(patch)])
            require(result.returncode == 0, f"failed to apply {patch}")
            target = destination / source.name
            if not target.is_file() or patched.read_bytes() != target.read_bytes():
                patched.replace(target)

GCC_VERSION = "16.2.0"

def compiler():
    for tool in ("arm-none-eabi-gcc", "arm-none-eabi-g++"):
        version = output(tool, "-dumpfullversion")
        require(version == GCC_VERSION, f"expected {tool} {GCC_VERSION}, got {version}")
    return GCC_VERSION

def build_id():
    sources = [PI / n for n in ("main.cpp", "console.cpp", "console.h", "storage.cpp", "storage.h",
                                 "libc/string.h", "native_entry.S", "debug_entry.S", "terminal_display.cpp",
                                 "terminal_display.h", "tpa.ld", "Makefile", "monitor.cpp", "monitor.h",
                                 "monitor_entry.S", "network.cpp", "network.h")]
    sources += [Path(n) for n in ("bios/console_core.c", "bios/console.h", "bios/console_backend.h",
                                  "apps/console_echo.c", "apps/console_echo.h", "Makefile",
                                  "bios/record_disk.c", "bios/record_disk.h", "bios/terminal.c",
                                  "bios/terminal.h", "bios/terminal_config.c", "cpm/terminal_abi.h",
                                  "cpm/aux_abi.h", "cpm/clock.c", "cpm/clock.h", "cpm/monitor_abi.h",
                                  "bios/m3_bios.c", "bios/m3_bios.h",
                                  "cpm/config.h", "cpm/session.c", "cpm/session.h",
                                  "cpm/arm_abi.h", "cpm/arm_image.h", "cpm/arm_image.c", "cpm/arm_debug.h", "cpm/arm_debug.c", "cpm/native.c", "cpm/native.h",
                                  "build/disks/disk_geometry.h")]
    sources.extend(sorted(Path("cpm").glob("z80_guest.[ch]")))
    sources.extend(sorted(Path("cpm/z80core").glob("*.[ch]")))
    sources.extend(patch for _, patch, _, _ in CIRCLE_PATCHES)
    sources.extend(patch for _, patch in M3_PATCHES)
    sources.extend(sorted((M3_OS / "dri-68k").glob("*.[ch]")))
    sources.extend(M3_OS / name for name in ("glue/calledbydri.c", "h/cpm.h", "h/bios.h", "h/glue.h"))
    h = hashlib.sha256((CIRCLE + M3 + compiler()).encode())
    for src in sources:
        h.update(src.read_bytes())
    return "p10-" + h.hexdigest()[:12]

def validate_boot_files(root):
    for name, checksum in FIRMWARE.items():
        require(digest(root / name) == checksum, f"bad firmware {name}")
    require((root / "config.txt").read_bytes() == (PI / "config.txt").read_bytes(),
            "config differs from Pi target")
    lines = (root / "config.txt").read_text().splitlines()
    for key, value in [("kernel", IMAGE), ("arm_64bit", "0"), ("enable_uart", "1")]:
        require([x for x in lines if x.startswith(key+"=")] == [key+"="+value], key)
    require((root / "cmdline.txt").is_file(), "missing cmdline.txt")

def validate(root):
    validate_boot_files(root)
    require((root / IMAGE).stat().st_size > 0 and digest(root / IMAGE) == digest(PI / IMAGE),
            "kernel image mismatch")

def run(task, *args):
    if task == "doctor":
        print("Circle", CIRCLE, "\nCP/M-M3", M3, "\nFirmware", FW)
        stub_tools = args or ("aarch64-linux-gnu-as", "aarch64-linux-gnu-objcopy")
        for tool in ("arm-none-eabi-gcc", "arm-none-eabi-g++", "arm-none-eabi-ld",
                     "arm-none-eabi-readelf", *stub_tools, "qemu-system-aarch64"):
            print(output(*shlex.split(tool), "--version").splitlines()[0])
        compiler()
        require(shutil.which("patch"), "missing patch")
        require(re.search(r"^raspi3b\s", output("qemu-system-aarch64","-machine","help"), re.M),
                "missing raspi3b")
    elif task == "prepare":
        prepare_m3()
        unpack("circle")
        for name, patch, original, expected in CIRCLE_PATCHES:
            apply_circle_patch(CIRCLE_LIB / name, patch, original, expected)
        profile = (f"{compiler()}\nRASPPI=3 AARCH=32 NO_PHYSICAL_COUNTER NO_SDHOST "
                   "KERNEL_MAX_SIZE=0x01400000 DEFAULT_KEYMAP=US\n")
        stamp = Path("build/toolchain-profile")
        if not stamp.exists() or stamp.read_text() != profile:
            for base in (PI, CIRCLE_LIB, *(CIRCLE_LIB / n for n in ("usb", "input", "fs")),
                         Path("deps/circle/addon/SDCard"), Path("deps/circle/addon/fatfs")):
                if any(base.glob("*.o")) or any(base.glob("*.a")):
                    raise ValueError("Toolchain or target changed or unknown. Run make clean and rebuild.")
            stamp.parent.mkdir(exist_ok=True)
            stamp.write_text(profile)
        header = PI / "build_id.h"
        value = '#define BUILD_ID "' + build_id() + '"\n'
        if not header.exists() or header.read_text() != value:
            header.write_text(value)
    elif task == "verify-m3":
        require(Path("vendor/cpm-m3.tgz").is_file(), "missing local CP/M-M3 archive")
        unpack("cpm-m3")
    elif task == "prepare-dr-app":
        require(len(args) == 1 and args[0] in ("ed", "pip"), "expected ed or pip")
        app = args[0]
        source = M3_OS.parent / "apps" / "dri-8k" / f"{app}.c"
        output_source = Path("build/dr-apps") / source.name
        with tempfile.TemporaryDirectory(dir=output_source.parent) as tmp:
            original = Path(tmp) / "original.c"
            patched = Path(tmp) / source.name
            original.write_text(source.read_text())
            subprocess.run(["patch", "-s", "-F", "0", "-o", patched, original,
                            Path(f"apps/arm/dr-{app}.patch")], check=True)
            patched.replace(output_source)
    elif task == "audit":
        unpack("cpm-m3")
        for line in Path("docs/audit-files.txt").read_text().splitlines():
            require(Path("deps/cpm-m3/CPM-M3/target", line).is_file(), line)
        print("PASS CP/M-M3 source inventory", M3)
    elif task == "inspect":
        header = output("arm-none-eabi-readelf", "-h", str(PI / "kernel8-32.elf"))
        for key, value in [("Class","ELF32"), ("Machine","ARM"), ("Entry point address","0x8000")]:
            require(re.search(key+r":\s+"+value+r"\s", header), key)
        require(re.search(r"0x0*8000\s+_start\s", (PI/"kernel8-32.map").read_text()), "_start")
        sections = output("arm-none-eabi-readelf", "-SW", str(PI / "kernel8-32.elf"))
        require(re.search(r"\.cpm_tpa\s+NOBITS\s+00400000\s+\S+\s+0*1000000\s", sections),
                "16 MiB TPA reservation")
        require(build_id().encode() in (PI/IMAGE).read_bytes(), "stale build")
        print("PASS ELF32 ARM _start=0x8000", build_id())
    elif task == "stage":
        BOOT.mkdir(parents=True, exist_ok=True)
        for name in FIRMWARE:
            shutil.copyfile(Path("vendor/firmware", name), BOOT/name)
        for name in ("config.txt", IMAGE):
            shutil.copyfile(PI/name, BOOT/name)
        cmdline = BOOT / "cmdline.txt"
        if not cmdline.exists():
            shutil.copyfile(PI / cmdline.name, cmdline)
        validate(BOOT)
        print("PASS", BOOT, digest(BOOT/IMAGE))
    elif task == "check":
        validate(BOOT)
    else:
        raise ValueError(task)

if __name__ == "__main__":
    try:
        run(*sys.argv[1:])
    except (OSError, ValueError) as e:
        sys.exit(str(e))
