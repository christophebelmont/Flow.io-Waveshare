# Web dashboard — independent sensor selection

## Configuration

The Web dashboard's **Sondes** card has a **Gérer** button that opens a
multi-selection dialog. Available choices come from the Runtime UI sensor
manifest plus usable, available DataStore measurements (including I2C and
derived values). At most 32 readings can be selected. An empty selection is
valid, and the card still exposes **Gérer**.

The selection is persisted by ConfigStore:

- Module: `hmi/web/sondes` (under `flow.io / hmi` in the Config Store tree).
- Field: `runtime_ui_ids`, containing comma-separated RuntimeUiIds in display
  order, for example `2201,2202,2203,2204`.
- NVS key: `hmiwbsns`.
- Sentinel `-`: deliberately no selected sensors, **not** an instruction
  to copy from TFT.
- Field `presentation` (NVS key `hmiwbprs`): optional per-selection settings
  encoded as compact JSON tuples `[runtimeUiId, friendlyName, hexColor, mode]`.
  For example: `[[2201,"Température piscine","#20C5D8","a"]]`.
  Mode `a` shows the existing range gauge when metadata supplies a range;
  `r` requests a gauge (also dependent on configured range); `v` displays
  the bare value and unit, with no empty range bar.
- The **Gérer** dialog provides ordered items with Up/Down, custom friendly
  name (up to 48 UTF-8 bytes), display mode and individual color. New sensor
  selections default to their existing label and color. The color also
  marks value-only tiles. The original TFT selections are never modified.

## One-time initialization

If the Web configuration key is **absent**, the server copies all **enabled**
TFT S3 sensor slots, keeping their configured order and RuntimeUiIds. The
source modules are `tft/s3/sensors/slot00` through `slot09`
(`flow.io / hmi / tft / sensors / slotXX` in the Config Store UI).
The copied selection is saved immediately under `hmi/web/sondes`.

This is a one-time migration: later changes to the TFT slots do not alter
the Web list, and Web edits never write TFT configuration. If the TFT module
is not registered, the existing compiled TFT default values remain the
migration fallback. An explicitly empty Web selection remains empty after
reboot.

## HTTP endpoints

- `GET /api/runtime/web_sondes`: returns
  `{ok:true,max:32,ids:[...],presentation:[[id,name,color,mode],...]}`,
  initializing from TFT on first use.
- `POST /api/runtime/web_sondes`: form field `ids` containing an **ordered**
  comma-separated list; `presentation` may hold the JSON tuples. Empty `ids`
  and `presentation: []` persist an intentionally empty list.
- `GET /api/runtime/dashboard_slots`: sensor `slots` are ordered by the Web
  selection and include the custom label, `bg_color`, and `display_mode`.
  `alarm_slots` remain unchanged.

## Regression scope

The TFT keeps its ten independent sensor slots, and the Web card accepts up
to 32 selected readings. Source-level tests live in
`scripts/tests/test_web_dashboard_tft_sensor_slots.py`. A firmware build
and a real browser/ESP32 test are still required to validate the change
end to end.
