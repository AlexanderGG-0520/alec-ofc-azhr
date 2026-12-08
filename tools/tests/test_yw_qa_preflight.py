import argparse
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import yw_qa_preflight as qa


class PreflightTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name).resolve()
        self.seed = self.root / "qa-seed"
        self.user = self.seed / "user"
        self.config = self.user / "config" / "qt-config.ini"
        self.config.parent.mkdir(parents=True)
        self.config.write_text("[Data Storage]\nuse_custom_storage=false\n")
        (self.user / "game.app").write_bytes(b"synthetic game fixture")
        self.exe = self.root / "azahar"
        self.exe.write_text("#!/bin/sh\n")
        self.exe.chmod(0o700)
        self.args = argparse.Namespace(profile=self.seed, game="game.app", exe=self.exe,
                                       qt_platform="wayland", min_disk_gib=5,
                                       min_memory_gib=4)

    def test_valid_paths(self):
        seed, source, game, binary = qa.validate_paths(self.seed, "game.app", self.exe)
        self.assertEqual((seed, source, game, binary),
                         (self.seed, self.user, self.user / "game.app", self.exe))

    def test_rejects_custom_storage(self):
        self.config.write_text("[Data Storage]\nuse_custom_storage=true\n")
        with self.assertRaisesRegex(ValueError, "custom storage"):
            qa.validate_paths(self.seed, "game.app", self.exe)

    def test_rejects_outside_paths_and_empty_game(self):
        with self.assertRaisesRegex(ValueError, "relative"):
            qa.validate_paths(self.seed, "../game.app", self.exe)
        (self.user / "empty.app").touch()
        with self.assertRaisesRegex(ValueError, "nonempty"):
            qa.validate_paths(self.seed, "empty.app", self.exe)
        (self.user / "game.cia").write_bytes(b"fixture")
        with self.assertRaisesRegex(ValueError, "executable game content"):
            qa.validate_paths(self.seed, "game.cia", self.exe)

    def test_rejects_production_and_mutable_runs(self):
        for name in ("azahar-alpha", "azahar-omega", "azahar-qa-live-test",
                     "azahar-qa-run-test"):
            with self.subTest(name=name):
                target = self.root / name
                self.seed.rename(target)
                try:
                    with self.assertRaises(ValueError):
                        qa.validate_paths(target, "game.app", self.exe)
                finally:
                    target.rename(self.seed)

    def test_headroom_and_display_checks(self):
        with patch.object(qa, "filesystem", return_value="btrfs"), \
                patch.object(qa, "memory_available", return_value=8 * qa.GIB), \
                patch.object(qa.shutil, "disk_usage") as disk, \
                patch.dict(qa.os.environ, {"WAYLAND_DISPLAY": "wayland-test"}, clear=True):
            disk.return_value.free = 12 * qa.GIB
            result = qa.preflight(self.args)
            self.assertTrue(result["ok"])
            self.assertFalse(result["reflink_verified"])
            disk.return_value.free = qa.GIB
            self.assertFalse(qa.preflight(self.args)["ok"])
        with patch.object(qa, "filesystem", return_value="tmpfs"):
            with self.assertRaisesRegex(ValueError, "RAM-backed"):
                qa.preflight(self.args)


if __name__ == "__main__":
    unittest.main()
