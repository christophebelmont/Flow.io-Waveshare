# Nextion 7.0.0 — Build reliability and cross-platform portability

**Prepared for Christophe / upstream `dev` — 1 December 2026**

## Scope and baseline

This update applies on top of Christophe's latest development commit
`c97ca18e`, including the shared 5"/7" Home-screen redesign and its native TFTs.
**It does not replace either authoritative Editor HMI, change the Nextion artwork,
or modify Flow.io application firmware, ESP32 configuration or SPIFFS releases.**

The two official HMI sources remain:

- `NX4832K035_011` (3.5", 480×320)
- `NX8048P050_011` (common design for 5"/7", 800×480)

They continue to produce three distinct native TFT outputs, including
`NX8048P070_011`, with strict device-ID checks.

## 1. Safe automatic GitHub publication

- Preserve automatic HMI/nxwright/TFT publication after a **validated** build,
  but never push from GitHub Actions or force-push any branch.
- Allow read-only and offline public clones to compile and validate locally:
  an unauthenticated or unavailable push must not create an unwanted local
  commit or make the Nextion build itself unusable.
- Verify effective GitHub push destinations and authorization without an
  interactive prompt. Reject ambiguous/multiple push URLs and detached HEADs.
- Recognize an unchanged Nextion build and remote-only commits without
  creating a meaningless commit, repeated push or unnecessary network churn.
- Handle already-committed Nextion changes and failed pushes safely; retain
  locally validated files for retry, and report actionable failures.
- Stage **only** the approved versioned Nextion HMI files, nxwright sources,
  receipts, native TFT binaries and necessary Nextion manifest changes.
- Never mix an unrelated local ESP32/SPIFFS manifest update into a Nextion
  auto-commit. The publisher validates what is actually being released.

## 2. Published vs. local OTA catalogues

The shared `binary/manifest.json` is a **published, Git-tracked** release
catalogue and should not change merely because a developer compiles Flow.io
locally.

- A normal ESP32/SPIFFS `pio run` now writes its diagnostic catalogue to
  the ignored `.pio/local-release/manifest.json`; it does not rewrite the
  published `binary/manifest.json`.
- Explicit Nextion builds may update the published catalogue, but only the
  **Nextion** entries; published ESP32 and SPIFFS versions, timestamps,
  sizes and SHA-256 values remain unchanged.
- Unchanged binary content preserves its existing `build_date`, and an
  unchanged manifest keeps its bytes and modification time intact.
- The exporter uses atomic replacement and preserves invalid previous
  manifests in `.pio/manifest-recovery/` for diagnosis.
- Existing local firmware binaries, paired OTA ZIP files and associated
  release metadata are still generated through the firmware build process.

**Important:** this upstream PR deliberately does **not** copy the fork's
`binary/manifest.json`. Its unrelated `flowios3-2026.11.1.bin` hash differs
from the upstream release. Christophe's published ESP32/SPIFFS catalogue is
kept intact.

## 3. Windows / Linux / macOS parity

- Normalize only CRLF/LF differences when calculating format-3 HMI-source
  receipts for `.nx`, `.toml` and `.py` inputs. This avoids misclassifying
  a Git-for-Windows checkout as an independently modified nxwright tree.
- Keep exact byte-based SHA-256 verification for binary image and font assets:
  actual asset modifications remain detectable.
- Make the Git repository-root check independent of Unicode absolute-path
  decoding, while still rejecting execution from a nested directory.
- Add regression tests using macOS-style paths containing spaces and accented
  characters, Windows-style CRLF sources, genuine source edits, publisher
  permissions, pending commits and mixed release manifests.
- Add a dedicated native-macOS CI no-op test: a second `pio run -e nextion`
  must leave HMI, tracked files, Git HEAD and the manifest unchanged.
- Remove ten accidentally tracked Python `__pycache__/*.pyc` artifacts,
  which caused dirty-tree failures in the read-only Nextion preflight.
- Expand existing Linux/Windows/macOS CI coverage for fonts, publication,
  manifest stability and HMI authority.

## 4. PlatformIO behavior

- `pio run`: Flow.io firmware / SPIFFS only; no implicit Nextion rebuild.
- `pio run -e nextion`: validate authoritative HMI/nxwright, then compile
  the native TFT images only when required.
- `pio run -e nextion -t manifest`: verify/export TFT and Nextion catalogue
  entries without recompiling the HMI.
- `pio run -e nextion -t force`: force a checked HMI-to-TFT rebuild.
- `python nextion/scripts/hmi_reference.py ... --no-publish`:
  preserve the existing explicit no-GitHub-publication option.

## Validation and release readiness

- **Linux:** contributor reports successful compilation; GitHub Actions
  independently passed HMI roundtrip, HMI-first force build, native 3-model
  TFT compilation and Nextion manifest/publisher tests.
- **Windows:** contributor reports successful compilation. GitHub Actions
  passed manifest-stability, HMI-authority and publishing policy tests on
  Windows following the fixes.
- **macOS:** simulated Unicode-path and LF/CRLF cases passed on Linux/Windows,
  but **native macOS GitHub Actions jobs were queued** at preparation time.
  Do not label native macOS build parity as passed until those jobs complete.
- Hardware acceptance on all display models remains independent of CI.

## Files of interest

`nextion/scripts/auto_nextion_sync.py`,
`nextion/scripts/nextion_git_publish.py`,
`nextion/scripts/refresh_nextion_manifest.py`,
`nextion/scripts/pio_nextion_targets.py`,
`scripts/export_binaries.py`,
`scripts/tests/test_manifest_stability.py`,
`nextion/scripts/test_hmi_reference_policy.py`,
`nextion/scripts/test_nextion_git_publish.py`,
`nextion/scripts/test_nextion_macos_noop.py`, and the two Nextion
GitHub Actions workflows.

The PR is scoped to Nextion tooling and release-manifest safety; it does not
contain RemoteDisplay firmware or change the current HMI/TFT artwork.
