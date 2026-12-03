"""Check the actual release workflows without compiling the emulator."""
import importlib.util
import os
import pathlib
import subprocess
import tempfile
import unittest
import yaml

ROOT = pathlib.Path(__file__).resolve().parents[2]
def load(name):
    return yaml.load((ROOT / ".github/workflows" / name).read_text(), Loader=yaml.BaseLoader)

class ReleaseEfficiency(unittest.TestCase):
    def setUp(self):
        self.w = load("yw-release.yml")
        self.jobs = self.w["jobs"]

    def step(self, job, name):
        return next(s for s in self.jobs[job]["steps"] if s.get("name") == name)

    def test_linux_cross_release_cache(self):
        for name in ("Find ccache from previous successful release", "Download cross-release compiler cache",
                     "Export compiler cache for future release branches"):
            self.assertIn("yw-ccache-v1-linux-", str(self.step("linux-appimage", name)))

    def test_windows_fingerprint_after_install(self):
        steps = self.jobs["windows-msys2"]["steps"]
        pos = next(i for i,s in enumerate(steps) if s.get("uses") == "msys2/setup-msys2@v2")
        finger = steps.index(self.step("windows-msys2", "Fingerprint installed Windows toolchain"))
        restore = steps.index(self.step("windows-msys2", "Restore compiler cache"))
        self.assertLess(pos, finger)
        self.assertLess(finger, restore)
        self.assertIn("steps.toolchain.outputs.fingerprint", str(steps[restore]))

    def test_macos_launchers(self):
        env = self.jobs["macos-arch"]["env"]
        self.assertEqual(env["CMAKE_C_COMPILER_LAUNCHER"], "ccache")
        self.assertEqual(env["CMAKE_CXX_COMPILER_LAUNCHER"], "ccache")

    def test_android_caches_separate(self):
        self.assertNotIn("CCACHE_DIR", self.step("android", "Restore Gradle dependency cache")["with"]["path"])
        self.assertNotIn(".gradle", self.step("android", "Restore native compiler cache")["with"]["path"])
        self.assertIn("2000M", self.step("android", "Bound compiler cache storage and reset per-run statistics")["run"])

    def test_verified_publication_unchanged_contract(self):
        self.assertIn("should_publish == 'true'", self.jobs["publish"]["if"])
        self.assertIn("verify-yw-arch-package.py", str(self.jobs["verify-assets"]))
        self.assertIn("verified-release-payload", str(self.jobs["verify-assets"]))
        p = load("yw-publish-verified.yml")
        self.assertIn("dry_run_id", str(p))
        self.assertIn("source_run_id", str(p["jobs"]["publish-pacman"]))
        self.assertEqual(self.jobs["android"]["env"]["ANDROID_REQUIRE_RELEASE_SIGNING"],
                         "${{ startsWith(github.ref, 'refs/heads/release/yw-v') || needs.prepare.outputs.should_publish == 'true' }}")

    def test_rest_fallback_provenance(self):
        spec = importlib.util.spec_from_file_location("cache_fallback", ROOT / ".github/scripts/find-cross-release-ccache.py")
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        def artifact(i, repo=1, head=1, branch="release/yw-v0.6.1", expired=False):
            return {"id": i+100, "created_at": str(i).zfill(3), "expired": expired,
                    "workflow_run": {"id": i, "repository_id": repo, "head_repository_id": head, "head_branch": branch}}
        valid = {"status": "completed", "conclusion": "success", "event": "push",
                 "head_branch": "release/yw-v0.6.1", "path": ".github/workflows/yw-release.yml"}
        artifacts = [artifact(1), artifact(2), artifact(3, head=2), artifact(4, branch="evil"),
                     artifact(5, expired=True), artifact(6), artifact(7)]
        runs = {1: valid, 2: dict(valid, event="pull_request"), 6: dict(valid, conclusion="failure")}
        self.assertEqual(m.choose(artifacts, runs.__getitem__, "7"), 1)
        self.assertIsNone(m.choose(artifacts, runs.__getitem__, "1"))

    def test_prepare_policy_behavior(self):
        policy = self.step("prepare", "Validate target, branch, and release policy")["run"]
        with tempfile.TemporaryDirectory() as td:
            path = pathlib.Path(td)
            def git(*args):
                return subprocess.check_output(["git", "-C", td, *args], text=True, stderr=subprocess.DEVNULL).strip()
            git("init", "-q")
            git("config", "user.name", "CI test")
            git("config", "user.email", "ci@example.invalid")
            def commit(name, content):
                f = path / name
                f.parent.mkdir(parents=True, exist_ok=True)
                f.write_text(content)
                git("add", ".")
                git("commit", "-qm", name)
                return git("rev-parse", "HEAD")
            before = commit("src/core/example.cpp", "old")
            ci = commit(".github/workflows/yw-release.yml", "ci")
            source = commit("src/core/example.cpp", "new")
            def check(old, sha, branch, event, target="", dry=""):
                out = path / "result"
                out.unlink(missing_ok=True)
                env = dict(os.environ, GITHUB_OUTPUT=str(out), GITHUB_SHA=sha, BEFORE_SHA=old,
                           GITHUB_REF_NAME=branch, GITHUB_EVENT_NAME=event, REQUESTED_BUILD_TARGET=target,
                           REQUESTED_DRY_RUN=dry)
                subprocess.run(["bash", "-c", policy], cwd=td, env=env, check=True, capture_output=True, text=True)
                return dict(line.split("=", 1) for line in out.read_text().splitlines())
            self.assertEqual(check(before, ci, "integration/yw", "push")["build_target"], "none")
            self.assertEqual(check(before, source, "integration/yw", "push")["build_target"], "android")
            self.assertEqual(check("0"*40, source, "integration/yw", "push")["build_target"], "android")
            self.assertEqual(check(before, source, "integration/yw", "workflow_dispatch", "android", "true")["build_target"], "android")
            r = check(before, source, "release/yw-v0.6.2", "push")
            self.assertEqual(r["build_target"], "all")
            self.assertEqual(r["should_publish"], "false")

    def test_ci_only_paths_are_covered(self):
        ignored = set(load("build.yml")["on"]["pull_request"]["paths-ignore"])
        covered = set(load("yw-ci-efficiency.yml")["on"]["pull_request"]["paths"])
        self.assertEqual(ignored, covered)
        self.assertFalse(any(p.startswith("src/") or p.startswith(".ci/") for p in ignored))
        policy = self.step("prepare", "Validate target, branch, and release policy")["run"]
        for p in ignored:
            self.assertIn(p, policy)
        self.assertIn("build_target=none", policy)
        self.assertIn("build_target == 'all'", self.jobs["verify-assets"]["if"])
        self.assertIn("build_target == 'android'", self.jobs["android"]["if"])
        subprocess.run(["bash", "-n"], input=policy, text=True, check=True)

if __name__ == "__main__":
    unittest.main(verbosity=2)
