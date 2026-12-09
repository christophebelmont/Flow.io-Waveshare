# Nextion 7.0.0 — HMI-first workflow changelog

**Audience:** Christophe and the Flow.io Nextion maintainers  
**Scope:** Nextion Editor projects, nxwright sources and compilation, 3.5-inch / 5-inch / 7-inch TFT firmware, validation and release packaging.  
**Status:** Development integration / hardware validation still required.

## Why this change

The previous workflow could treat generated nxwright sources and Python-rendered assets as the de facto inputs. A project changed directly in Nextion Editor could then diverge from the sources used to rebuild its TFT. The updated process makes the **versioned HMI created by Nextion Editor the authoritative design input**. Re-extracted nxwright sources and compiled TFT files are verified derivatives.

## What changed

### 1. Two HMI projects, three model-specific TFTs

- `NX4832K035_011`: dedicated 480 × 320 project and TFT.
- `NX8048P050_011`: one common 800 × 480 HMI project for both 5-inch and 7-inch screens.
- The 800 × 480 HMI produces **two independently compiled TFTs**, one for `NX8048P050_011` and one for `NX8048P070_011`. Each retains the correct native hardware identity; simply renaming a TFT is not supported.
- The reference HMI files remain under `nextion/releases/7.0.0/`; there is no separate editable 7-inch HMI.

### 2. Nextion Editor is the source of truth

Saving an official HMI and running `pio run -e nextion` triggers the HMI-driven build. The pipeline detects changes, extracts the actual HMI using the pinned nxwright revision, validates the extracted source, rebuilds and re-extracts a control HMI, renders actual page previews, and compiles the corresponding TFT firmware.

On a successful build, the repository's nxwright source is synchronized **from the HMI**, not the opposite way around. The standard build does not automatically regenerate artwork through separate Python renderers.

### 3. Safe programmatic edits

Changes performed through scripts first use `hmi_reference.py prepare --model MODEL` to create an editable copy of the official HMI. `apply --model MODEL` validates that copy, rebuilds a new HMI, verifies the roundtrip and compiles the three TFTs before accepting the changes.

Concurrent HMI and source modifications are detected and rejected rather than being silently overwritten. A failure during local publication restores the previous tracked artifacts.

### 4. Reproducible nxwright verification

- Pinned nxwright revision: `e9443a409cc9deb866db7486854fa962d382accc`.
- Lossless HMI extract/build/extract checks, including native page definitions and pixel-equivalent images.
- Headless nxwright screenshots for every HMI page, with their provenance and model resolution retained.
- Model-specific `tft-read` and header checks for the 5-inch and 7-inch panels.
- SHA-256 manifest and a versioned **format-3** synchronization receipt per HMI family.
- Fast no-op when the HMI, derived sources and published manifest remain valid; explicit `force` mode for a complete rebuild.

### 5. TFT packaging and publication

Following successful validation, the three 7.0.0 TFT outputs and their manifest are exported to `binary/`, and the corresponding HMI/TFT releases remain under `nextion/releases/7.0.0/`.

The automatic GitHub publication helper stages only the validated Nextion HMI files, derived nxwright trees, synchronization receipts, three TFT firmware files and Nextion manifest. It handles selectively ignored `binary/` artifacts without adding unrelated firmware. It never force-pushes, does not publish from CI and retains locally validated outputs when an authenticated push fails. **The current helper is restricted to the stephdust fork origin; upstream maintainers should review this origin policy before relying on automatic publication in their own clone.**

### 6. Nextion visual changes included in the development baseline

- Updated 3.5-inch page layouts, component positions and assets are reflected in the versioned extracted source.
- Common 5-inch / 7-inch Home Wi-Fi graphics use a transparent white/grey five-state RSSI atlas with appropriate redraw logic; both sizes share the exact same HMI.
- Existing native TFT packages and the relevant build manifest are kept synchronized with their respective models.

## Removed or superseded behavior

- No separate text-source-first authority that can silently overwrite a newer Editor HMI.
- No automatic background regeneration of the HMI's images by Python renderers during a normal compile.
- No duplicate independent 5-inch and 7-inch HMI projects.
- No conversion of a 5-inch TFT to a 7-inch TFT by renaming.
- Legacy Nextion-only workflows are replaced by the HMI-master validation pipeline where applicable.

## Validation evidence and open points

**Passed in the HMI-master pipeline:** HMI roundtrip checks; model-specific 3.5/5/7 TFT compilation under Linux; native page previews; scripted HMI-edit and Nextion Editor import scenarios; GitHub publication tests and HMI policy checks on Linux and Windows. A separate 5-inch/7-inch read-only build check also passed.

**Still open:** The legacy Windows font-portability workflow fails because the repository snapshot is classified as containing independently modified nxwright source/renderer inputs relative to the HMI synchronization receipt. The HMI-master test path passes but the legacy Windows job is **not green** and needs reconciliation or workflow migration. A complete current macOS validation is not yet established. Physical-panel acceptance remains required, independently for the 3.5-inch, 5-inch and 7-inch models.

## Main files

- `nextion/HMI_REFERENCE.md`
- `nextion/scripts/hmi_reference.py`, `auto_nextion_sync.py`, `hmi_reference_preview.py`
- `nextion/scripts/run_nextion.py`, `pio_nextion_targets.py`
- `nextion/scripts/build_nextion_800x480.py`
- `nextion/scripts/nextion_git_publish.py`
- `nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/`
- `nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/`
- `nextion/releases/7.0.0/` and the three-model Nextion entries in `binary/manifest.json`

All listed behavior is specific to the Nextion HMI/nxwright/TFT pipeline. No ESP32 application or remote-display firmware changes are part of this proposal.
