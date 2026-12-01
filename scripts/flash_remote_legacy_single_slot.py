#!/usr/bin/env python3
"""USB-only upgrade for the original single-app-slot RemoteDisplay 0.7.1.

This DOES NOT enable OTA on existing single-slot firmware. It replaces only
app0 at 0x10000, retaining bootloader, partition table, NVS and filesystem.
Requires physical ESP32 serial/USB access and the matching classic ESP32 .bin.
"""
from __future__ import annotations

import argparse
from datetime import datetime
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


TABLE_OFFSET = 0x8000
TABLE_SIZE = 0x1000
APP_OFFSET = 0x10000
APP_SIZE = 0x200000
NVS_OFFSET = 0x9000
NVS_SIZE = 0x5000
DEFAULT_IMAGE = Path(".pio/build/NextionRemoteDisplay/firmware.bin")
ENTRY = struct.Struct("<HBBII16sI")


def legacy_partition_layout(table: bytes) -> bool:
    """Require the exact November 4, 2026 single-slot RemoteDisplay layout."""
    partitions = {}
    for offset in range(0, len(table) - ENTRY.size + 1, ENTRY.size):
        magic, kind, subtype, start, size, name, _flags = ENTRY.unpack_from(table, offset)
        # Partition generators may append an MD5 entry (magic 0xEBEB)
        # before the erased 0xFFFF terminator.
        if magic in (0xFFFF, 0xEBEB):
            break
        if magic != 0x50AA:
            return False
        label = name.split(b"\x00", 1)[0].decode("ascii", "replace")
        partitions[label] = (kind, subtype, start, size)
    return (
        partitions.get("nvs") == (1, 2, 0x9000, 0x5000)
        and partitions.get("otadata") == (1, 0, 0xE000, 0x2000)
        and partitions.get("app0") == (0, 0x10, APP_OFFSET, APP_SIZE)
        and partitions.get("spiffs") == (1, 0x82, 0x210000, 0x1E0000)
        and partitions.get("coredump") == (1, 3, 0x3F0000, 0x10000)
        and "app1" not in partitions
        and len(partitions) == 5
    )


def run_esptool(port: str, baud: int, *args: object) -> None:
    command = [
        sys.executable, "-m", "esptool", "--chip", "esp32",
        "--port", port, "--baud", str(baud), *map(str, args),
    ]
    print("+", " ".join(command), flush=True)
    subprocess.run(command, check=True)


def check_image(path: Path) -> bytes:
    if not path.is_file():
        raise ValueError(f"Firmware not found: {path}. Build with pio run -e NextionRemoteDisplay.")
    data = path.read_bytes()
    if not 4096 <= len(data) <= APP_SIZE:
        raise ValueError(f"Firmware size {len(data)} outside the 4 KiB..2 MiB single-slot limit")
    if data[0] != 0xE9:
        raise ValueError("File is not an ESP32 application image (invalid magic 0xE9)")
    # ESP32 image header (24 bytes) and segment header (8 bytes).
    # Chip ID 0 = classic ESP32; ESP32-S3 is not compatible with this target.
    if struct.unpack_from("<H", data, 12)[0] != 0:
        raise ValueError("Wrong target chip: expected classic ESP32, not ESP32-S3")
    # At offset 0x20, application images begin with esp_app_desc_t magic.
    # Reject bootloader images and arbitrary data even if their first byte is E9.
    if struct.unpack_from("<I", data, 32)[0] != 0xABCD5432:
        raise ValueError("Missing ESP32 app descriptor; refusing non-application image")
    return data


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="ESP32 USB/serial port (e.g. COM6 or /dev/ttyUSB0)")
    parser.add_argument("--baud", type=int, default=460800)
    parser.add_argument("--firmware", type=Path, default=DEFAULT_IMAGE)
    parser.add_argument("--dry-run", action="store_true", help="Validate the image only; no device access")
    parser.add_argument("--yes", action="store_true", help="Confirm serial flashing after backups")
    args = parser.parse_args()
    if not args.dry_run and not args.port:
        parser.error("--port is required without --dry-run")
    if args.baud < 9600 or args.baud > 921600:
        parser.error("--baud must be between 9600 and 921600")

    image = check_image(args.firmware)
    digest = hashlib.sha256(image).hexdigest()
    print(f"Firmware: {args.firmware} ({len(image)} bytes, SHA-256 {digest})")
    print("Target: original RemoteDisplay 0.7.1 single-slot partition layout")
    print("Only app0 is written; partition table and NVS are NOT erased or replaced.")
    print("This operation requires USB and does NOT enable future OTA in single-slot mode.")
    if args.dry_run:
        print("DRY RUN: image size and format OK; device partitions not inspected.")
        return 0

    stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
    backup = Path(".pio") / "remote-single-slot-backups" / stamp
    backup.mkdir(parents=True, exist_ok=False)
    table_file = backup / "partitions.bin"
    nvs_file = backup / "nvs.bin"
    old_app_file = backup / "app0-original.bin"
    print(f"Backups: {backup} (NVS can contain Wi-Fi secrets; do not share)")
    run_esptool(args.port, args.baud, "read_flash", TABLE_OFFSET, TABLE_SIZE, table_file)
    if not legacy_partition_layout(table_file.read_bytes()):
        raise RuntimeError(
            "Unexpected partition layout. No flash performed. "
            "This tool is only for the original one-slot 0.7.1."
        )
    run_esptool(args.port, args.baud, "read_flash", NVS_OFFSET, NVS_SIZE, nvs_file)
    run_esptool(args.port, args.baud, "read_flash", APP_OFFSET, APP_SIZE, old_app_file)
    print("Original app, NVS and partition-table backups completed.")

    if not args.yes:
        print("No changes made. Run again with --yes to write the firmware.")
        return 0
    run_esptool(args.port, args.baud, "write_flash", APP_OFFSET, args.firmware)
    with tempfile.TemporaryDirectory(prefix="remote-flash-verify-") as directory:
        readback = Path(directory) / "firmware-readback.bin"
        run_esptool(args.port, args.baud, "read_flash", APP_OFFSET, len(image), readback)
        if hashlib.sha256(readback.read_bytes()).digest() != hashlib.sha256(image).digest():
            raise RuntimeError("Read-back SHA-256 mismatch! Keep backups for USB recovery.")
    print("SUCCESS: app0 programmed and verified. NVS/partition table left unchanged.")
    print("Single-slot firmware has no inactive OTA app partition; further upgrades require USB.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (ValueError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        sys.exit(1)
