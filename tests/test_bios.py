# SPDX-License-Identifier: GPL-3.0-or-later
import subprocess
import tempfile
import unittest
from pathlib import Path

from tools.disks import DRIVES, INI, RECORD_BYTES, image_bytes, seeds


class BiosTests(unittest.TestCase):
    def test_linker_rejects_kernel_overlapping_tpa(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / "end.S"
            source.write_text(".global _end\n.set _end, 0x00400004\n", encoding="ascii")
            obj = root / "end.o"
            subprocess.run(["arm-none-eabi-as", "-o", obj, source], check=True)
            linked = subprocess.run(
                ["arm-none-eabi-ld", "-T", "platform/pi3/tpa.ld", "-o", root / "end.elf", obj],
                capture_output=True, text=True,
            )
            self.assertNotEqual(linked.returncode, 0)
            self.assertIn("Circle kernel overlaps CP/M TPA", linked.stderr)

    def test_numbered_io_changes_only_scratch_record(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            images = root / "DISKS"
            images.mkdir()
            (root / "CPM.INI").write_text(INI, encoding="ascii")
            for drive, name in DRIVES.items():
                (images / name).write_bytes(image_bytes(seeds(drive)))

            subprocess.run(["build/test-m3-bios", root], check=True)

            for drive, name in DRIVES.items():
                expected = image_bytes(seeds(drive))
                if drive == "A":
                    expected[-RECORD_BYTES:] = b"\x6d" * RECORD_BYTES
                self.assertTrue((images / name).read_bytes() == expected, f"Unexpected writes on {drive}")
