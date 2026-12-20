"""Regression tests for local package and GitHub release numbering."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import release_number as release


class ReleaseNumberTests(unittest.TestCase):
    version = "2026.12.15"

    def test_legacy_package_and_other_versions_do_not_reserve_numbers(self):
        packages = {self.version, "2026.12.14.99"}
        tags = {"v2026.12.15", "v2026.12.16.42"}
        self.assertEqual(release.select_number(self.version, packages, tags), 1)

    def test_local_packages_include_untracked_and_sparse_entries(self):
        with TemporaryDirectory() as root, patch.object(release, "ROOT", Path(root)):
            (Path(root) / "binary" / "2026.12.15.9").mkdir(parents=True)
            with patch.object(release, "git", return_value="binary/2026.12.15.10/LICENSE\0"):
                packages = release.local_packages()
        self.assertEqual(packages, {"2026.12.15.9", "2026.12.15.10"})
        self.assertEqual(release.select_number(self.version, packages, {"v2026.12.15.8"}), 11)

    def test_remote_inventory_includes_drafts_and_legacy_tags(self):
        pages = '[[{"tag_name":"v2026.12.15.7"}],[{"tag_name":"v2026.12.15.12","draft":true}]]'
        refs = "abc\trefs/tags/v2026.12.15-beta.11"
        with patch.object(release.subprocess, "check_output", side_effect=["origin", "owner/repo", pages, refs]):
            repo, tags = release.remote_inventory()
        self.assertEqual(repo, "owner/repo")
        self.assertEqual(release.select_number(self.version, set(), tags), 13)
        tags.remove("v2026.12.15.12")
        self.assertEqual(release.select_number(self.version, set(), tags), 12)

    def test_forced_number_must_be_valid_and_free(self):
        packages = {"2026.12.15.3"}
        tags = {"v2026.12.15.4", "v2026.12.15-beta.5"}
        for number in ("0", "01", "-1", "x", "3", "4", "5"):
            with self.subTest(number=number), self.assertRaises(RuntimeError):
                release.select_number(self.version, packages, tags, number)
        self.assertEqual(release.select_number(self.version, packages, tags, "2"), 2)


if __name__ == "__main__":
    unittest.main()
