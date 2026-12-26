# SPDX-License-Identifier: GPL-3.0-or-later
import subprocess
import tempfile
import unittest
from pathlib import Path

from tools.disks import DRIVES, INI, image_bytes, seeds


class StorageTests(unittest.TestCase):
    def test_record_disk(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            images = root / "DISKS"
            images.mkdir()
            (root / "CPM.INI").write_text(INI, encoding="ascii")
            (images / DRIVES["A"]).write_bytes(image_bytes(seeds("A")))
            subprocess.run(["build/test-record-disk", root], check=True)
