import json
from pathlib import Path
import sys
import struct
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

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

    def test_capture_dimensions_and_path(self):
        request_id = "a" * 32
        name = request_id + ".capture.png"
        path = self.control / name
        reply = {"ok": True, "id": request_id, "capture": name}
        for screen, scale, dimensions in [("top", 1, (400, 240)),
                                           ("bottom", 2, (640, 480)),
                                           ("both", 3, (1200, 1440))]:
            path.write_bytes(b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR"
                             + struct.pack(">II", *dimensions))
            with patch.object(azaharctl, "call", return_value=reply.copy()) as call:
                result = azaharctl.capture(self.run, screen, scale, 1)
                self.assertTrue(result["completed"])
                self.assertEqual(result["path"], str(path))
                self.assertEqual((result["width"], result["height"]), dimensions)
                call.assert_called_once_with(self.run, "screenshot", 1,
                                             {"screen": screen, "scale": scale})

    def test_capture_rejects_wrong_dimensions_and_path(self):
        request_id = "b" * 32
        name = request_id + ".capture.png"
        (self.control / name).write_bytes(b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR"
                                         + struct.pack(">II", 1, 1))
        with patch.object(azaharctl, "call", return_value={
                "ok": True, "id": request_id, "capture": name}):
            with self.assertRaises(ValueError):
                azaharctl.capture(self.run, "top", 1, 1)
        with patch.object(azaharctl, "call", return_value={
                "ok": True, "id": request_id, "capture": "../../wrong.png"}):
            with self.assertRaises(ValueError):
                azaharctl.capture(self.run, "top", 1, 1)

    def test_capture_timeout_and_failure(self):
        request_id = "c" * 32
        reply = {"ok": True, "id": request_id, "capture": request_id + ".capture.png"}
        with patch.object(azaharctl, "call", return_value=reply):
            with self.assertRaises(TimeoutError):
                azaharctl.capture(self.run, "both", 1, .1)
            (self.control / (request_id + ".capture-error")).write_text("PNG capture failed")
            with self.assertRaisesRegex(RuntimeError, "PNG capture failed"):
                azaharctl.capture(self.run, "both", 1, 1)

    def test_confirmed_frame_step(self):
        def status(boundary, waiting=True):
            return {"ok": True, "active": True, "paused": True,
                    "frame_waiting": waiting, "frame_boundary": str(boundary)}
        replies = [status(4), {"ok": True, "frame_boundary": "4"},
                   status(4, False), status(5),
                   {"ok": True, "frame_boundary": "5"}, status(6)]
        with patch.object(azaharctl, "call", side_effect=replies):
            result = azaharctl.advance(self.run, 2, 2)
        self.assertTrue(result["completed"])
        self.assertEqual(result["frames_completed"], 2)
        self.assertEqual(result["frame_boundary"], "6")

    def test_frame_overshoot_is_not_success(self):
        replies = [{"ok": True, "active": True, "paused": True,
                    "frame_waiting": True, "frame_boundary": "4"},
                   {"ok": True, "frame_boundary": "4"},
                   {"ok": True, "active": True, "paused": True,
                    "frame_waiting": True, "frame_boundary": "6"}]
        with patch.object(azaharctl, "call", side_effect=replies):
            with self.assertRaisesRegex(RuntimeError, "overshot"):
                azaharctl.advance(self.run, 1, 2)

    def test_state_completion_and_failure(self):
        for phase in ("completed", "failed"):
            replies = [{"ok": True, "state_id": "42"},
                       {"ok": True, "active": True,
                        "state_request": {"id": "42", "phase": "pending"}},
                       {"ok": True, "active": True,
                        "state_request": {"id": "42", "phase": phase, "error": "test error"}}]
            with patch.object(azaharctl, "call", side_effect=replies):
                result = azaharctl.state_operation(self.run, "state-save", 1, 2)
            self.assertEqual(result["completed"], phase == "completed")
            self.assertEqual(result["ok"], phase == "completed")

    def test_state_superseded(self):
        replies = [{"ok": True, "state_id": "42"},
                   {"ok": True, "active": True,
                    "state_request": {"id": "43", "phase": "completed"}}]
        with patch.object(azaharctl, "call", side_effect=replies):
            with self.assertRaisesRegex(RuntimeError, "superseded"):
                azaharctl.state_operation(self.run, "state-load", 1, 2)


if __name__ == "__main__":
    unittest.main()
