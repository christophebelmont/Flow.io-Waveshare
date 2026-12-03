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

## Outstanding visual requests — NOT YET VALIDATED

- [ ] Replace blurry baked pH and ORP dial labels with clear native labels.
- [ ] Precisely recenter the ORP value rectangle inside the gauge.
- [ ] Make water temperature visually transparent over pool water, with no
      opaque original wallpaper behind it.
- [ ] Improve the pH tank → mini-doseuse pipe and harmonize its routing.
- [ ] Remove pH-/Cl labels baked into the tanks.
- [ ] Make both tank percentage labels truly transparent and properly centered.
- [ ] Fit both water-meter values fully inside their respective inner frames.
- [ ] Match the Alertes button's visual style to the other footer buttons
      while keeping green=no alert and red=alert.
- [ ] Lift/recenter the Wi-Fi glyph so it stays within the header.
- [ ] Fix December rendering (accent/charset) and handle month lengths.
- [ ] Center time and date independently inside the actual header segments.
- [ ] Render outdoor temperature transparently, with no overflow.
- [ ] Verify manometer pressure cartouche symmetrically centered on dial
      (previously extended too far to the RIGHT).
- [ ] Confirm the PAC/filtration LCD status dot, setpoint, RPM and flow fit,
      with NO touch zone covering any LCD value.
- [ ] Confirm all four 32px state-based power buttons have one style and
      equally sized touch zones.
- [ ] On real display, validate centered pH and ORP dosing rotor motion.
- [ ] On real display, validate the original robot drawing dances rather
      than spinning around its axis.
- [ ] On real display, verify the new pool LED spotlight icon: dark OFF,
      light and pulse ON.
- [ ] On real display, verify slower filtration rotor cadence.
- [ ] On real display, verify PAC rotor stays within its grille and moves
      only when Flow.io confirms heating ON.
- [ ] Investigate PAC command errors such as NotReady from the actual
      runtime/driver; do not override safety interlocks.
- [ ] Test local UART and RemoteDisplay UDP paths and physical screen sleep.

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

Native HMI/TFT CI test **passed**:
https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47145173851

This tests the source and build logic; it is not evidence that real display
transitions have been physically tested. The last user-approved candidate
on the feature branch has NOT been replaced by this test version.

Other test-only work: 3-vane mini-doseuses (centering and gradual steps),
original robot icon with dancing motion, pool LED icon instead of the
cartoon bulb, filtration timer 50→140ms on Anim only.

Visual review artifacts:
https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47145656606
