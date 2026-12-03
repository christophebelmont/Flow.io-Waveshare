# Nextion dual Home candidate — 7.0.0 (5-inch / 7-inch)

Files in this folder are tracked on the dedicated feature branch:
`feature/nextion-anim-skin-20261202`.
They are **test candidates**, not published OTA release artifacts.

The shared 800x480 HMI contains the original nine pages (indices 0..8),
an empty reserved `page09` (index 9) and the extra
`pageHomeAnim` (index 10).

- `FlowIO_Nextion_NX8048P050_011-7.0.0.HMI`: full 11-page source
  for both 800x480 variants, compiled against the 5-inch profile.
- `FlowIO_Nextion_NX8048P050_011-7.0.0.tft`: 5-inch hardware only.
- `FlowIO_Nextion_NX8048P070_011-7.0.0.tft`: 7-inch hardware only.

Source CI run: https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47091167994
Verified SHAs are checked by the GitHub Actions workflow before commit.

The official `nextion/releases/7.0.0/` HMI and binaries remain the
untouched Christophe Origin release. Do not copy test candidates
into the OTA manifest until the user validates the physical screens.

## Active candidate export for this dedicated branch

The tracked `ACTIVE.json` deliberately enables SHA-pinned Origin+Anim
5-inch and 7-inch TFTs as the source for `binary/` and the local OTA
`manifest.json`. The 3.5-inch TFT remains the official release. Both
`pio run -e Flowio-waveshare-esp32-s3` and `pio run -e nextion -t manifest`
use the same source-selection module; a compiled Origin-only 5/7 image
must not silently overwrite the candidate in `binary/`.

This does not replace the authoritative HMI in `nextion/releases/7.0.0/`
or change `dev`. Removing `ACTIVE.json` is an explicit opt-out. A
missing/wrong-model/corrupted candidate while ACTIVE is present **fails
the build** rather than falling back to Origin. Automated regression
tests compare SHA-256, Nextion model IDs, the preserved 3.5-inch release,
and the live OTA manifest after repeated builds.
