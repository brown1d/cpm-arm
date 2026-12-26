import unittest
from unittest.mock import patch
from tools.project import compiler


class CompilerTests(unittest.TestCase):
    def test_compiler_pair(self):
        with patch("tools.project.output", return_value="16.2.0"):
            self.assertEqual(compiler(), "16.2.0")

    def test_mismatched_driver(self):
        for versions, tool in [(("14.2.1", "16.2.0"), "gcc"),
                               (("16.2.0", "16.1.0"), "g++")]:
            with self.subTest(tool=tool), patch("tools.project.output", side_effect=versions):
                with self.assertRaises(ValueError) as error:
                    compiler()
                self.assertIn("arm-none-eabi-" + tool, str(error.exception))
