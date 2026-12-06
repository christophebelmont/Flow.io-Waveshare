# Nextion skins — Origin and Anim

This directory records the **additive** skin work for the 5" and 7" Nextion
Intelligent displays. The current 7.0.0 build still publishes the existing
three TFTs; merely adding this documentation does **not** enable a new skin or
change the OTA manifest.

## Source-of-truth policy

- **Origin** is Christophe's existing 800 x 480 **.HMI master**, the sole
  functional and graphical source of truth: `nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0.HMI`.
- **Anim** is a **derived graphics/layout variant** of the same 800 x 480
  nxwright decomposition. It must never replace or overwrite Christophe's Origin HMI; neither
  Origin's legacy serial commands, configuration names, runtime state semantics
  and page navigation must remain intact. Anim can negotiate its optional Home
  telemetry and safe heater toggle without modifying the Origin HMI.
- The 5" and 7" share the 800 x 480 layout, but require separately compiled
  TFTs with their respective **embedded device IDs**. Never rename one TFT to
  masquerade as the other.
- The existing 3.5" project is an *artistic and animation reference only*.
  It is not to be edited by Anim work.

## Verified source references (dev, 7.0.0)

- 3.5" nxwright home logic:
  `nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source/pages/pageHome.nx`
- 3.5" actual artwork atlas:
  `nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source/pictures/picture-0003.png`
- 3.5" approved pump casing:
  `nextion/assets/flowio-approved-cylindrical-pump-carter.png`
- Official logo used by the 3.5" renderer:
  `data/webinterface/logo-flowio.png`
- 3.5" animation renderers:
  `nextion/scripts/render_nx_home.py` and
  `nextion/scripts/render_nx_dosers.py`
- 5"/7" Origin nxwright home logic:
  `nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source/pages/pageHome.nx`
- HMI-first validated workflow: `nextion/scripts/hmi_reference.py`
- Model-specific 800 x 480 compilation:
  `nextion/scripts/build_nextion_800x480.py`

## Home page interaction contract

The native **Origin** button events below are the functional contract that
Anim's visual touch regions must preserve. Retain the release-time
refresh/reconciliation logic after touch; do not treat a native dual-state
button's optimistic toggle as confirmation from Flow.io.

| Anim touch region | Origin handler | UART command |
| --- | --- | --- |
| Central animated filtration pump + Filtration ON/OFF | `btPump.down` | `23 03 60 09 01` |
| Animated pH dosing pump | `btPHPump.down` | `23 03 60 07 01` |
| Animated treatment dosing pump | `btCHLPump.down` | `23 03 60 08 01` |
| Lighting | `btLight.down` | `23 03 60 0E 01` |
| Robot | `btRobot.down` | `23 03 60 0F 01` |
| Chauffage ON/OFF | Anim-only safe `HomeHeaterToggle` | `23 03 60 11 01` |
| Settings | `bMenu.up` | Navigate to `pageCfgMenu` |
| Alarms | `btAlarms.up` | Navigate to `pageAlarms` |

Heating uses the already implemented `HomeHeaterToggle` firmware command,
which reads the actual state and routes the operation through PoolLogic
interlocks. Anim registers that action only on the ON/OFF half of the frame;
reading the setpoint cannot inadvertently toggle heating. Filtration
RPM and flow fields are similarly outside the ON/OFF touch region.

## State and animation contract

- Filtration: `globals.vaStates` bit 0; central turbine rotates **only** when
  on. Display mode must **never** be inferred from filtration.
- pH injection active: bit 1. Treatment injection active: bit 2.
  These bits drive two independent animated rotor/hose sequences. Inactive
  pumps remain visible without apparent fluid flow.
- Operating mode: derive exclusively from the existing Flow.io state
  convention (Origin currently tests bit 3, then bit 6):
  `Manuel`, `Automatique` (Origin labels it `Auto`), `Hiver`.
  It is a read-only indication, independent from filtration.
