# Nextion 7.0.0 — Development branch synchronization and build hardening

**Date:** 2026-12-01  
**Audience:** Christophe / Nextion maintainers  
**Scope:** HMI, nxwright, TFT firmware and associated build/validation tooling.

## Branch synchronization

The latest three upstream development commits (`47a806b3`, `b04d4c11`, `c97ca18e`) are integrated into the contributor `dev` branch by a true two-parent merge. Upstream's final common 800 × 480 HMI, both 5-inch/7-inch model-specific TFT firmware files, fonts, derived nxwright sources, synchronization receipts and Home-state metadata have been preserved.

The fork remains ahead with Nextion-specific publication and packaging improvements, to be proposed for upstream review. No upstream commit is outstanding in the contributor branch at the time of this document.

## Fixes proposed for upstream

### Safe automatic HMI/TFT publication
- Validate the two authoritative Editor HMI projects and compile three distinct native TFT outputs.
- Avoid automatic Git commits or network access on unchanged Nextion content.
- Treat ordinary public read-only clones as valid build environments: keep validated artifacts locally without attempting unauthorized publication.
- Probe a single authorized GitHub push destination without force-pushing; handle detached branches, network failures, authentication errors and pending commits.
- Limit published content to versioned HMI, derived nxwright files, receipts, TFT files and relevant Nextion manifest entries.
- Reject mixed Nextion + ESP32/SPIFFS manifest auto-commits rather than creating an inconsistent shared OTA manifest.

### Stable release manifests
- Keep the original build timestamps for artifacts whose SHA-256 content hashes have not changed.
- Recover truncated or invalid UTF-8 release manifests without silently destroying the previous bytes.
- Avoid producing a Nextion change solely because a separate firmware artifact or a generated timestamp changed.
- Add regression coverage for repeated manifest rewrites and remote-only Git commits.

### Cross-platform reliability
- Exercise native Nextion HMI/TFT builds and publisher behavior on Linux, Windows and macOS.
- Fix the worktree root validation to rely on Git's relative prefix rather than roundtripping a Unicode absolute path through platform-dependent encodings.
- Remove ten accidentally committed `nextion/scripts/__pycache__/*.pyc` artifacts, which caused false dirty-tree failures in the legacy read-only preflight.
- Preserve existing protection against publishing from the wrong worktree directory.

## Validation

- **PASS:** nxwright-derived HMI rebuild and three model-specific TFT outputs (Linux CI).
- **PASS:** model-state encoding native C++ regression checks.
- **PASS:** read-only 5-inch/7-inch preflight after the cached-bytecode cleanup.
- **PASS:** Nextion GitHub publisher unit tests under Linux.
- **PENDING at changelog preparation:** Windows/macOS Unicode-path publisher regression checks and complete refreshed HMI-master matrices.
- **BLOCKED by CI infrastructure:** full ESP32 firmware compilation attempts fail while downloading pioarduino toolchain packages from GitHub with HTTP 618, before application code compilation. This is not a successful firmware build.

## Follow-up audit findings

- The older `test_nextion_800x480_home_modes.py` expects the pre-redesign `btAuto`, `btAutoORP` and `btAutoPH` buttons. The latest upstream Home HMI instead uses `btWaterTemp` and `btFiltAuto` and does not render those former labels. Update this test to match the accepted new design before treating it as a 5-inch/7-inch acceptance gate.
- The latest Home HMI keeps treatment/pH mode decoding branches, but the old label assignments are commented out. The new `tTraitement`, `tRegulation`, and `tMode` fields should be checked on the actual panels to confirm intended status presentation.
- Both 5-inch and 7-inch physical screens require separate touch, wake, image and firmware-update acceptance tests.

## Maintainer notes

This is a focused tooling update. It does not replace Christophe's current HMI artwork, page layout or the two 800 × 480 TFT images. The 3.5-inch HMI remains a separate authoritative project, while the 5-inch and 7-inch panels intentionally share one authoritative 800 × 480 HMI.
