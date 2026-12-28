import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "setup"))
import find_verified_build as builds
import verify_release as release


VERSION = "3.0.3"
COMMIT = "abc1234"
HISTORY = f"## {VERSION}\n* Changes\n"
ARM64 = (b"\xcf\xfa\xed\xfe\x0c\0\0\x01\0" + VERSION.encode() +
         b"\0https://github.com/iMiKED/apk-icon-editor/commit/" + COMMIT.encode())


class ReleaseChecks(unittest.TestCase):
    def test_workflow_version_matches_qmake(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / "src").mkdir()
            (root / "src/apk-icon-editor.pro").write_text(
                f"TARGET = {release.APP}\nVERSION = {VERSION}\nAPP_VERSION = {VERSION}\n")
            workflow = root / ".github/workflows/build.yml"
            workflow.parent.mkdir(parents=True)
            workflow.write_text("env:\n  APP_VERSION: 3.0.2\n")
            with self.assertRaisesRegex(ValueError, "build.yml: expected"):
                release.check_sources(root, VERSION, f"v{VERSION}")

    def test_tag_must_match_exactly(self):
        for tag in ("v3.0.30", "3.0.3", "v3.0.3-beta1", ""):
            with self.subTest(tag=tag), self.assertRaisesRegex(ValueError, "Expected tag"):
                release.check_sources(release.ROOT, VERSION, tag)

    def test_prerelease_rpm_revision(self):
        names = release.package_names("3.0.0-beta4.1")
        self.assertIn("apk-icon-editor-reborn-3.0.0-0.beta4.1.fc40.x86_64.rpm", names)
        self.assertIn("apk-icon-editor-reborn_3.0.0-beta4.1_win64.zip", names)

    def test_executable_must_match_architecture_version_and_commit(self):
        release.check_executable(ARM64, "arm64", VERSION, COMMIT)
        for kind in ("x86_64", "windows", "linux"):
            with self.subTest(kind=kind), self.assertRaises(ValueError):
                release.check_executable(ARM64, kind, VERSION, COMMIT)
        with self.assertRaisesRegex(ValueError, "application version"):
            release.check_executable(ARM64, "arm64", "3.0.2", COMMIT)
        with self.assertRaisesRegex(ValueError, "About"):
            release.check_executable(ARM64, "arm64", VERSION, "1234567")

    def test_nested_release_notes_are_forbidden(self):
        for name in (b"./usr/share/app/release-notes/v3.md", b"Release-Notes\\v3.md"):
            with patch("subprocess.check_output", return_value=name):
                with self.assertRaisesRegex(ValueError, "release notes"):
                    release.archive(Path("app.zip"), "windows", VERSION)

    def test_preview_mask_runtime_in_desktop_packages(self):
        mac = f"{release.TITLE}.app/Contents/"
        for kind, plugin, library in (
            ("windows", "imageformats/qwebp.dll", "Qt6Svg.dll"),
            ("arm64", mac + "PlugIns/imageformats/libqwebp.dylib",
             mac + "Frameworks/QtSvg.framework/Versions/A/QtSvg"),
        ):
            members = {plugin}
            with self.subTest(kind=kind), patch.object(release, "check_plist"), \
                    patch.object(release, "archive", return_value=(members, lambda _: b"")):
                with self.assertRaisesRegex(ValueError, "Qt SVG"):
                    release.check_package(Path("app.zip"), kind, VERSION, COMMIT, HISTORY, [])
                members.add(library)
                with self.assertRaisesRegex(ValueError, "executable"):
                    release.check_package(Path("app.zip"), kind, VERSION, COMMIT, HISTORY, [])

    def test_history_allows_crlf_but_not_stale_content(self):
        root = f"linux/share/{release.APP}/"
        files = {
            "linux/bin/" + release.APP: b"\x7fELF\x02\x01" + bytes(12) + b"\x3e\0" + ARM64,
            root + "versions.txt": HISTORY.replace("\n", "\r\n").encode(),
            root + "apktool.jar": b"jar",
            root + "signer/apksigner.jar": b"jar",
        }
        with patch.object(release, "archive", return_value=(files, files.__getitem__)):
            release.check_package(Path("linux.tar.gz"), "linux", VERSION, COMMIT, HISTORY, [])
            with self.assertRaisesRegex(ValueError, "versions.txt"):
                release.check_package(Path("linux.tar.gz"), "linux", VERSION, COMMIT, "old", [])


