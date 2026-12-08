import json
from pathlib import Path
import sys
import tempfile
import threading
import time
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import azaharctl


class ControlTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="azahar-qa-live-")
        self.addCleanup(self.temp.cleanup)
        self.run = Path(self.temp.name)
        self.control = self.run / ".yw-qa-control"
        self.control.mkdir(mode=0o700)

    def test_private_directory(self):
        self.assertEqual(azaharctl.control_path(self.run), self.control)
        self.control.chmod(0o755)
        with self.assertRaises(ValueError):
            azaharctl.control_path(self.run)

    def test_timeout_removes_unclaimed_request(self):
        with self.assertRaises(TimeoutError):
            azaharctl.call(self.run, "pause", .1)
        self.assertEqual(list(self.control.iterdir()), [])

    def test_unknown_command(self):
        with self.assertRaises(ValueError):
            azaharctl.call(self.run, "write_memory")
        self.assertEqual(list(self.control.iterdir()), [])

    def test_protocol_roundtrip(self):
        received = []

        def server():
            deadline = time.monotonic() + 3
            while time.monotonic() < deadline:
                requests = list(self.control.glob("*.request.json"))
                if requests:
                    request = requests[0]
                    payload = json.loads(request.read_text())
                    received.append(payload)
                    reply = {"protocol": 1, "id": payload["id"], "ok": True}
                    temporary = self.control / "server.tmp"
                    temporary.write_text(json.dumps(reply))
                    temporary.replace(self.control / f"{payload['id']}.response.json")
                    request.unlink(missing_ok=True)
                    return
                time.sleep(.01)

        worker = threading.Thread(target=server, daemon=True)
        worker.start()
        try:
            result = azaharctl.call(self.run, "pause", 3)
        finally:
            worker.join(4)
        self.assertTrue(result["ok"])
        self.assertEqual(received[0]["command"], "pause")
        self.assertEqual(list(self.control.iterdir()), [])

    def test_input_encoding(self):
        result = azaharctl.input_payload(["A", "R", "A"], (0, 1), (319, 239), 24)
        self.assertEqual(result["buttons"], 0x101)
        self.assertEqual(result["circle_y"], 154)
        self.assertTrue(result["touch"])
        self.assertEqual(result["touch_x"], 319)
        self.assertEqual(result["polls"], 24)
        diag = azaharctl.input_payload([], (.70710678, .70710678), None, 1)
        self.assertLessEqual(diag["circle_x"]**2 + diag["circle_y"]**2, 154**2)
        self.assertFalse(diag["touch"])

    def test_invalid_input(self):
        for circle, touch, polls in [((1, 1), None, 1), ((float("nan"), 0), None, 1),
                                     ((0, 0), (320, 0), 1), ((0, 0), None, 0),
                                     ((0, 0), None, 7021)]:
            with self.subTest(circle=circle, touch=touch, polls=polls), self.assertRaises(ValueError):
                azaharctl.input_payload([], circle, touch, polls)


if __name__ == "__main__":
    unittest.main()
