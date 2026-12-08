import argparse
import importlib.util
import json
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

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

    def test_renderer_overrides(self):
        config = self.root / "config"
        config.mkdir()
        ini = config / "qt-config.ini"
        ini.write_text("[Renderer]\ngraphics_api=1\ngraphics_api\\default=true\n"
                       "resolution_factor=2\nother=42\n")
        title = "0004000000155100"
        custom = config / "custom" / f"{title}.ini"
        custom.parent.mkdir()
        custom.write_text("[Renderer]\ngraphics_api=1\ngraphics_api\\use_global=false\n"
                          "resolution_factor\\use_global=false\nother=99\n")
        qa.configure(self.root, title, "vulkan", 5)
        result = ini.read_text()
        self.assertIn("graphics_api=2\n", result)
        self.assertIn("graphics_api\\default=false\n", result)
        self.assertIn("resolution_factor=5\n", result)
        self.assertIn("other=42\n", result)
        custom_result = custom.read_text()
        self.assertIn("graphics_api\\use_global=true\n", custom_result)
        self.assertIn("resolution_factor\\use_global=true\n", custom_result)
        self.assertNotIn("use_global=false", custom_result)
        self.assertIn("other=99\n", custom_result)

    def test_logged_settings_validation(self):
        logs = ("[ 1.0] Config <Info> Renderer_GraphicsAPI: Vulkan\n"
                "[ 1.0] Config <Info> Renderer_UseResolutionFactor: 5\n")
        report = {"logged_settings": qa.logged_settings(logs)}
        qa.verify_settings(report, "vulkan", 5)
        with self.assertRaises(ValueError):
            qa.verify_settings(report, "opengl", 5)
        with self.assertRaises(ValueError):
            qa.verify_settings(report, "vulkan", 3)

    def test_aggregate_and_compare(self):
        def trial(value, settings=None):
            return {"pass": True,
                    "logged_settings": settings or {"Renderer_GraphicsAPI": "Vulkan"},
                    "frame_times": {key: value for key in qa.METRICS},
                    "sampled_peak_rss_kib": 123}
        baseline = qa.aggregate([trial(10), trial(20), trial(30)])
        candidate = qa.aggregate([trial(8), trial(16), trial(24)])
        result = qa.compare(baseline, candidate)
        self.assertTrue(result["comparable"])
        self.assertEqual(result["metrics"]["p99_ms"]["delta_percent"], -20)
        self.assertFalse(qa.aggregate([trial(1), {"pass": False}])["pass"])
        wrong = qa.aggregate([trial(16, {"Renderer_GraphicsAPI": "OpenGL"})])
        self.assertFalse(qa.compare(baseline, wrong)["comparable"])
        self.assertFalse(qa.aggregate([trial(1), trial(1, {"other": "different"})])["pass"])
        zero = qa.aggregate([trial(0)])
        self.assertIsNone(qa.compare(zero, candidate)["metrics"]["p99_ms"]["delta_percent"])

    def test_matrix_order_and_report(self):
        seed = self.root / "seed"
        seed.mkdir()
        candidate = self.root / "candidate"
        candidate.write_text("candidate")
        baseline = self.root / "baseline"
        baseline.write_text("baseline")
        movie = self.root / "fixture.ctm"
        movie.write_bytes((b"CTM\x1b" + struct.pack("<Q", 0x0004000000155100))
                          .ljust(256, b"\0") + b"\0" * 7)
        output = self.root / "matrix.json"
        args = argparse.Namespace(profile=seed, exe=candidate, baseline_exe=baseline,
                                  movie=movie, game="game.app", qt_platform="wayland",
                                  discard_frames=0, repeat=2, renderers=["vulkan"],
                                  resolutions=[1, 3], output=output, timeout=10)
        calls = []
        def fake_replay(options, reports):
            calls.append((options.exe.name, options.resolution))
            reports.append({"pass": True, "logged_settings": {"scale": options.resolution},
                            "frame_times": {k: 10 for k in qa.METRICS},
                            "sampled_peak_rss_kib": 100})
            return 0
        with patch.object(qa, "replay", fake_replay):
            self.assertEqual(qa.matrix(args), 0)
            self.assertEqual(calls, [("candidate", 1), ("baseline", 1),
                                     ("baseline", 1), ("candidate", 1),
                                     ("candidate", 3), ("baseline", 3),
                                     ("baseline", 3), ("candidate", 3)])
            with self.assertRaises(FileExistsError):
                qa.matrix(args)
        result = json.loads(output.read_text())
        self.assertTrue(result["pass"])
        self.assertEqual(len(result["cells"]), 2)
        self.assertTrue(result["cells"][0]["comparison"]["comparable"])

        args.output = self.root / "failed.json"
        def failed_replay(options, reports):
            reports.append({"pass": False})
            return 1
        with patch.object(qa, "replay", failed_replay):
            self.assertEqual(qa.matrix(args), 1)
        failed = json.loads(args.output.read_text())
        self.assertFalse(failed["pass"])
        self.assertEqual(len(failed["cells"]), 1)

    def surface_sample(self, **overrides):
        sample = dict.fromkeys(qa.SURFACE_FIELDS, 0)
        sample.update(generation=1, frame=100, new_surfaces=10, recycled_surfaces=5,
                      sentenced_surfaces=12, gc_erased_surfaces=4, pending_surfaces=3,
                      peak_pending_surfaces=6, match_hits=90, match_misses=10)
        sample.update(overrides)
        return sample

    def test_surface_delta(self):
        first = self.surface_sample()
        last = self.surface_sample(frame=160, new_surfaces=12, recycled_surfaces=13,
                                   match_hits=108, match_misses=12, pending_surfaces=4)
        result = qa.surface_delta(first, last)
        self.assertEqual(result["renderer_frames"], 60)
        self.assertEqual(result["delta"]["new_surfaces"], 2)
        self.assertEqual(result["delta"]["recycled_surfaces"], 8)
        self.assertAlmostEqual(result["recycle_hit_rate"], .8)
        self.assertAlmostEqual(result["match_hit_rate"], .9)
        self.assertEqual(result["pending_end"], 4)
        self.assertIsNone(qa.surface_delta(first, first)["recycle_hit_rate"])
        with self.assertRaises(ValueError):
            qa.surface_delta(first, self.surface_sample(generation=2))
        with self.assertRaises(ValueError):
            qa.surface_delta(first, self.surface_sample(new_surfaces=9))

    def test_surface_summary(self):
        sample = self.surface_sample()
        line = "log QA_SURFACE_CACHE_V1 " + " ".join(f"{k}={v}" for k, v in sample.items())
        self.assertEqual(qa.parse_surface_cache(line + "\n" + line), sample)
        self.assertIsNone(qa.parse_surface_cache("unrelated log"))
        with self.assertRaises(ValueError):
            qa.parse_surface_cache(line + "\n" + line.replace("generation=1", "generation=2"))
        with self.assertRaises(ValueError):
            qa.parse_surface_cache(line.replace("new_surfaces=10", "new_surfaces=-1"))
        with self.assertRaises(ValueError):
            qa.normalize_surface_cache(self.surface_sample(peak_pending_surfaces=2))

    def test_surface_matrix_aggregate(self):
        def trial(sample):
            return {"pass": True, "logged_settings": {}, "surface_cache": sample,
                    "frame_times": dict.fromkeys(qa.METRICS, 1),
                    "sampled_peak_rss_kib": 100}
        baseline = qa.aggregate([trial(self.surface_sample())])
        candidate = qa.aggregate([trial(self.surface_sample(new_surfaces=5, recycled_surfaces=10))])
        result = qa.compare(baseline, candidate)["surface_cache_comparison"]
        self.assertTrue(result["comparable"])
        self.assertEqual(result["delta"]["new_surfaces"], -5)
        self.assertAlmostEqual(result["candidate_rates"]["recycle_hit_rate"], 2/3)
        missing = qa.aggregate([trial(None)])
        self.assertFalse(qa.compare(missing, candidate)["surface_cache_comparison"]["comparable"])


if __name__ == "__main__":
    unittest.main()
