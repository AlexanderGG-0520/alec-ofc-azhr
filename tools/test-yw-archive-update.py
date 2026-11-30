#!/usr/bin/env python3
"""Exercise the macOS updater's control flow on Linux with mocked macOS tools.

This does not validate ditto, codesign, APFS, Qt or the actual release archive.
All installations and ZIP files are disposable temporary fixtures.
"""
import os
from pathlib import Path
import re
import subprocess
import tempfile
import unittest
import zipfile


REPO = Path(__file__).resolve().parents[1]


class ArchiveUpdateTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="yw-updater-")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name).resolve()
        header = (REPO / "src/citra_qt/yw_update_scripts.h").read_text(encoding="utf-8")
        source = re.search(r'mac_bundle = R"YWUPDATE\((.*?)\)YWUPDATE";', header, re.S)
        self.assertIsNotNone(source)
        original = self.root / "original.sh"
        original.write_text(source.group(1), encoding="utf-8")
        subprocess.run(["/bin/sh", "-n", str(original)], check=True)
        script = source.group(1)
        commands = {
            "/usr/bin/ditto": 'exec /usr/bin/unzip -q "$3" -d "$4"',
            "/usr/bin/codesign": '[ "${MOCK_BAD_SIGNATURE:-0}" -eq 0 ]',
            "/usr/bin/open": "exit 0",
            "/usr/bin/pgrep": '[ "${MOCK_BUSY:-0}" -eq 1 ]',
            "/bin/mv": '''
case "$(/usr/bin/basename "$(/usr/bin/dirname "$1")"):$1" in
    .azahar-yw-update.*:*/Azahar.app)
        if [ "${MOCK_FAIL_MOVE:-0}" = 1 ]; then
            printf 'SIMULATED failure after old bundle moved\n' >&2
            exit 1
        fi;;
esac
exec /bin/mv "$@"
''',
        }
        for command, body in commands.items():
            stub = self.root / Path(command).name
            stub.write_text("#!/bin/sh\n" + body + "\n", encoding="utf-8")
            stub.chmod(0o700)
            script = script.replace(command, str(stub))
        self.script = self.root / "mock.sh"
        self.script.write_text(script, encoding="utf-8")
        self.app = self.root / "Azahar.app"
        self.executable = self.app / "Contents/MacOS/azahar"
        self.executable.parent.mkdir(parents=True)
        self.executable.write_text("old", encoding="utf-8")
        self.executable.chmod(0o755)
        self.archive = self.root / "update.zip"
        self.lock = self.root / "Azahar.app.yw-update-lock"

    def archive_with(self, *extra):
        with zipfile.ZipFile(self.archive, "w") as archive:
            for name, data in (
                ("package/Azahar.app/Contents/MacOS/azahar", "new"),
                *extra,
            ):
                info = zipfile.ZipInfo(name)
                info.create_system = 3
                info.external_attr = 0o100755 << 16
                archive.writestr(info, data)

    def run_update(self, **overrides):
        env = os.environ.copy()
        env.update(MOCK_BAD_SIGNATURE="0", MOCK_FAIL_MOVE="0", MOCK_BUSY="0")
        env.update(overrides)
        return subprocess.run(
            ["/bin/sh", str(self.script), str(self.archive), str(self.app), "2147483647"],
            env=env, timeout=15, check=False,
        ).returncode

    def assert_unchanged(self):
        self.assertEqual(self.executable.read_text(), "old")
        self.assertFalse(self.lock.exists())

    def test_success(self):
        self.archive_with()
        self.assertEqual(self.run_update(), 0)
        self.assertEqual(self.executable.read_text(), "new")
        backups = list(self.root.glob(".azahar-yw-update.*/previous.app/Contents/MacOS/azahar"))
        self.assertEqual(len(backups), 1)
        self.assertEqual(backups[0].read_text(), "old")
        self.assertFalse(self.lock.exists())

    def test_bad_signature(self):
        self.archive_with()
        self.assertNotEqual(self.run_update(MOCK_BAD_SIGNATURE="1"), 0)
        self.assert_unchanged()

    def test_rollback_after_old_bundle_moved(self):
        self.archive_with()
        self.assertNotEqual(self.run_update(MOCK_FAIL_MOVE="1"), 0)
        self.assert_unchanged()
        self.assertIn("SIMULATED failure after old bundle moved",
                      (self.root / "update.log").read_text())
        self.assertEqual(len(list(self.root.glob(".azahar-yw-update.*/Azahar.app"))), 1)
        self.assertFalse(list(self.root.glob(".azahar-yw-update.*/previous.app")))

    def test_unsafe_zip(self):
        self.archive_with(("../escape", "bad"))
        self.assertNotEqual(self.run_update(), 0)
        self.assert_unchanged()
        self.assertFalse((self.root / "escape").exists())

    def test_existing_lock(self):
        self.archive_with()
        self.lock.mkdir()
        self.assertNotEqual(self.run_update(), 0)
        self.assertEqual(self.executable.read_text(), "old")
        self.assertTrue(self.lock.is_dir())

    def test_ambiguous_bundle(self):
        self.archive_with(("another/Azahar.app/Contents/MacOS/azahar", "new2"))
        self.assertNotEqual(self.run_update(), 0)
        self.assert_unchanged()

    def test_other_running_instance(self):
        self.archive_with()
        self.assertNotEqual(self.run_update(MOCK_BUSY="1"), 0)
        self.assert_unchanged()


if __name__ == "__main__":
    unittest.main()
