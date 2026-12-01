# Nextion 5-inch/7-inch shared 800x480 HMI 7.0.0 — DEV test

## Local monochrome Wi-Fi candidate — 30 November 2026

The shared Home atlas `source/pictures/picture-0014.png` is now transparent
RGBA: white active segments and grey inactive segments at 44% opacity.
All five RSSI levels, the three arcs and dot, coordinates, component IDs,
and UART/UDP state bits are preserved. Restoring the wallpaper before each
transparent draw prevents old white arcs from persisting as RSSI drops.

Before editing, rebuilding and re-extracting the committed shared HMI from
`dev` at `5129e773` produced exactly the same extracted files as the committed
HMI. The modified HMI differs only in `pageHome.nx` and `picture-0014.png`;
all other events, page definitions, fonts and image assets are identical.

Local validation with pinned nxwright `e9443a409cc9deb866db7486854fa962d382accc`:

- Both 800×480 TFTs compiled and passed `tft-read`, model, size and SHA-256 checks.
- Native simulations of all nine pages: only the Wi-Fi rectangle differs
  from the committed V7; the historical V6 comparison also passes.
- Five levels, ascending/descending/repeated updates, invalid-level fallback,
  Home return and sleep/wake pass on the re-extracted HMI. Native Home PNGs
  were inspected side by side; hardware validation remains pending for both models.
- Pillow gate: 39 scripts pass; final build and simulation logs contain no
  deprecation warnings. The local picture cache is writable under `.pio/nextion-cache`.
- UART/UDP general contract and RSSI checks pass against the local
  `Flow.io-RemoteDisplay` checkout. **No RemoteDisplay change is needed for
  this graphic change:** both drivers still transmit `globals.vaStates`.
  The additional `--patched` menu test fails its pre-existing assertion
  requiring `strcmp(displayVersion_, "7.0.0") == 0` in that checkout;
  full menu compatibility is therefore not certified by this validation.
- The 800×480 preflight now checks its own canonical source explicitly;
  three-model PlatformIO exports still check both canonical HMIs and remain
  blocked by the previously reported 3.5-inch provenance issue.

Local outputs and logs: `.pio/nextion-output/800x480/7.0.0/`, including
`wifi-monochrome/` for per-level simulations, page comparisons and logs.
These candidates have not been promoted to releases, OTA or GitHub Actions.

| Model | Bytes | SHA-256 |
|---|---:|---|
| NX8048P050_011 | 2272840 | `bd95259cf1ab8de8c8fa7e30fd5930539f2342b56172a42b1385b29a15dc85d4` |
| NX8048P070_011 | 2272840 | `6f229e4df518af3fbfdb2a7a2e56065359762a369c45bdc2f4b55c77822a75be` |

## Previously published DEV artifacts

**DEV is the test branch.** The same compiled HMI and BOTH independently built model-specific TFTs are published in `nextion/releases/7.0.0/` and exported to local `binary/manifest.json`, like the 3.5-inch model. This does **not** certify either physical panel. Christophe will test the 5-inch later.

The source was extracted from the archived common 6.0.0 HMI unchanged. The project has one editable source/, one 5-inch TFT and one 7-inch TFT under `candidate/` for traceability, and under `releases/7.0.0/` for DEV testing.

All nine preview images under previews/ are actual nxwright headless simulations at 800x480 and were pixel-identical to 6.0.0. The complete set of 10 Nextion .nx program/event files was byte-identical to 6.0.0. TFT checksum, resolution and hardware model checks passed in GitHub Actions.

**A real-device test is still required** for power-on, sleep/wake, touch, gauge changes, UART local and UDP RemoteDisplay. The nxwright P-series gauge pco2 compatibility shim preserves legacy dynamic colour assignments.

## SHA-256

- FlowIO_Nextion_NX8048P050_011-7.0.0.HMI: 0532a1e9002667cfbe82c500a21945e342fb5ef4e284e4df09f73e3f4a1cf1ba
- FlowIO_Nextion_NX8048P050_011-7.0.0.tft: 67c0a3415d113cd282228f3080373a3bacc84106953026a9dd0acd74f0639d60
- FlowIO_Nextion_NX8048P070_011-7.0.0.tft: ad9ca49d2cbb22df53d610d2990542848e60ce1e2e08c088b8248185be15ea75
