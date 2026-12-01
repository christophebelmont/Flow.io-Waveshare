#!/usr/bin/env python3
"""Host-only checks for the original one-slot RemoteDisplay migration guard."""
from pathlib import Path
import runpy
import struct
import tempfile

ROOT = Path(__file__).resolve().parents[2]
upgrade = runpy.run_path(str(ROOT / "scripts/flash_remote_legacy_single_slot.py"))
entry = upgrade["ENTRY"]
valid_layout = upgrade["legacy_partition_layout"]
check_image = upgrade["check_image"]

table = bytearray(b"\xff" * 0x1000)
parts = [
    ("nvs", 1, 2, 0x9000, 0x5000),
    ("otadata", 1, 0, 0xE000, 0x2000),
    ("app0", 0, 0x10, 0x10000, 0x200000),
    ("spiffs", 1, 0x82, 0x210000, 0x1E0000),
    ("coredump", 1, 3, 0x3F0000, 0x10000),
]
for i, (name, kind, subtype, offset, size) in enumerate(parts):
    entry.pack_into(
        table, i * entry.size, 0x50AA, kind, subtype, offset,
        size, name.encode("ascii").ljust(16, b"\x00"), 0,
    )
assert valid_layout(bytes(table))
with_md5 = bytearray(table)
entry.pack_into(with_md5, len(parts) * entry.size, 0xEBEB, 0, 0, 0, 0, b"".ljust(16, b"\x00"), 0)
assert valid_layout(bytes(with_md5)), "ESP-IDF MD5 partition trailer must be supported"

def must_reject_layout(binary):
    assert not valid_layout(bytes(binary))

dual_slot = bytearray(table)
entry.pack_into(
    dual_slot, 2 * entry.size, 0x50AA, 0, 0x10, 0x10000, 0x180000,
    b"app0".ljust(16, b"\x00"), 0,
)
must_reject_layout(dual_slot)

broken = bytearray(table)
broken[0] = 0x00
must_reject_layout(broken)

def must_reject_image(blob, path):
    path.write_bytes(blob)
    try:
        check_image(path)
    except ValueError:
        pass
    else:
        raise AssertionError("Invalid image was accepted")

with tempfile.TemporaryDirectory(prefix="remote-single-slot-test-") as directory:
    path = Path(directory) / "firmware.bin"
    image = bytearray(4096)
    image[0] = 0xE9
    struct.pack_into("<H", image, 12, 0)
    struct.pack_into("<I", image, 32, 0xABCD5432)
    path.write_bytes(image)
    assert check_image(path) == image
    wrong_chip = bytearray(image)
    struct.pack_into("<H", wrong_chip, 12, 9)
    must_reject_image(wrong_chip, path)
    wrong_app = bytearray(image)
    struct.pack_into("<I", wrong_app, 32, 0)
    must_reject_image(wrong_app, path)
    must_reject_image(bytes(image[:512]), path)

print("PASS: original one-slot layout accepted; dual-slot and corrupt layouts rejected")
print("PASS: classic ESP32 app accepted; ESP32-S3, bootloader and small images rejected")