- Origin's configured treatment type is represented in bits 19–20 and
  pH correction in bits 21–22. Do not equate configuration with active dosing.
- Wi-Fi RSSI level: bits 16–18, clamped to levels 0–4.
- Retain native dynamic widgets for `tWaterTemp`, `tAirTemp`, `tDate`,
  `tTime`, `tpH`, `tORP`, alarms and existing navigation semantics.

## Anim 800x480 Home candidate (implemented, not OTA-released)

- Approved illustration is the **lossless, SHA-256-pinned** 800x480 wallpaper `nextion/skins/anim-approved-20261204.png`, with provenance stored in `nextion/skins/ANIM_APPROVED_REFERENCE.json`. Preserve the swimming pool, duck, gauges, meter, PAC and all other stationary equipment; do not generate a substitute wallpaper.
- `nextion/scripts/build_anim_candidate.py` extracts Christophe's Origin master with pinned nxwright and derives the entire Anim HMI without modifying the master.
- Native dynamic values: water/air temperatures, time/date, pH/ORP gauges with moving needles, Wi-Fi status, operating mode Manuel / Auto / Hiver.
- **Filtration**: actual ON/OFF, measured RPM and instantaneous m3/h inside the same framed card, turbine driven exclusively by the ON state.
- **PAC/Chauffage**: actual ON/OFF, requested setpoint in degrees C inside its framed card, fan driven by actual heater state bit 11.
- **Compteur a eau**: independent Mode-1 persisted pulse index and cumulative m3, converted from Mode-1 litres via C0; neither cumulative value exists in instantaneous Mode 2.
- Actual pressure in bar and estimated pH/treatment tank levels are dynamic; absent, stale or unconfigured measurements display `--`.
- Four approved footer actions: Eclairage, Alertes, Robot, Reglages; they preserve Origin's behavior.
- Distinct touch hotspots: tapping read-only RPM, flow or PAC setpoint will not turn equipment on/off.
- Independent sprite cycles for filtration pump, two dosers and PAC fan. NO animation of pool water.
- Weather icon is decorative; a live weather-code source is not yet implemented.
- One derived 800x480 HMI, two separately compiled model-specific TFTs for NX8048P050_011 and NX8048P070_011.
- Native simulation displays `--` until actual Flow.io telemetry; no sample values are baked into the candidate wallpaper.

## Owner-approved image: immutable-artwork HMI construction (4 December 2026)

The **PNG itself is the graphical reference**; the HMI and its pinned nxwright
decomposition are the technical references for pages, component identities,
events, UART/UDP controls and model-specific TFT compilation.

1. Copy the approved 800x480 PNG intact; never redraw the complete screen
   to accommodate widgets, animations, values or commands.
2. Clean only the narrowly declared live-data rectangles; all other source
   pixels remain exactly unchanged. Small explicitly approved fixes, such as
   the pH 6.9/7.0 colored arc, are bounded and checked pixel-by-pixel.
3. Overlay native text, live needle values and action hotspots at their
   approved coordinates. Use actual Flow.io telemetry; no baked demo data.
4. Animate only isolated rotors, blades, robot, spotlight, valve lever and
   state-specific button pictograms cropped from the existing artwork. The
   surrounding casings, pipes, borders, pool and rubber duck never move or
   get repainted.
5. Before nxwright, run `python nextion/scripts/visual_reference_gate.py
   check-source` and `python nextion/scripts/test_nextion_immutable_wallpaper.py`.
   Next compile/reextract/simulate the true HMI with the pinned nxwright and
   inspect native screenshots against the owner's approved PNG.
6. Compile both 5in/7in TFT hardware models independently, preserve the
   original Origin pages, and keep test artifacts separate from OTA/release
   publication. Green CI is not a substitute for visual review.

The mutable-area whitelist is
`nextion/scripts/anim_reference_patches.py:DYNAMIC_WALLPAPER_REGIONS`.
Do **not** make a larger mask merely to silence a visual-difference test.

