# Shared data model generator

One implementation: `shared/build/generate_datamodel.py`.

Each original PlatformIO `scripts/generate_datamodel.py` path remains
as a lightweight entry-point wrapper that supplies the firmware-specific
`FLOW_DATAMODEL_SOURCE_ROOT`.

- ESP32-S3 scans `src/Modules/` and writes `src/Core/Generated/`.
- Remote ESP32 scans `NextionRemoteDisplay/src/Modules/` and writes
  `NextionRemoteDisplay/src/Core/Generated/`.

Generated headers, include paths, runtime markers and source filters keep
their existing behavior. Never generate the remote model into the S3 tree.

## RuntimeUI manifest generator helpers

`shared/build/runtimeui_common.py` is the authoritative implementation of
the identical RuntimeUI discovery, module ID parsing, internationalization,
and header/JSON emission helpers. Both original
`generate_runtimeui_manifest.py` entrypoints import it; the larger
target-specific schema processing and hardware-value registration remain
independent to preserve existing outputs.

After changing a common helper run
`python scripts/tests/test_shared_lot1_contract.py` and compare the
generated manifests in BOTH builds.
