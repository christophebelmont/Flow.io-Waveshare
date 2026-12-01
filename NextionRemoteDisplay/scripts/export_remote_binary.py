"""Export ESP32-only firmware into an independent RemoteDisplay release folder."""
from pathlib import Path
import hashlib
import json
import shutil
Import("env")

root = Path(env.subst("$PROJECT_DIR"))
destination = root / "NextionRemoteDisplay" / "binary"
raw_version = str(env.GetProjectOption("custom_version", "1.0.1"))
version = raw_version.strip("\\'\\\"")
if not version or not all(c.isalnum() or c in ".-_" for c in version):
    raise RuntimeError("Invalid RemoteDisplay version")

def export(target, source, env):
    firmware = Path(str(target[0]))
    if not firmware.is_file():
        raise RuntimeError(f"RemoteDisplay binary missing: {firmware}")
    # The OTA slot is 0x180000 bytes on dual-slot 0.7.1 and current ESP32.
    # Never publish a release that cannot fit the inactive slot.
    if firmware.stat().st_size > 0x180000:
        raise RuntimeError("RemoteDisplay firmware exceeds 1.5 MiB OTA partition")
    destination.mkdir(parents=True, exist_ok=True)
    name = f"FlowIO_RemoteDisplay_ESP32-{version}.bin"
    final = destination / name
    temporary = destination / (name + ".tmp")
    shutil.copyfile(firmware, temporary)
    temporary.replace(final)
    digest = hashlib.sha256(final.read_bytes()).hexdigest()
    manifest = {
        "schema": "flowio.remote-display.firmware.v1",
        "product": "Flow.io RemoteDisplay",
        "target": "esp32doit-devkit-v1",
        "version": version,
        "firmware": {"file": name, "size": final.stat().st_size, "sha256": digest},
    }
    manifest_path = destination / "manifest.json"
    temporary_manifest = destination / "manifest.json.tmp"
    temporary_manifest.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    temporary_manifest.replace(manifest_path)
    # Verify the exported firmware and metadata, not just the input ELF/BIN.
    import sys
    sys.path.insert(0, str(root / "scripts"))
    from verify_release_manifests import verify_remote_manifest, verify_main_manifest
    verify_remote_manifest(root)

    # After an integrated build, publish the classic ESP32 artifact beside the
    # main OTA catalogue. The standalone RemoteDisplay manifest and its schema
    # remain independent. A RemoteDisplay-only checkout has no main release.
    main_bin = root / "binary"
    if (main_bin / "release.json").is_file() and (main_bin / "manifest.json").is_file():
        import runpy
        catalog_bin = main_bin / name
        staged = catalog_bin.with_name(name + ".tmp")
        shutil.copyfile(final, staged)
        staged.replace(catalog_bin)

        class _CatalogEnv(dict):
            def subst(self, key):
                return {"$PROJECT_DIR": str(root), "$PIOENV": "remote-catalog-export"}.get(key, key)
            def get(self, key, fallback=None):
                return fallback
            def AddPostAction(self, *args, **kwargs):
                pass

        exports = runpy.run_path(
            str(root / "scripts" / "export_binaries.py"),
            init_globals={"Import": lambda _name: None, "env": _CatalogEnv()},
        )
        # Use the same ignored, local diagnostic catalogue as the S3 build.
        # The HTTP release catalogue remains in binary/manifest.json unchanged.
        local_catalog = exports["_local_manifest_path"]()
        exports["_update_manifest"](destination=local_catalog)
        catalog = json.loads(local_catalog.read_text(encoding="utf-8"))
        entries = catalog.get("artifacts", {}).get("remote-display", [])
        if len(entries) != 1 or entries[0].get("sha256") != digest or entries[0].get("size") != final.stat().st_size:
            raise RuntimeError("RemoteDisplay firmware missing from shared OTA catalogue")

    # Bare 'pio run' executes S3 -> Nextion -> RemoteDisplay. Enforce that
    # all OTA entries survive the complete three-target build. A standalone
    # RemoteDisplay build remains independent on a fresh checkout.
    main_bin = root / "binary"
    if (main_bin / "release.json").is_file() and (
        main_bin / "FlowIO_Nextion_NX4832K035_011-7.0.0.tft"
    ).is_file():
        verify_main_manifest(root, manifest_path=local_catalog)
    print(f"[RemoteDisplay] exported {final.relative_to(root)} (SHA-256 {digest})")

env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", export)
