import tempfile
import unittest
from pathlib import Path
from hmi_build_cache import fingerprint, cache_hit, record_success

class CacheTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.source = self.root / "source"
        self.output = self.root / "output"
        self.record = self.root / "cache.json"
        self.source.write_bytes(b"source")
        self.output.write_bytes(b"output")

    def key(self, version="1", target="5"):
        return fingerprint(self.root, ["source"], {"NXWright": version}, "tft", target)

    def test_hit_and_invalidation(self):
        key = self.key()
        self.assertFalse(cache_hit(self.root, self.record, key, ["output"]))
        record_success(self.root, self.record, key, ["output"])
        self.assertTrue(cache_hit(self.root, self.record, key, ["output"]))
        self.assertFalse(cache_hit(self.root, self.record, self.key("2"), ["output"]))
        self.assertFalse(cache_hit(self.root, self.record, self.key(target="7"), ["output"]))
        self.source.write_bytes(b"changed")
        self.assertFalse(cache_hit(self.root, self.record, self.key(), ["output"]))
        self.output.write_bytes(b"changed")
        self.assertFalse(cache_hit(self.root, self.record, key, ["output"]))
        self.output.unlink()
        self.assertFalse(cache_hit(self.root, self.record, key, ["output"]))

    def test_corrupt_record(self):
        self.record.write_text("{invalid")
        self.assertFalse(cache_hit(self.root, self.record, self.key(), ["output"]))

    def test_missing_input(self):
        self.source.unlink()
        with self.assertRaises(ValueError):
            self.key()

    def test_empty_tool_version(self):
        with self.assertRaises(ValueError):
            self.key("")

if __name__ == "__main__":
    unittest.main()
