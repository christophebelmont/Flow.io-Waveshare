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

- Approved illustration is the static 800x480 wallpaper `nextion/skins/anim-artwork-800x480.avif`. The swimming pool and duck remain static.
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
