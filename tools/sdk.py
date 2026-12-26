# SPDX-License-Identifier: GPL-3.0-or-later
"""Stage the standalone SDK with the same CRT0 and CLIB used on CP/M."""
from pathlib import Path
import tempfile
import re
from release import RELEASES, copy_file, publish
from project import compiler

NAMES = ("CLIB.A", "CRT0.O", "HEAD.O")
ROOT = Path("sdk")
OBJECTS = Path("build/sdk")


RUNTIME_C = {name.upper() + ".C": ROOT / (name + ".c")
             for name in ("start", "memory", "strings", "files", "number", "format")}
RUNTIME_C["UTILITY.C"] = Path("apps/arm/utility.c")
RUNTIME_HEADERS = {"UTILITY.H": Path("apps/arm/utility.h"), "ARM_ABI.H": Path("cpm/arm_abi.h")}


def native_runtime_sources():
    # CP/M source files use the same C code and flatten the SDK's two local
    # relative includes into OS 8.3 names on the include drive.
    result = {name: re.sub(rb'(#include ")[.][.]/[^"\n]*/', rb'\1', file.read_bytes())
              for name, file in RUNTIME_C.items()}
    result.update({name: file.read_bytes() for name, file in RUNTIME_HEADERS.items()})
    return result


def main():
    version = compiler()
    RELEASES.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=RELEASES) as temporary:
        stage = Path(temporary) / "sdk"
        for name in NAMES:
            copy_file(OBJECTS / name, stage / name)
        for name in ("cpm-sdk.mk", "cpm.ld", "sample.c", "HELPER.C", "DEMO.H", "Dockerfile", "README.md"):
            copy_file(ROOT / name, stage / name)
        for file in (ROOT / "include").glob("*.h"):
            copy_file(file, stage / "include" / file.name)
        for file in (*ROOT.glob("*.c"), *ROOT.glob("*.S")):
            copy_file(file, stage / "src" / "sdk" / file.name)
        for name in ("utility.c", "utility.h"):
            copy_file(Path("apps/arm") / name, stage / "src" / "apps" / "arm" / name)
        copy_file(Path("cpm/arm_abi.h"), stage / "src" / "cpm/arm_abi.h")
        (stage / "native-src").mkdir()
        for name, data in native_runtime_sources().items():
            (stage / "native-src" / name).write_bytes(data)
        copy_file(OBJECTS / "aeabi.o", stage / "native-src" / "AEABI.O")
        copy_file(ROOT / "CRT0.S", stage / "native-src" / "CRT0.S")
        copy_file(Path("LICENSE"), stage / "LICENSE")
        (stage / "TOOLCHAIN.txt").write_text(f"Reference GNU Arm Embedded GCC {version}\n")
        publish(stage, "cpm-arm-sdk-v1")
        # Keep a stable development copy for the Make and interoperability targets.
        for name in ("cpm-sdk.mk", "cpm.ld", "sample.c", "HELPER.C", "DEMO.H"):
            copy_file(ROOT / name, OBJECTS / name)
        for file in (ROOT / "include").glob("*.h"):
            copy_file(file, OBJECTS / "include" / file.name)


if __name__ == "__main__":
    main()
