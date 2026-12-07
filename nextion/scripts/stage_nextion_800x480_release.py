#!/usr/bin/env python3
"""Stage nxwright-validated 5+7-inch test releases beside the 3.5-inch 7.0.

This is for the fork's DEV (test) branch. It does NOT certify physical screens,
flash an ESP32, or publish anything to an external HTTP server. The canonical
source remains under nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source/.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import shutil
import struct
import sys
import tomllib

ROOT = Path(__file__).resolve().parents[2]
VERSION = "7.0.0"
BASE_NAME = "FlowIO_Nextion_NX8048P050_011-7.0.0"
SOURCE = ROOT / "nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source"
BUILT = ROOT / ".pio/nextion-output/800x480/7.0.0"
RELEASE = ROOT / "nextion/releases/7.0.0"
MODELS = {
    "NX8048P050_011": bytes.fromhex("883d9555"),
    "NX8048P070_011": bytes.fromhex("a7ba27da"),
}
FILES = [
    BASE_NAME + ".HMI",
    "FlowIO_Nextion_NX8048P050_011-7.0.0.tft",
    "FlowIO_Nextion_NX8048P070_011-7.0.0.tft",
]


def sha256(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def verify(source: Path = SOURCE) -> dict:
    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    variables = (source / "pages/globals.page.toml").read_text(encoding="utf-8")
    if app.get("name") != BASE_NAME or app.get("screen") != "NX8048P050":
        raise RuntimeError("Not the shared, versioned 800x480 HMI source")
    if 'txt = "7.0.0"' not in variables:
        raise RuntimeError("Nextion globals.vaVersion.txt is not 7.0.0")

    comp = json.loads((BUILT / "previews/comparison.json").read_text(encoding="utf-8"))
    identity = json.loads((BUILT / "previews/source-code-identity.json").read_text(encoding="utf-8"))
    if not comp.get("no_unexpected_graphical_change") or len(comp.get("pages", [])) != 9:
        raise RuntimeError("Unexpected HMI graphical differences outside approved Wi-Fi slot")
    if (not identity.get("unrelated_code_byte_identical")
            or not identity.get("home_wifi_rssi_change_verified")
            or not identity.get("no_overlap_dummy_removal_verified")
            or not identity.get("dedicated_reboot_event_verified")
            or not identity.get("colored_home_temperature_icons_verified")
            or not identity.get("native_persistent_temperature_pictures_verified")):
        raise RuntimeError("Native Nextion code differs outside approved Wi-Fi and dummy-overlap repairs")
    wifi_atlas = source / "pictures/picture-0014.png"
    if not wifi_atlas.is_file():
        raise RuntimeError("Missing versioned 800x480 Home Wi-Fi RSSI sprite atlas")
    # The stage script must work with stock Python, without Pillow.
    with wifi_atlas.open("rb") as stream:
        png_header = stream.read(24)
    if (png_header[:8] != bytes.fromhex("89504e470d0a1a0a")
            or len(png_header) != 24
            or struct.unpack_from(">II", png_header, 16) != (190, 40)):
        raise RuntimeError("RSSI atlas must be a PNG with five 38x40 frames")

    # All three source RGB atlases are native picture assets (not external
    # fonts or platform-dependent image references). Fail before publishing a
    # TFT if any one is absent or not pixel-size exact.
    png_requirements = {
        "picture-0015.png": (80, 40),       # two colored Home temperature icons
        "picture-0016.png": (336, 324),     # six Config browse-row extensions
        "picture-0017.png": (196, 324),     # kept for historical compatibility
        "picture-0018.png": (40, 40),       # native permanent water icon
        "picture-0019.png": (40, 40),       # native permanent air icon
        "picture-0020.png": (764, 337),    # six Config rows, permanent
        "picture-0021.png": (764, 337),    # six Alarm rows, permanent
        # Six normal/pressed cropped button pictures: each has its own
        # exact wallpaper background at its footer x/y, avoiding dark squares.
        **{f"picture-{i:04}.png": (70,75) for i in range(22,36)}
    }
    for name, dimensions in png_requirements.items():
        path = source / "pictures" / name
        with path.open("rb") as stream:
            header = stream.read(24)
        if (len(header) != 24 or
                header[:8] != bytes.fromhex("89504e470d0a1a0a") or
                struct.unpack_from(">II", header, 16) != dimensions):
            raise RuntimeError(f"Native 800x480 asset {name} has wrong dimensions")

    for name in FILES:
        file = BUILT / name
        if not file.is_file() or file.stat().st_size < 4096:
            raise RuntimeError(f"Missing nxwright build output: {name}")
    for model, device_id in MODELS.items():
        name = f"FlowIO_Nextion_{model}-7.0.0.tft"
        with (BUILT / name).open("rb") as f:
            header = f.read(0x32)
        if len(header) < 0x32 or struct.unpack_from("<HH", header, 0x0C) != (800, 480):
            raise RuntimeError(f"Wrong resolution for {model}")
        if header[0x2E:0x32] != device_id:
            raise RuntimeError(f"Wrong native TFT hardware identifier for {model}")
        if (BUILT / name).stat().st_size > 6 * 1024 * 1024:
            raise RuntimeError(f"TFT exceeds PSRAM Nextion staging limit: {name}")
    if sha256(BUILT / FILES[1]) == sha256(BUILT / FILES[2]):
        raise RuntimeError("5-inch and 7-inch TFT unexpectedly have identical hashes")
    return comp


def main() -> None:
    comp = verify()
    RELEASE.mkdir(parents=True, exist_ok=True)
    previews = RELEASE / BASE_NAME / "previews"
    previews.mkdir(parents=True, exist_ok=True)
    for name in FILES:
        src = BUILT / name
        dst = RELEASE / name
        if not dst.is_file() or sha256(dst) != sha256(src):
            shutil.copyfile(src, dst)
        if sha256(dst) != sha256(src):
            raise RuntimeError(f"Release copy verification failed: {name}")
        print(f"[NEXTION-RELEASE-DEV] {name} sha256={sha256(dst)}", flush=True)

    for page in comp["pages"]:
        name = page["rebuilt"]
        src = BUILT / "previews" / VERSION / name
        if not src.is_file() or src.stat().st_size < 100:
            raise RuntimeError(f"Missing genuine simulated page PNG: {name}")
        suffix = name.removeprefix(VERSION + "-")
        dst = previews / (BASE_NAME + "-" + suffix)
        if not dst.is_file() or sha256(dst) != sha256(src):
            shutil.copyfile(src, dst)
    demo = BUILT / "previews" / "wifi-rssi-5-levels.png"
    if not demo.is_file():
        raise RuntimeError("Missing real source-derived Wi-Fi five-state preview")
    shutil.copyfile(demo, previews / (BASE_NAME + "-wifi-rssi-5-levels.png"))

    user_previews = BUILT / "previews" / "ui-assets"
    for filename in (
        "colored-temperature-icons-source-composite.png",
        "config-full-width-browse-rows-source-composite.png",
        "alarms-full-width-browse-rows-source-composite.png",
        "footer-native-all-borders-complete.png",
    ):
        src = user_previews / filename
        if not src.is_file():
            raise RuntimeError(f"Expected UI source-composite preview is missing: {filename}")
        shutil.copyfile(src, previews / (BASE_NAME + "-" + filename))

    # The approved 3.5-inch files stay under their existing model filenames.
    for name in (
        "FlowIO_Nextion_NX4832K035_011-7.0.0.HMI",
        "FlowIO_Nextion_NX4832K035_011-7.0.0.tft",
    ):
        if not (RELEASE / name).is_file():
            raise RuntimeError(f"Missing approved 3.5-inch release: {name}")

    print("[NEXTION-RELEASE-DEV] One shared HMI, two native TFTs and nine page PNGs staged.", flush=True)
    print("[NEXTION-RELEASE-DEV] Both panels need separate hardware validation.", flush=True)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, RuntimeError) as error:
        sys.exit(f"ERROR: {error}")
