# Nextion 3.5 compact 7.0.0 — verified candidate

Test-only files tracked on feature/nextion-anim-skin-20261202.

- An optimized full HMI, including all 8 original pages.
- A model-specific NX4832K035_011 TFT, size **3,766,920 bytes**.
- ACTIVE.json pins the original and new SHA-256 and enables the
  candidate in this feature branch's local binary/ OTA manifest only.

The original master and release TFT remain unchanged in
nextion/releases/7.0.0/. The 36 moved source atlas regions are
pixel-exact to the master, as shown in the CI log and baseline.
No fonts, visible pixels, touch zones, pages or animations removed.
Physical screen signoff is still required before upstream merge.

Source validation:
https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47115440890
