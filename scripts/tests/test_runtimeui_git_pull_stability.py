"""Regression: generated RuntimeUI headers must never block pull after migration."""
from pathlib import Path
import subprocess
import tempfile
import unittest

HEADERS = tuple(
    f"{prefix}/RuntimeUi{name}_Generated.h"
    for prefix in ("src/Core/Generated", "NextionRemoteDisplay/src/Core/Generated")
    for name in ("Manifest", "ManifestJson", "AlarmText")
)


def git(root, *args, check=True):
    return subprocess.run(
        ["git", "-C", str(root), *args],
        capture_output=True, text=True, check=check,
    )


class RuntimeUiGitPullStability(unittest.TestCase):
    def test_tracked_to_generated_migration_and_twenty_pulls(self):
        with tempfile.TemporaryDirectory() as temp:
            upstream = Path(temp) / "upstream"
            checkout = Path(temp) / "checkout"
            upstream.mkdir()
            git(upstream, "init", "-q")
            git(upstream, "config", "user.name", "Flow.io regression")
            git(upstream, "config", "user.email", "test@example.invalid")
            (upstream / "source.txt").write_text("initial", encoding="utf-8")
            for path in HEADERS:
                location = upstream / path
                location.parent.mkdir(parents=True, exist_ok=True)
                location.write_text("old tracked seed\n", encoding="utf-8")
            # OTA manifest remains a tracked clone-time seed.
            (upstream / "binary").mkdir()
            (upstream / "binary/manifest.json").write_text('{"seed":true}\n', encoding="utf-8")
            git(upstream, "add", "-A")
            git(upstream, "commit", "-qm", "initial tracked generated files")
            subprocess.run(["git", "clone", "-q", str(upstream), str(checkout)], check=True)

            # Reproduce two locally regenerated headers, and remote updates.
            for path in HEADERS[:2]:
                (checkout / path).write_text("local regeneration\n", encoding="utf-8")
                (upstream / path).write_text("remote generated update\n", encoding="utf-8")
            git(upstream, "add", "-A")
            git(upstream, "commit", "-qm", "remote edits generated files")
            (upstream / ".gitignore").write_text(
                "\n".join(HEADERS) + "\n", encoding="utf-8"
            )
            git(upstream, "rm", "--cached", "--", *HEADERS)
            git(upstream, "add", ".gitignore")
            git(upstream, "commit", "-qm", "git-ignore generated runtime headers")
            blocked = git(checkout, "pull", "--ff-only", check=False)
            self.assertNotEqual(blocked.returncode, 0)
            self.assertIn("would be overwritten", blocked.stderr + blocked.stdout)

            # One-time recovery only for generated headers; no OTA reset.
            git(checkout, "restore", "--", *HEADERS[:2])
            git(checkout, "pull", "--ff-only")
            self.assertEqual(
                (checkout / "binary/manifest.json").read_text(encoding="utf-8"),
                '{"seed":true}\n',
            )
            for path in HEADERS:
                self.assertEqual(git(checkout, "check-ignore", path).returncode, 0)
                self.assertNotEqual(
                    git(checkout, "ls-files", "--error-unmatch", "--", path,
                        check=False).returncode, 0,
                )

            for cycle in range(1, 21):
                # Simulate both PlatformIO build generators.
                for path in HEADERS:
                    location = checkout / path
                    location.parent.mkdir(parents=True, exist_ok=True)
                    location.write_text(f"generated iteration {cycle}\n", encoding="utf-8")
                (upstream / "source.txt").write_text(str(cycle), encoding="utf-8")
                git(upstream, "add", "source.txt")
                git(upstream, "commit", "-qm", f"source change {cycle}")
                git(checkout, "pull", "--ff-only")
                for path in HEADERS:
                    self.assertEqual(
                        (checkout / path).read_text(encoding="utf-8"),
                        f"generated iteration {cycle}\n",
                    )
                self.assertFalse(git(checkout, "status", "--porcelain").stdout.strip())


if __name__ == "__main__":
    unittest.main()