## Delivery gate

Before the first Anim TFT is published:
1. Build an isolated Anim source by extracting the official Origin HMI;
   never overwrite that HMI or the versioned 3.5" HMI.
2. Produce an authentic nxwright/Nextion `pageHome` preview at 800 x 480
   for visual approval; validate all animated frames and tap hitboxes.
3. Compile both distinct target models; verify each internal TFT device ID,
   integrity, resource size, and serial behavior.
4. Ensure Origin and the 3.5" output stay byte-for-byte unchanged.
5. Only then extend OTA manifest, skin selection and versioned filenames
   without blocking existing clone/pull/push workflows.

**Current status (3 December 2026):** the candidate workflow verifies Origin preservation,
lossless HMI roundtrip with pinned nxwright, native previews of all nine pages,
and independent TFT compilation for both models. It exports a workflow artifact
`Nextion-Anim-800x480-CANDIDATE` with HMI, both TFTs, hashes and native PNGs.
This is a **hardware-untested candidate**, not an official release or OTA.
Neither the Origin master, the 3.5-inch project, the OTA manifest nor `dev` is changed.


## Dual-Home candidate — Origin + Anim in ONE HMI (2026-12-03)

This branch supersedes the earlier idea of publishing two separately selectable OTA TFT
skins. The 5-inch/7-inch HMI now **contains both Home pages** and shares all of
the other menus and resource banks. The release manifest continues to need only **one TFT
per hardware model**, not one per visual skin.

Stable physical page indices in the 800x480 HMI:

- 0..8: the nine historical Origin pages, with native page names,
  scripts, components and existing picture/font IDs preserved in order.
- 9: page09, an intentionally blank spare page for future extension.
  Neither normal navigation nor the skin setting targets this page.
- 10: pageHomeAnim, derived from the previously validated Anim candidate.
  It preserves the logical Home event (23 02 50 00) and negotiates the
  additional Anim telemetry (23 03 60 12 01).

The generator nextion/scripts/build_dual_home_candidate.py extracts the
canonical Origin HMI, appends the two new pages and Anim-only assets, and fails
if any historical page scripts/components or resource IDs change.
GitHub Actions workflow nextion-dual-home-candidate.yml builds one combined
HMI and two **separate model-specific** TFTs, verifies SHA-256 and device IDs,
and uploads native PNGs of all eleven pages.

Flow.io persists hmi/nextion/home_skin with values origin (default) or
anim. The existing UART / UDP HomeStateBits packet carries the choice in
bit 23; the shared Nextion UART driver switches pages only while on Home.
At boot, the driver probes globals.vaDualHome.val == 1 before ever
opening pageHomeAnim; legacy HMI installations without the marker stay
on Origin. Existing HMI menu buttons may still return to pageHome;
the next Home state update applies the selected skin.

**Delivery status:** GitHub Actions-generated HMI/TFT files are TEST
CANDIDATES only. The existing Origin master, the 3.5-inch display,
the OTA manifest, and the dev branches are not overwritten. Screen
hardware validation and deliberate release promotion remain separate.

## PAC fan animation correction (2026-12-03)

The P-series Anim generator previously rotated a 68x68 crop around its
geometric centre (559,266) with only a 25px inner radius, although the blue
rotor hub in the source artwork is centred around (561,268) and the tips
extend beyond that mask. This made the outer blades stick and the centre wobble.

The generator now uses a 76x76 source crop, a rotor pivot at (561,268), a
33px moving disk, a stable hub and unmoving casing; the eight generated frames
advance by 15 degrees at 120ms per frame. The first frame remains precisely
identical to the approved PAC artwork. Only actual heater state bit 11 enables
the timer; OFF stops and resets it. Automated image tests verify the outer
blade tips move while the casing and hub remain identical pixel by pixel.
Hardware PAC/RS485 readiness and start interlocks are unchanged.
