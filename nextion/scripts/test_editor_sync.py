#!/usr/bin/env python3
"""Exercise the Editor provenance guard against a real isolated Git history."""
from pathlib import Path
import subprocess
import tempfile
import unittest

from check_editor_sync import MODELS, ensure


class EditorSyncTest(unittest.TestCase):
    def test_target_scope_and_blocking(self):
        with tempfile.TemporaryDirectory(prefix="nextion-sync-test-") as folder:
            root = Path(folder)

            def git(*args):
                subprocess.run(["git", "-C", str(root), *args], check=True,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)

            def commit(message):
                git("add", ".")
                git("-c", "user.name=Nextion test", "-c", "user.email=test@example.invalid",
                    "commit", "-m", message)

            git("init")
            hmis = {}
            for model in MODELS:
                source = root / f"nextion/tests/{model}/7.0.0/source/app.toml"
                source.parent.mkdir(parents=True)
                source.write_text('format = 1\n')
                hmi = root / f"nextion/releases/7.0.0/FlowIO_Nextion_{model}-7.0.0.HMI"
                hmi.parent.mkdir(parents=True, exist_ok=True)
                hmi.write_bytes(b"initial")
                hmis[model] = hmi
            commit("synchronized sources")
            ensure(root)

            # An unrelated 3.5-inch HMI must still block three-model exports,
            # but does not participate in a build of the single 5/7 source.
            hmis[MODELS[0]].write_bytes(b"Editor update")
            commit("small Editor update")
            with self.assertRaisesRegex(RuntimeError, "newer than"):
                ensure(root)
            ensure(root, (MODELS[1],))

            # Scoping is not a bypass: both dirty and newer shared HMIs fail.
            hmis[MODELS[1]].write_bytes(b"shared Editor update")
            with self.assertRaisesRegex(RuntimeError, "uncommitted changes"):
                ensure(root, (MODELS[1],))
            commit("shared Editor update")
            with self.assertRaisesRegex(RuntimeError, "newer than"):
                ensure(root, (MODELS[1],))
            with self.assertRaises(ValueError):
                ensure(root, ())


if __name__ == "__main__":
    unittest.main()
