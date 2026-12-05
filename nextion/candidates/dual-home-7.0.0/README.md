## 2026-12-04 — matching bidons and shared 40px power controls (TEST ONLY)

pH and ORP jerrycan bodies have exactly identical silhouettes across 51 native rows, at an 81px horizontal offset. Blue/yellow liquid, live percentages and existing tubing are preserved. All four equipment buttons use the same SHA-pinned ON/OFF source with state-based independent controls. Native NXWright runtime tests and independent 5-inch/7-inch TFT compilations passed, jobs 47419081148 and 47419081150 at f4b672fe0a7a07d834da82e919b3f2e4a5fccade. Origin, dev and production OTA remain unchanged. Version 7.0.0; force TFT update for physical test. Verify ACTIVE.json and TEST_PROMOTION_SHARED_BUTTONS_BIDONS_20261204.json.

## 2026-12-04 — pH LCD sample-dash cleanup (TEST ONLY)

Only 268 source pixels inside a 49x7 rectangle (170,170)-(219,177) of the dark pH LCD were cleaned. The two baked white sample underscores below the live pH value are removed. A native NXWright screenshot verifies 7.20 with no residual dashes, while preserving the luminous bevel and the 700 ORP dial and its dynamic needle. Independently compiled and verified 5-inch and 7-inch TFT test candidates. Green workflows 47406879035 and 47406879034 from source e58652fe0fedeb9f13b6525f0574cf17f305e088. No change to Origin, dev or production OTA. Firmware remains 7.0.0: force TFT update for physical test. Verify hashes in ACTIVE.json and TEST_PROMOTION_PH_LCD_20261204.json.

## 2026-12-04 — native ORP axis and needle cleanup (TEST ONLY)

Fixed original angled red shaft and white hub residues inside a 37x44 local ORP underlay rectangle. The 700 scale, ORP caption, dial colors and all other wallpaper pixels are preserved. Native Nextion renders a single moving red needle and symmetric concentric hub at (620,116). Both alternate readings visually tested with real NXWright screenshots. Green jobs 47404835399 and 47404835421 from source 5e89f080c5e6f2aa97c0ab5ba3407692a554d486. HMI and both model-specific 5in / 7in TFTs published as physical TEST candidates only. Origin, dev and production OTA remain unchanged. Version is still 7.0.0; force TFT update for hardware test. SHA-256 pinned in ACTIVE.json and TEST_PROMOTION_ORP_AXIS_20261204.json.

## 2026-12-04 — owner-approved final Anime 800x480 (TEST ONLY)

Exact 800x480 owner-approved image SHA256: 5a4bbb8229fe4315db9e0201fa2edd67d74be151eacfb3bafd50cd1fcd09aba3. NXWright native source and 5in/7in TFTs from successful job 47400663262, source 92fcf9d5ae44bfe871c09eb8dc14d90f5d7973c5. Corrections include pH/ORP/pressure, pool water, 28° PAC setpoint in a small LCD, removed Filtration capsule, fixed elbow valve, lighting spot, unmodified Origin. Pressure/pH/ORP needles remain Nextion-drawn, not baked in. Only final physical screen testing remains pending. Not an official OTA release; version stays 7.0.0, so force TFT update. See ACTIVE.json and TEST_PROMOTION_FINAL_ANIM_20261204.json.

## 2026-12-04 — approved 90-degree elbow valve (TEST ONLY)

Source 6e87f541; NXWright validated in workflows 47377389965 and 47377389870. Preapproved two-state 110x61 pixel elbow sprites, closed horizontal handle and opened vertical handle. No Python recreation of the complete 800x480 artwork; immutable owner-approved wallpaper, local patch only. Native screenshots show that ONLY the moving red handle pixels change; pipe, elbow, meter, footer and Origin pages unchanged. Independently compiled model-specific TFTs for 5in and 7in; owner approved this design and requested the test candidate commit. Physical screen testing still pending. Not official production OTA. Version remains 7.0.0; force update. See TEST_PROMOTION_VALVE_ELBOW_20261204.json and ACTIVE.json.

## 2026-12-04 — owner-reviewed recentered 3-D dosing heads (TEST ONLY)

Source a4369365, successful native NXWright workflow 47364865651, Anime validation 47364865648. The independently compiled 5-inch/7-inch TFTs and common native HMI fix the off-centre metal spindles. All 16 phases are checked against the exact immutable approved artwork, while preserving Origin and the original housings. Owner reviewed the presented centering on 2026-12-04 and requested this test-candidate commit.

Physical display and touch tests remain pending: this is NOT an official OTA release. Version stays 7.0.0; force a TFT update to test. See TEST_PROMOTION_RECENTER_20261204.json and ACTIVE.json for pinned hashes.

## Physical-test HMI/TFT — realistic 3D curved mini-doser rotors

Source: validated native build 47357284568 from commit e0f19220. Both mini-doseurs use new three curved yellow 3D blades copied from the user-selected latest concept (8 real animation frames each, static nickel pivot and source-exact housing/pipes). The original 800x480 pool wallpaper remains the visual reference, unchanged; only the motor chambers contain moving graphics. ACTIVE.json pins the exact SHA-256 of all 3 binaries.

