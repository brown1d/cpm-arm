import tempfile
import unittest
import shutil
from pathlib import Path
from unittest.mock import patch
from tools.project import BOOT, IMAGE, FIRMWARE, run, validate

class BootTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / "boot"
        shutil.copytree(BOOT, self.root)

    def test_valid(self):
        validate(self.root)

    def test_keyboard_config(self):
        cmdline = self.root / "cmdline.txt"
        cmdline.unlink()
        with self.assertRaisesRegex(ValueError, "missing cmdline.txt"):
            validate(self.root)
        with patch("tools.project.BOOT", self.root):
            run("stage")
            self.assertEqual(cmdline.read_text(), "keymap=US\n")
            cmdline.write_text("keymap=FR\n")
            run("stage")
            self.assertEqual(cmdline.read_text(), "keymap=FR\n")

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
