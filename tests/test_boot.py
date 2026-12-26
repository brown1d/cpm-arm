import tempfile
import unittest
import shutil
from pathlib import Path
from tools.project import BOOT, IMAGE, FIRMWARE, validate

class BootTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / "boot"
        shutil.copytree(BOOT, self.root)

    def test_valid(self):
        validate(self.root)

    def test_missing(self):
        for name in [*FIRMWARE, IMAGE, "config.txt"]:
            with self.subTest(name=name):
                (self.root/name).unlink()
                with self.assertRaises(FileNotFoundError):
                    validate(self.root)
                shutil.copyfile(BOOT/name, self.root/name)

    def test_wrong_target(self):
        for original, wrong in [(IMAGE, "kernel8.img"), ("arm_64bit=0", "arm_64bit=1")]:
            with self.subTest(wrong=wrong):
                (self.root/"config.txt").write_text((BOOT/"config.txt").read_text().replace(original, wrong))
                with self.assertRaises(ValueError):
                    validate(self.root)

    def test_corruption(self):
        for name in [*FIRMWARE, IMAGE]:
            with self.subTest(name=name):
                (self.root/name).write_bytes(b"incorrect")
                with self.assertRaises(ValueError):
                    validate(self.root)
                shutil.copyfile(BOOT/name, self.root/name)
