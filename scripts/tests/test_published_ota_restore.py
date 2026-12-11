"""Clean-checkout restoration of archived OTA artifacts and corruption guards."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from restore_published_ota import restore_published_ota


class PublishedOtaRestore(unittest.TestCase):
    def test_seed_and_local_build(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            archive = root / 'ota/published/binary'
            archive.mkdir(parents=True)
            archived = archive / 'flowios3-2.0.1.bin'
            archived.write_bytes(b'old')
            remote = root / 'ota/published/NextionRemoteDisplay/binary'
            remote.mkdir(parents=True)
            name = 'FlowIO_RemoteDisplay_ESP32-2026.12.3.bin'
            firmware = remote / name
            firmware.write_bytes(b'published')
            descriptor = {'firmware': {'file': name, 'size': 9, 'sha256': hashlib.sha256(b'published').hexdigest()}}
            (remote / 'manifest.json').write_text(json.dumps(descriptor))
            restore_published_ota(root)
            local = root / 'NextionRemoteDisplay/binary'
            self.assertEqual((root / 'binary'/name).read_bytes(), b'published')
            self.assertEqual((local/name).read_bytes(), b'published')
            self.assertEqual(json.loads((local/'manifest.json').read_text()), descriptor)
            self.assertEqual((root/'binary'/archived.name).read_bytes(), b'old')
            (root/'binary'/archived.name).write_bytes(b'local')
            (local/name).write_bytes(b'local')
            (root/'binary'/name).write_bytes(b'local')
            restore_published_ota(root)
            self.assertEqual((root/'binary'/name).read_bytes(), b'local')
            self.assertEqual((root/'binary'/archived.name).read_bytes(), b'local')
            firmware.write_bytes(b'corrupted')
            with self.assertRaisesRegex(ValueError, 'SHA-256'):
                restore_published_ota(root)


if __name__ == '__main__':
    unittest.main()
