# Anim 5″/7″ — visual and functional validation checklist (2026-12-03)

This is the **test branch** record only. `feature/nextion-anim-skin-20261202`, `dev`,
the original Origin HMI and official releases must remain unchanged until
native preview comparison, all functional tests, and hardware sign-off.

## Source and build rules

- Authoritative source: official Origin HMI, extracted with pinned nxwright.
- Preserve all nine Origin pages, scripts, IDs, event handlers, UART/UDP
  commands and page order. Anim is page 10, page09 is reserved.
- For each attempt: extract HMI → stage source → nxwright check/build →
  reextract/check → independently compile/read both 5″ and 7″ TFTs →
  open actual 800×480 screenshots and inspect ON/OFF/animated states.
- A successful compilation alone is **not** visual acceptance.

## Revalidated with genuine compiled NXWright runtime PNGs

The former static-only screenshot was NOT a sufficient visual test. The tests
now execute the extracted, rebuilt HMI in the NXWright headless simulator,
inject confirmed equipment state bits and representative telemetry, advance
the native timers, then save actual 800×480 screenshots. A script-level PASS
without a visibly changed screenshot is no longer treated as acceptance.

**Verified in software and inspected on native screenshots:**

- [x] Replace baked/blurry pH/ORP dial captions with native, centered labels
      and repaint them after the live needle to prevent disappearance.
- [x] Center pH/ORP live readings in their dial LCDs.
- [x] Remove opaque water-temperature plate and restore pool-water texture,
      preserving the separate mode cartouche and original duck/thermometer.
- [x] Remove baked pH-/Cl labels AND both static percent signs inside tanks.
- [x] Add real transparent centered 85% / 75% values, with -- for unavailable
      telemetry and without baked sample values.
- [x] Fit independent water-meter index and cumulative m³ test readings.
- [x] Green normal / red active alarm footer verified by actual live screenshots
      and pixel-state changes; alarm can reset to green.
- [x] Wi-Fi glyph lifted into header without overlap.
- [x] Date/time each horizontally centered; ISO-8859-15-specific Anim font
      fixes Décembre, Février, Août, with Septembre width checked.
- [x] Outdoor temperature -12.5°C remains visible and within header bounds.
- [x] Pressure cartouche centered; real 1.20 bar fits.
- [x] Four uniform 32px state-based power switches and passive RPM/flow/PAC
      setpoint displays; only switch hotspots toggle equipment.
- [x] pH and ORP rotors independently advance when actual injection bits
      are active; the other rotor remains still.
- [x] Filtration is slower on Anim only (50ms Origin → 140ms Anim).
- [x] Robot uses its ORIGINAL silhouette, dances (small tilt and bounce)
      without turning its whole footer blue, and rest pixels are preserved.
- [x] Pool LED is dark OFF, bright ON and actually pulses at +200ms.
- [x] PAC fan moves within static grille, only with actual heating bit.
- [x] Stopping filtration, PAC or robot while lighting bit stays ON changes
      zero pixels in the lighting icon in all three actual runtime cases.
- [x] Original nine Origin pages, scripts, IDs and pictures unchanged;
      5″ and 7″ TFTs independently compiled and model IDs validated.
- [x] Pinned NXWright, Pillow future-compatibility check, re-extraction,
      native previews and SHA-256 checks completed in GitHub Actions.

**Open / requiring a physical 7″ or 5″:**

- [ ] pH tank → mini-doseuse pipe cosmetic routing requires final physical
      visual sign-off; its approved original path is preserved.
- [ ] Physical centering and smoothness of both real dosing rotors, robot dance,
      pool LED, slower filtration and PAC fan on the TFT glass.
- [ ] PAC NotReady and other safety-interlock responses with real RS485
      hardware. This visual project does not bypass PoolLogic readiness.
- [ ] Real sleep/wake, touch accuracy and UART-local / RemoteDisplay-UDP
      end-to-end trials. Serial command codes and existing protocol sources
      have not changed during this isolated visual repair.
- [ ] Owner approval of corrected screenshots before promotion to
      feature/nextion-anim-skin-20261202, dev or OTA.

**Latest passing CI:** https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47157471664
(test candidate only; both model-specific TFTs and dynamic screenshots attached).

## Newly found functional regression: unrelated equipment changes lighting icon

User observation: **stopping filtration, PAC, or robot changed the lighting
icon even though lighting did not change.**

Root cause in the derived Anim HMI: global `bUpdateBt` re-rendered lighting
on EVERY `vaStates` change. A stop of bit 0 (filtration), bit 11 (PAC), or
bit 9 (robot) caused the lighting ON image to jump to its initial animation
frame even with bit 10 unchanged.

Candidate correction on THIS isolated test branch:
- Dedicated `vaAnLightPrev` and `vaAnRobotPrev` initialized at page load.
- A guarded `xpic` for each, executed only when its own state bit changes.
- The timer still pulses lighting when its real state is ON, independently
  of other equipment.
- New CI regression verifies no lighting repaint for three unrelated
  OFF transitions, both with lighting OFF and ON.

Initial source-only CI check (no longer an acceptance criterion):
https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47145173851

This tests the source and build logic; it is not evidence that real display
transitions have been physically tested. The last user-approved candidate
on the feature branch has NOT been replaced by this test version.

Other test-only work: 3-vane mini-doseuses (centering and gradual steps),
original robot icon with dancing motion, pool LED icon instead of the
cartoon bulb, filtration timer 50→140ms on Anim only.

Current actual native runtime previews, dual HMI and model-specific TFT artifacts:
https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47157471664
