import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest

spec = importlib.util.spec_from_file_location(
    "yw_qa", Path(__file__).resolve().parents[1] / "yw_qa.py")
qa = importlib.util.module_from_spec(spec)
spec.loader.exec_module(qa)


class QaTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def test_processing_time_statistics(self):
        csv = self.root / "test.csv"
        csv.write_text("999\n1\n2\n3\n20\n60\n")
        result = qa.summarize(csv, discard=1)
        self.assertEqual(result["samples"], 5)
        self.assertEqual(result["p50_ms"], 3)
        self.assertEqual(result["p95_ms"], 60)
        self.assertEqual(result["p99_ms"], 60)
        self.assertEqual(result["over_16_67_ms"], 2)
        self.assertEqual(result["over_33_33_ms"], 1)
        self.assertEqual(result["over_50_ms"], 1)

    def test_invalid_samples(self):
        csv = self.root / "test.csv"
        for value in ("", "nan\n", "inf\n", "-1\n", "bad\n"):
            csv.write_text(value)
            with self.subTest(value=value), self.assertRaises(ValueError):
                qa.summarize(csv)
        csv.write_text("1\n")
        with self.assertRaises(ValueError):
            qa.summarize(csv, 1)

    def test_movie_title(self):
        movie = self.root / "test.ctm"
        header = b"CTM\x1b" + struct.pack("<Q", 0x0004000000155100)
        movie.write_bytes(header.ljust(256, b"\0") + b"\0" * 7)
        self.assertEqual(qa.movie_title(movie), "0004000000155100")
        with movie.open("ab") as stream:
            stream.write(b"\0")
        with self.assertRaises(ValueError):
            qa.movie_title(movie)

    def test_links(self):
        user = self.root / "user"
        user.mkdir()
        (user / "internal").symlink_to("missing")
        qa.check_tree(user)
        (user / "outside").symlink_to("../outside")
        with self.assertRaises(ValueError):
            qa.check_tree(user)
        (user / "outside").unlink()
        (user / "absolute").symlink_to(user / "missing")
        with self.assertRaises(ValueError):
            qa.check_tree(user)

    def test_config(self):
        config = self.root / "config"
        config.mkdir()
        ini = config / "qt-config.ini"
        ini.write_text("[Data Storage]\nuse_custom_storage=false\n"
                       "[Debugging]\nrecord_frame_times=false\n"
                       "other=42\n[Renderer]\ngraphics_api=2\n")
        qa.configure(self.root)
        result = ini.read_text()
        self.assertEqual(result.count("record_frame_times="), 1)
        self.assertIn("record_frame_times=true\n", result)
        self.assertIn("other=42\n[Renderer]\ngraphics_api=2\n", result)
        ini.write_text(result.replace("use_custom_storage=false", "use_custom_storage=true"))
        with self.assertRaises(ValueError):
            qa.configure(self.root)

    def test_missing_debug_section(self):
        config = self.root / "config"
        config.mkdir()
        ini = config / "qt-config.ini"
        ini.write_text("[Renderer]\ngraphics_api=2\n")
        qa.configure(self.root)
        self.assertIn("[Debugging]\nrecord_frame_times=true\n", ini.read_text())


if __name__ == "__main__":
    unittest.main()
