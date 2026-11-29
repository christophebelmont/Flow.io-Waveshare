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