class VerifiedBuild(unittest.TestCase):
    repo = "owner/project"
    sha = "a" * 40

    def setUp(self):
        self.run = {
            "id": 42, "path": ".github/workflows/build.yml", "status": "completed",
            "conclusion": "success", "event": "push", "head_branch": "master", "head_sha": self.sha,
            "repository": {"full_name": self.repo}, "head_repository": {"full_name": self.repo},
        }
        names = [f"{release.APP}-{VERSION}{suffix}" for suffix in
                 ("-win64", "-linux", "-rpm", "_macos-x86_64", "_macos-arm64")]
        self.items = [{"name": name, "expired": False, "size_in_bytes": 10,
                       "workflow_run": {"id": 42, "head_sha": self.sha}}
                      for name in names + ["SHA256SUMS"]]

    def lookup(self, run, items):
        with patch.object(builds, "api", side_effect=[
            {"workflow_runs": [run]}, {"total_count": len(items), "artifacts": items},
        ]):
            return builds.find_build(self.repo, self.sha, VERSION)

    def test_complete_set_from_matching_master_push(self):
        self.assertEqual(self.lookup(self.run, self.items), 42)
        with patch.object(builds, "api", return_value={"workflow_runs": []}):
            self.assertIsNone(builds.find_build(self.repo, self.sha, VERSION))
        with self.assertRaisesRegex(ValueError, "full commit"):
            builds.find_build(self.repo, self.sha[:7], VERSION)

    def test_different_commit_branch_repository_or_workflow(self):
        for field, value in (("head_sha", self.sha[:-1] + "b"), ("head_branch", "feature/test"),
                             ("event", "pull_request"), ("event", "workflow_dispatch"),
                             ("status", "in_progress"), ("conclusion", "failure"),
                             ("head_repository", {"full_name": "other/fork"}),
                             ("path", ".github/workflows/other.yml")):
            with self.subTest(field=field, value=value):
                self.assertIsNone(self.lookup({**self.run, field: value}, self.items))

    def test_unavailable_or_mixed_artifacts_force_rebuild(self):
        for field, value in (("expired", True), ("size_in_bytes", 0), ("name", "other-version"),
                             ("workflow_run", {"id": 41, "head_sha": self.sha}),
                             ("workflow_run", {"id": 42, "head_sha": "b" * 40})):
            with self.subTest(field=field, value=value):
                changed = {**self.items[0], field: value}
                self.assertIsNone(self.lookup(self.run, [changed, *self.items[1:]]))
        self.assertIsNone(self.lookup(self.run, self.items[:-1]))
        self.assertIsNone(self.lookup(self.run, self.items + self.items[:1]))


class ReleaseBundle(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.dist = Path(temp.name) / "dist"
        self.output = Path(temp.name) / "verified"
        self.names = release.package_names(VERSION)
        for name, kind in self.names.items():
            package = self.dist / kind / name
            package.parent.mkdir(parents=True, exist_ok=True)
            package.write_bytes(name.encode())

    def stage(self):
        release.stage_packages(self.dist, self.output, VERSION, COMMIT, HISTORY, [])

    def test_unexpected_duplicate_missing_and_empty_files(self):
        name = f"{release.APP}_{VERSION}_win64.zip"
        path = self.dist / "windows" / name
        extra = self.dist / "unexpected.src.rpm"
        extra.write_bytes(b"old")
        with self.assertRaisesRegex(ValueError, "Unexpected package"):
            self.stage()
        duplicate = extra.rename(self.dist / name)
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            self.stage()
        duplicate.unlink()
        path.write_bytes(b"")
        with self.assertRaisesRegex(ValueError, "Empty"):
            self.stage()
        path.unlink()
        with self.assertRaisesRegex(ValueError, "Missing"):
            self.stage()
        self.assertFalse(self.output.exists())

    def test_last_invalid_package_prevents_staging(self):
        with patch.object(release, "check_package", side_effect=[None] * 7 + [ValueError("stale")]):
            with self.assertRaisesRegex(ValueError, "stale"):
                self.stage()
        self.assertFalse(self.output.exists())

    def test_checksums_match_flattened_files(self):
        with patch.object(release, "check_package"):
            self.stage()
        self.assertEqual(len(self.names), 8)
        expected = ""
        for name in sorted(self.names):
            self.assertEqual((self.output / name).read_bytes(), name.encode())
            expected += f"{hashlib.sha256(name.encode()).hexdigest()}  {name}\n"
        self.assertEqual((self.output / "SHA256SUMS").read_bytes(), expected.encode())
