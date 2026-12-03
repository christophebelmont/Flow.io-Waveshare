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