TEST ONLY — user physical screen sign-off remains pending. Origin official HMI/release, dev and production OTA manifest are NOT touched. After pull on this branch, execute pio run -e nextion -t manifest and FORCE the TFT update; version remains 7.0.0.

## Physical test HMI and TFT — centered pH and ORP mini-doser animations

Source commit 453b760d, native build 47353266023. Both mini-doser pivots now match their actual dark-blue chamber centres: pH (24,23), ORP (21,23), with a byte-identical approved-artwork idle frame. All eight rotor phases passed per-phase <=2px eccentricity and casing immutability tests. ACTIVE.json pins SHA-256 of all three rebuilt HMI/TFT files.

TEST ONLY — physical display evaluation still pending; the approved pool artwork, Origin release, dev branch and production OTA manifest remain untouched. After pull: pio run -e nextion -t manifest and FORCE the TFT update, as version remains 7.0.0.

## Physical test HMI and TFT candidate, owner Flow.io wave logo and centered header

Validated source commit d182f7f9, native build 47351412941. This candidate replaces only the Wave icon with the actual user-supplied logo, removes Wi-Fi and outdoor-temperature ghost pixels, and centers time/date/outdoor temperature in their original neon header frames. ACTIVE.json pins all three model-specific binary hashes.

TEST ONLY: owner and physical TFT approval pending. The lossless original pool reference PNG, official Origin HMI, dev and production OTA release remain untouched. After pull, run pio run -e nextion -t manifest and force the TFT update (version still 7.0.0).

## Physical test HMI and TFT candidate, corrected 4 December 2026

Validated source commit 60a225f0, native build 47345621398. Improvements: no square water tiling, ORP readout ghosts cleaned, temperature shadow and heavier font, Manuel caption hidden, Bar pressure metadata accepted. ACTIVE.json pins all binaries.

TEST ONLY: owner and physical TFT approval pending. No changes to official Origin, dev or production OTA release. Pull this branch, execute pio run -e nextion -t manifest, and FORCE the TFT update because version remains 7.0.0.

# Nextion dual Home candidate — 7.0.0 (5-inch / 7-inch)

## Latest physical-test candidate — 4 December 2026

This SHA-pinned 11-page HMI and the two model-specific 5in/7in TFTs were rebuilt from source commit fabf51b1 in successful GitHub Actions run 47335959889. The pH 6.9/7.0 gradient, cleaned readout and lossless approved owner image are included. ACTIVE.json pins the exact verified checksums of all three files.

TEST ONLY — native visual review and physical screen testing are still required. Origin master, production release, dev and production OTA manifest are untouched. After git pull on this feature branch, run pio run -e nextion -t manifest and FORCE the TFT update (the version remains 7.0.0).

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

Latest validated software 5″/7″ candidate (all December 3 visual fixes and enlarged valve):
https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47208194851

The restored pool coping, smaller index-only water meter, corrected ORP and
pressure art, fast 12×5°/50ms filtration, and 64×62 centred red filling valve
are included. Native 5″/7″ HMI/TFT compilation and screenshot tests passed.
Hardware approval remains pending; Origin and production releases are unchanged.

The checked-in `ACTIVE.json` pins the exact HMI SHA-256 and both model-specific
TFT SHA-256 digests. Current test TFTs contain the green/red live Alarmes
button, distinct green ON versus blue OFF Eclairage and Robot buttons, and
the now-clickable power button on the PAC artwork. They also include the
readout/background overlap corrections and a more readable error message.
The heater command is still subject to the backend driver/runtime readiness
and PoolLogic safety checks; `NotReady` is *not* overridden.

The official `nextion/releases/7.0.0/` HMI and binaries remain the
untouched Christophe Origin release. Do not copy test candidates
into the OTA manifest until the user validates the physical screens.

## Active candidate export for this dedicated branch

The tracked `ACTIVE.json` deliberately enables SHA-pinned Origin+Anim
5-inch and 7-inch TFTs as the source for `binary/` and the local OTA
`manifest.json`. On this feature branch the 3.5-inch TFT separately uses
the compact 3.5 test candidate (not the official release). The still
experimental shared-background 3.5 TFT is **not** active. Both
`pio run -e Flowio-waveshare-esp32-s3` and `pio run -e nextion -t manifest`
use the same source-selection module; a compiled Origin-only 5/7 image
must not silently overwrite the candidate in `binary/`.

This does not replace the authoritative HMI in `nextion/releases/7.0.0/`
or change `dev`. Removing `ACTIVE.json` is an explicit opt-out. A
missing/wrong-model/corrupted candidate while ACTIVE is present **fails
the build** rather than falling back to Origin. Automated regression
tests compare SHA-256, Nextion model IDs, the preserved 3.5-inch release,
and the live OTA manifest after repeated builds.

These are still test candidates. After `git pull --ff-only`, run
`pio run -e nextion -t manifest` and verify `binary/` against `ACTIVE.json`
(SHA-256 and model), then **force** the TFT update because all candidates
still carry version 7.0.0. Actual screen and PAC hardware behavior must be
validated before any official OTA release promotion.

## Candidat actif OTA de test — 2026-12-05

Les TFT 5/7 du candidat [20261205](../dual-home-7.0.0-20261205/) sont actifs. Le HMI ZIP contient le HMI exact validé par SHA; le sélecteur refuse toute divergence. Aucun changement du 3,5 pouces ou des releases historiques.
