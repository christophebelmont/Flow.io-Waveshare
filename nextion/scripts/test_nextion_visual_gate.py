#!/usr/bin/env python3
"""Regression tests for the owner-approved source lock and CI no-publish gate."""
from __future__ import annotations
import copy
import json
from pathlib import Path
from visual_reference_gate import ROOT, validate_source, verify_read_only_workflows, MANIFEST


def main():
    conf = json.loads(MANIFEST.read_text(encoding="utf-8"))
    validate_source()
    verify_read_only_workflows()
    broken = copy.deepcopy(conf)
    broken["working_artwork"]["sha256"] = "0"*64
    try:
        validate_source(manifest=broken)
    except RuntimeError as err:
        assert "ARTWORK CHANGED" in str(err), err
    else:
        raise AssertionError("Mismatched artwork SHA incorrectly passed")
    old = copy.deepcopy(conf)
    old["working_artwork"]["path"] = "nextion/skins/anim-artwork-800x480.avif"
    try:
        validate_source(manifest=old)
    except RuntimeError:
        pass
    else:
        raise AssertionError("Old artwork incorrectly passed approval gate")
    print("PASS: source pin + SHA mismatch + stale image + read-only workflows")


if __name__ == "__main__":
    main()
