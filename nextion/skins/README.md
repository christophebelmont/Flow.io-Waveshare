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
  serial commands, configuration names, runtime state semantics nor page
  navigation may diverge from Origin.
- The 5" and 7" share the 800 x 480 layout, but require separately compiled
  TFTs with their respective **embedded device IDs**. Never rename one TFT to
  masquerade as the other.
- The existing 3.5" project is an *artistic and animation reference only*.
  It is not to be edited by Anim work.

## Verified source references (dev, 7.0.0)

- 3.5" nxwright home logic:
  `nextion/tests/NX4832K035_011/7.0.0/source/pages/pageHome.nx`
- 3.5" actual artwork atlas:
  `nextion/tests/NX4832K035_011/7.0.0/source/pictures/picture-0003.png`
- 3.5" approved pump casing:
  `nextion/assets/flowio-approved-cylindrical-pump-carter.png`
- Official logo used by the 3.5" renderer:
  `data/webinterface/logo-flowio.png`
- 3.5" animation renderers:
  `nextion/scripts/render_nx_home.py` and
  `nextion/scripts/render_nx_dosers.py`
- 5"/7" Origin nxwright home logic:
  `nextion/tests/NX8048P050_011/7.0.0/source/pages/pageHome.nx`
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
| Central animated filtration pump | `btPump.down` | `23 03 60 09 01` |
| Animated pH dosing pump | `btPHPump.down` | `23 03 60 07 01` |
| Animated treatment dosing pump | `btCHLPump.down` | `23 03 60 08 01` |
| Lighting | `btLight.down` | `23 03 60 0E 01` |
| Robot | `btRobot.down` | `23 03 60 0F 01` |
| Settings | `bMenu.up` | Navigate to `pageCfgMenu` |
| Alarms | `btAlarms.up` | Navigate to `pageAlarms` |

The heating icon/function from Origin must be separately audited before
introducing a new touch handler; do not invent a serial command for it.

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

## Agreed Anim home direction (not yet implemented)

- Solid dark/navy background, consistent with the approved 3.5" artwork.
- Header: **official Flow.io wave logo + “flow.io”**; date, time,
  Wi-Fi level, **outdoor** temperature.
- Center: larger 3D filtration pump with rotating blades and a single
  touch region; show water temperature with the pool/thermometer symbol.
- Large, readable pH and ORP dials with real-time values and five coloured
  sectors.
- Two miniature peristaltic pumps with independent dosing animations and
  touch regions; no duplicated pH/treatment buttons.
- Dedicated **Mode** readout: Manuel / Automatique / Hiver.
- Keep the Origin home controls for lighting, heating, robot, alarms,
  settings, with verified semantics and no filtration duplicate.
- Layout goal: one 800 x 480 design shared between 5" and 7", using
  the actual 3.5" sprites/artwork as source material — **no fabricated
  replacement drawing**.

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

**Current status:** isolated Anim candidate generator, Origin-parity test and
GitHub Actions validation workflow committed. No native preview has yet been
reviewed and no Anim HMI/TFT has been promoted. This is not a released skin.
