# Nextion RemoteDisplay (ESP32)

Source imported from [stephdust/Flow.io-RemoteDisplay](https://github.com/stephdust/Flow.io-RemoteDisplay), main branch, on 2026-11-29. The original source tree and ESP32-only partition map are preserved under this folder; the old HMI/TFT binaries are deliberately not imported because the repository's `nextion/` is the authoritative display source.

## Build and flash

From repository root:

```bash
pio run                                # default: Waveshare ESP32-S3 + SPIFFS only
pio run -e all                         # full S3 + Nextion + RemoteDisplay, verify manifests
pio run -e Flowio-waveshare-esp32-s3   # S3 firmware + paired SPIFFS only
pio run -e nextion                     # Nextion HMI/TFT only
pio run -e NextionRemoteDisplay        # classic ESP32 firmware only
pio run -e NextionRemoteDisplay -t upload
pio device monitor -b 115200
```

This environment uses ESP32 DevKit V1, Arduino/pioarduino 55.03.313 (same platform tool release as the Waveshare S3, while retaining the classic ESP32 DevKit V1 board), without PSRAM. Firmware and its standalone SHA-256 manifest are exported to `NextionRemoteDisplay/binary/`; its artifact is also added to the root release catalogue, independently of the S3 A/B manifest.

Bare `pio run` builds only Waveshare firmware/SPIFFS. Use `pio run -e all` for the sequential complete build (S3, Nextion, RemoteDisplay) and validation of both OTA manifests; each individual `-e` environment remains available. The Waveshare environment no longer includes a nested Nextion target. `pio run -e nextion` and each other single-environment command remain available. `NextionRemoteDisplay/src` and `NextionRemoteDisplay/include` are isolated from the main S3 sources.

## Compatibility and status

The remote ESP32 uses UART for its Nextion screen and UDP port 42110 for Flow.io communications. The original imported 0.7.2 firmware used TFT 6.0.0; the current integrated dev build declares RemoteDisplay 2026.12.3 and TFT 7.0.0. On 2026-12-08 the maintainer accepted the shared TFT upload after eight successful physical updates (3.5″ and 7″, both transports); no physical 5″ was available. See the [current OTA reference and test record](../docs/integration/nextion-ota.md). This validation concerns TFT OTA, not every feature or migration of the old repository.

Original remote repository history remains available at the URL above; this folder is a source snapshot, not a Git subtree preserving the commit ancestry.

## Shared HMI code (both ESP32 targets)

The following sources are now authoritative under `shared/hmi/`:

- `HmiUdpProtocol.h/.cpp`: UDP v7 framing, CRC, command serialization.
- `HmiUdpTransport.h`, `HmiUdpTiming.h`: reliable slots, ACKs, sequence wrap, bounded queues and receives, peer filtering and common timing.
- `NextionDriverUart.inc`, `NextionBaudDiscovery.h`, `NextionUart.h`: shared UART driver and command helpers.
- `NextionTftUpload.h`: one TFT session for both targets, fixed 460800 baud, block ACKs and ready-frame validation; `shared/core/OtaSha256*.h` provides the shared SHA-256 utilities.
- `HmiCommandIds.h`: canonical numeric commands interpreted by Flow.io.
- `HmiDisplayIdentity.h`, `NextionDisplayIdentity.h/.cpp`: canonical Nextion model detection, compatible TFT filename parsing and version comparison.

The old file locations are *thin compile/include adapters*, not divergent copies. Each PlatformIO environment compiles the shared implementation using its own hardware/compiler flags. GPIO, normal UART configuration, Wi-Fi, OTA acquisition/orchestration, partitions and memory management remain separate. The common TFT transfer rate cannot be overridden by a board setting.

### TFT 6.0.0 -> 7.0.0 behavior

One ESP32 RemoteDisplay firmware supports both versions without an intervening ESP32 flash. `globals.vaVersion.txt` is read at boot and periodically, and the Nextion `connect` response is parsed for actual hardware identity. Only **7.0.0 on the NX4832K035 (3.5-inch)** uses full-row menu hotspots; 7.0.0 on 5/7-inch Nextion and 6.0.0 on all displays keep the legacy layout.

For legacy 6.0.0 controls, Auto toggles explicitly select Manual or Auto using the last published status bits; they do not cycle unexpectedly into Winter. The old Winter toggle enters Winter, or returns to Manual if already in Winter. Until the first state bitmap arrives, these legacy mode toggles are ignored rather than making an unsafe assumption. Independent pH/ORP auto buttons (old event IDs 6/7) are retired in Flow.io and are deliberately *not* remapped to an unrelated action. Other existing controls and legacy menu layout are retained.

The direct maintenance portal still supports streamed UART transfers of 4096-byte blocks through the common session; firmware ESP32 OTA remains independent. The portal now checks the **canonical filename's Nextion model** against the model reported by the connected display, and refuses a transfer if identity is unknown or differs. This is a protection against accidentally choosing the wrong named artifact, **not a cryptographic inspection of the TFT contents**. Choose an original trusted firmware file matching its name; do not rename a TFT for a different model. Old generically-named TFT files must be obtained with their model-specific canonical release filename before using the portal. For manifest-driven Flow.io updates and the separate recovery authorization, see [the current OTA reference](../docs/integration/nextion-ota.md).

### Regression gates

```bash
python scripts/tests/test_shared_hmi_contract.py
python NextionRemoteDisplay/scripts/tests/test_nextion_udp_menu_compat.py
pio run -e NextionRemoteDisplay
pio run -e Flowio-waveshare-esp32-s3 -t buildprog
```

GitHub Actions runs the contract checks and builds both targets. Physical testing is tracked separately; TFT OTA is accepted on the 3.5″ and 7″ models, not physically tested on the 5″. Other hardware behavior is not certified by this result.

## PlatformIO Core compatibility regression

The original RemoteDisplay platform `55.03.38` included a `builder/penv_setup.py`
that explicitly installs `pioarduino/platformio-core` **v6.1.19** into the
shared `~/.platformio/penv` during the ESP32 build. A successful RemoteDisplay
build therefore downgraded the CLI required for the next ESP32-S3 build.

Both environments now pin `platform-espressif32 55.03.313`, which requires
Core 6.2.0 or newer. The classic ESP32 board, compile flags, memory profile,
partition table, UART pins, and independently exported binary remain unchanged.
The CI builds RemoteDisplay **then Flow.io ESP32-S3 in the same runner** to catch
any renewed Core downgrade. When updating a local machine affected by the old
platform, repair the existing Core once; do not install a second CLI.

The CI pins the **single** `pioarduino==6.2.0` Core distribution, not a simultaneous
installation of `platformio`, `pioarduino` and `pioarduino-core`. This prevents
older Core packages from overriding the `pio` entry point in a shared penv.

## Manifest-driven RemoteDisplay firmware OTA in Flow.io

- The Flow.io OTA page keeps both **Nextion** and **RemoteDisplay ESP32**
  update components. The RemoteDisplay component is shown whenever its UDP
  transport is enabled; when the ESP32 is disconnected or its source IP is
  not authenticated, both firmware-version fields stay blank and the action
  is disabled, even if a firmware file exists in the manifest. The Nextion
  entry stays visible; its remote update is disabled when the display is offline.
- The standalone RemoteDisplay package still has its own
  `NextionRemoteDisplay/binary/manifest.json`, with SHA-256, size and classic
  ESP32 target `esp32doit-devkit-v1`. Its schema is not merged with Flow.io's
  A/B firmware + SPIFFS release.
- Run `pio run -e all` for the integrated release. Once the remote ESP32 is
  built, its exporter also copies the versioned RemoteDisplay `.bin` to the
  root `binary/` catalogue and adds `artifacts["remote-display"]` to the
  **root `binary/manifest.json`** (independent of `release.json`).
  Publish the resulting local root `binary/` files together to the HTTP directory configured in the Flow.io Config Store.
- A connected RemoteDisplay displays its ESP32 firmware version via a small
  optional UDP v7 message, separately from the TFT version and physical model.
  The OTA page selects the release automatically from the checked root
  manifest, validates target, filename, size, source host and SHA-256, and
  uses native RemoteDisplay HTTP pull on compatible firmware (see Direct RemoteDisplay firmware OTA below). Browser upload is a legacy compatibility path.
- The RemoteDisplay Web portal remains available for direct maintenance but
  is not displayed inside the normal Flow.io firmware update flow. A hidden
  same-origin iframe is used solely as an HTTP upload bridge, authorized by
  the paired Flow.io source IP exposed by the remote device.
- An existing RemoteDisplay running the older Web portal cannot yet receive
  the automatic postMessage command. Flow.io waits up to 12 seconds for the
  optional browser `ready` message; when it does not arrive, it starts the
  **legacy compatibility upload** using the already manifest-checked and
  SHA-256-verified binary. No manual firmware picker or embedded configuration
  portal is required. The hidden iframe is kept eager and visually offscreen
  rather than `display:none` (which can defer loading in some browsers).
  An explicit `error` from the modern authenticated bridge never triggers
  the legacy fallback.
- The legacy POST uses a 120-second upper bound and its HTTP response is
  opaque. The old firmware cannot report upload percentages; Flow.io replaces
  0% with indeterminate transfer progress and waits for the **new** firmware
  version to be announced via authenticated UDP after reboot. Neither an
  opaque HTTP response nor a socket reset is counted as OTA success. If an
  operation fails or completes, the next update click opens a fresh attempt.
  This version-recheck happens after the transfer, not during the transfer.
- For legacy browser transfers that fetch the binary directly, the update HTTP server must allow browser cross-origin reads of the binary
  from the Flow.io page (CORS `Access-Control-Allow-Origin` for the Flow.io
  origin, or `*` for public release artifacts). Without CORS the automatic
  download fails safely before transmitting firmware; the OTA page shows
  a precise error rather than asking to choose an arbitrary file.
- The Nextion `.tft` remains distinct: firmware selection is still bound
  to the physically detected model and cannot be substituted with an ESP32
  firmware image.

### Nextion identity and filtration animation over UDP

- Physical Nextion model detection happens on the RemoteDisplay UART and is
  sent to the paired Flow.io via the existing `DisplayIdentity` UDP v7 packet.
  If model detection fails at boot, the remote retries every 5 seconds
  (when the display is awake and configuration rendering is idle), reporting
  the first confirmed model immediately. The 3.5/5/7-inch compatibility
  whitelist and the model-specific TFT selection are unchanged.
- `HomeStateBits` is already sent in the reliable UDP queue. The receiver
  now ACKs only **after** a successful Nextion UART write. A temporary UART
  failure leaves the existing UDP retry pending rather than acknowledging
  a filtration state that the physical screen never received. Config pages
  still intentionally defer Home drawing and request a full Home refresh on
  return; sleeping displays resume from the wake full refresh.
- The 3.5-inch Home page explicitly restarts its 50-ms animation timer after
  page reload/wake. The shared 5/7-inch Home event re-arms its own 50-ms
  propeller timer when the enabled state differs from physical filtration bit
  0, even if the remaining Home state has not changed. It does **not** reset
  an already-running timer every 200-ms UI refresh.
- All animation remains local to Nextion; no new periodic UDP traffic is
  generated. In particular `HMI_HOME_STATE_FILTER_PUMP_ON` (bit 0) remains
  authoritative and OFF means stationary.
- Preflight on a local clone:
  `python3 scripts/tests/test_remote_filtration_animation.py` and
  `python3 nextion/scripts/test_nextion_animation.py`. Compile both ESP32
  targets and the Nextion TFTs with `pio run -e all` before hardware testing.
  Test running/stopped transitions, wake, Home -> Config -> Home, disconnect
  and UDP reconnect, plus the 3.5/5/7-inch model report.

### MQTT runtime / Home Assistant diagnostics

Flow.io publishes the active Nextion under one MQTT
`<baseTopic>/<deviceId>/rt/nextion/` hierarchy: `transport`, `connected`,
`firmware_version` (TFT), `remote/ip` and
`remote/esp32_firmware_version` (ESP32). No extra HTTP or UDP probe is
required. Values are retained, checked every 3 s and published on change;
unavailable fields become `-`. The five Home Assistant diagnostics and
cleanup of the obsolete `rt/remotedisplay/` keys are described in
[the current transport contract](../docs/hmi-nextion-boot-transport.md).

## Independent OTA manifests (mandatory verification)

The main OTA UI requires `manifest.json` in the HTTP directory configured by
`flow.io/system/fwupdate/update_path` (locally generated as `binary/manifest.json`) with **Flow.io ESP32-S3
firmware**, paired **SPIFFS** and all **three model-specific Nextion TFTs**.
The paired firmware+SPIFFS `flowio-release-<version>.json`, `release.json`
and OTA ZIP keep their original, independent schemas. A standalone Flow.io
build copies missing *precompiled* model-specific TFT releases (no nxwright
compile), preserving any already-built local TFT.

The classic RemoteDisplay's `NextionRemoteDisplay/binary/manifest.json`
has a separate schema and must always contain its own **ESP32 firmware**,
with an existing file, matching byte size and SHA-256. It is intentionally
not merged into the Waveshare OTA manifest: the two devices use different
update endpoints and flashing formats. The remote portal's Nextion firmware
upload accepts a direct model-validated TFT file; it does not fetch this
firmware manifest.

Release verification (also enforced in CI after the build sequence):

```bash
python scripts/verify_release_manifests.py --scope all
# Independently:
python scripts/verify_release_manifests.py --scope main
python scripts/verify_release_manifests.py --scope remote
```

All required artifacts must be present before publishing the locally generated
files from `binary/` and `NextionRemoteDisplay/binary/` to the OTA server.
The local export directories are not HTTP path requirements. For the Flow.io
managed OTA flows (firmware, SPIFFS, local Nextion TFT, RemoteDisplay firmware
and remote Nextion TFT), the Config Store is the sole source of the release
server host and directory. `/binary` is only the initial configuration default;
other configured directories, including `/`, are supported. Keep manifest and
artifacts together in the configured HTTP directory.

## Shared-code inventory: no duplicated HMI UDP implementation

The canonical `shared/hmi/HmiUdpProtocol.cpp/.h` implements/declares the UDP packet
format and CRC. The files with the same names under `src/Core/Hmi/` and
`NextionRemoteDisplay/src/Core/Hmi/` are tiny **compile/include adapters**:
PlatformIO automatically discovers C++ source files in each target's
`src/` directory, while the canonical shared source lives outside both.
The adapters are required by the current independent build environments;
do not change their code or introduce separate protocol implementations.

`shared/hmi/NextionDisplayIdentity.cpp/.h` follows exactly the same
adapter pattern. `shared/hmi/HmiCommandIds.h` is the authoritative list of
wire command numbers. `shared/hmi/HmiDriverTypes.h` now owns the common
HMI events, state/alarm bits, driver interface and the shared wire-facing
types; its two target-local headers only forward to it.

`src/Modules/Network/HmiUdpServerModule/` runs the **controller-side
server**. `NextionRemoteDisplay/src/Modules/FlowConnectDisplay/
FlowConnectDisplayUdpClientModule/` runs the **display-side client**.
These complementary modules are not duplicate sources. They both use
`HmiUdpTransport.h` and `HmiUdpTiming.h` for reliable transport and session
primitives, retaining their distinct application policies and PSRAM/internal
RAM storage. The common UDP v7 layout and port 42110 are unchanged.
See the [transport contract](../shared/hmi/README.md).

Some similarly named types remain intentionally target-specific. In
particular, `Core/Services/IHmi.h` differs because the local S3 and
remote ESP32 have different update/driver hooks; `ConfigMenuModel.h`
differs in limits (64 vs 24 rows) and navigation, matching their
respective firmware sources. Do not copy one over the other.

The `scripts/tests/test_shared_hmi_contract.py` regression gate checks
forwarding headers and critical UDP wire constants in CI.

## Shared HMI header modules (2026-11-29)

The common headers are split by responsibility:
`shared/hmi/HmiEventTypes.h` owns command events, home fields, state/alarm
bits; `HmiWireTypes.h` owns the UDP v7 packed structures and fixed numeric
wire IDs; `HmiViews/ConfigMenuView.h` owns configuration view models; and
`HmiDriverTypes.h` owns the driver interface. `HmiUdpProtocol.h` remains
the original public API and includes the new wire definition header.

`ConfigMenuModel.h` is still different between both targets: its shared
view is parameterized for **64-byte keys on the S3** and **28-byte keys on
RemoteDisplay**. Their existing class implementations, capacities and
update APIs are intentionally left separate. The UDP v7 packet size and
six-row payload remain binary-compatible; regression tests compile host-side
C++ assertions and CI compiles both ESP32 firmwares.

## Proposal 1: strictly identical Core utilities and generator

The source of truth for identical Core utilities and service interfaces is
`shared/core/`. Legacy target-local paths remain thin include/compile
adapters. Real `ServiceRegistry`, `LogSinkRegistry` and `SystemStats`
code is compiled once per target from the shared implementation; board-specific
ServiceIds, logs, serial pins and memory choices remain unchanged.

`shared/build/generate_datamodel.py` is the canonical module data generator.
The two former `scripts/generate_datamodel.py` entry points retain their
PlatformIO invocation paths, passing **separate** Waveshare and RemoteDisplay
source roots. Each writes only its own `Core/Generated/` output.

The HMI protocol, model identification, 6.0.0/7.0.0 branches, UDP v7
wire ABI, OTA paths and manifests have **not** changed in this proposal.
Validation: `python scripts/tests/test_shared_core_contract.py`, followed
by both firmware compiles, v6/v7 HMI regression checks and OTA verification.


## Historical RemoteDisplay browser upload bridge

This section documents the earlier ESP32 firmware upload mechanism; the
current manifest-based workflow is described above. It is not the current
Nextion TFT update path.

When the remote transport is active (`hmi/nextion/transport=remote` at boot), Flow.io shows a dedicated
**RemoteDisplay** update row. It obtains the remote unit's current IPv4 address
from an accepted, live HMI UDP `Hello`, not from the controller's local IP.
A disconnected remote stays visible but the update button remains disabled.

The button opens the embedded **remote ESP32's own Web updater**.
The browser uploads a `.bin` directly to
`http://<remote-ip>/api/system/firmware`; firmware bytes are never
proxied through the Waveshare, its `/fwupdate/` endpoint, or UDP.

**Traffic-independent monitoring design:** during the upload, the remote page
sends the browser's real `XMLHttpRequest.upload` byte counters to the parent
Flow.io page using origin- and channel-checked `window.postMessage`. This is
in-browser communication and generates **no additional Ethernet/Wi-Fi polling
or UDP packets**. The displayed percentage is the fraction of **bytes sent**,
not a fabricated Flash-write percentage. Congestion may slow the real upload,
but it cannot make the progress monitor fabricate advancement.

Only **after** the RemoteDisplay HTTP server has acknowledged `Update.end`
with HTTP 202 does the embedded portal request a small
`/api/web/meta` response every five seconds to look for a **changed
`boot_id`**. A new boot ID confirms a restart; an old firmware version with
no `boot_id` yields a clear "not verified" result rather than a false
success. Requests have a short timeout and are capped, and are not made while
Flashing/uploading. Congestion tolerance is 30 seconds idle / 10 minutes
total, with a matching browser timeout.

Security and fallback: the embedded frame runs at the remote IP (separate
origin), the bridge accepts only the expected frame source, remote origin and
random per-session channel, and the frame uses sandbox restrictions.
There is an alternative `noopener` link to the remote interface if framing
is blocked. Flow.io's local and Nextion OTA sessions remain independent.
Do not replace the real byte counters with timers or progress guesses.

Validation: `python scripts/tests/test_remote_ota_network_light.py`,
the browser VM test `scripts/tests/test_remote_ota_browser.js`,
then `pio run -e all` and the real remote OTA/UDP reconnection check.



## One logical Nextion — model-safe TFT upgrade from Flow.io

The Nextion is **either** attached to the Waveshare UART **or** attached
to the RemoteDisplay ESP32 UART. There is only one active Nextion; do not
display separate "local TFT" and "remote TFT" choices.

In local UART mode Flow.io detects the Nextion hardware model directly and
the existing `/fwupdate/nextion` operation stages the SHA-256-verified TFT
before writing it over the Waveshare UART.

In RemoteDisplay mode, the RemoteDisplay reads the **real hardware identity**
from its Nextion UART using the shared `NextionDisplayIdentity` parser.
It reports model, canonical compatibility, touch type, and firmware revision
in an optional `DisplayIdentity` UDP packet (type 6, 83-byte payload)
following an accepted v7 Hello. The old Hello structure and protocol version
remain unchanged for compatibility with existing Nextion 6.0/7.0 displays.
Only one small extra packet is sent on a link welcome or the existing
60-second forced identity refresh; it does not add a per-second network poll.

Flow.io accepts the identity only from the accepted RemoteDisplay peer.
The active-HMI service exposes **only** the UART model of the selected
transport. Manifest checking selects the highest-version TFT with an
**exact** match to `display_compatibility`:

| Physical Nextion | Canonical compatibility | TFT |
|---|---|---|
| 3.5″ | `NX4832K035_011` | `FlowIO_Nextion_NX4832K035_011-7.0.0.tft` |
| 5″ | `NX8048P050_011` | `FlowIO_Nextion_NX8048P050_011-7.0.0.tft` |
| 7″ | `NX8048P070_011` | `FlowIO_Nextion_NX8048P070_011-7.0.0.tft` |

When the peer is offline the update is unavailable. If the physical identity
is unknown while the peer is available, the user may explicitly select a
manifest-backed recovery model. If a verified model becomes available before
programming, it must match. No fallback to the inactive local UART is allowed.

The normal Flow.io Updates page posts the selected metadata to its own
`/api/upgrade/remote-nextion/start` endpoint. The S3 worker commands the
paired RemoteDisplay at `/api/system/nextion-firmware/pull`, and the remote
downloads the TFT directly from the release server in two passes: full size
and SHA-256 preverification, then streamed UART programming and second-pass
digest checking. The browser and S3 do not relay the TFT bytes. The S3 reads
progress from the same remote HTTP response; the browser reads S3 status, not
the remote portal. UART ACKs and the final ready frame determine success, not
a reboot of the ESP32. The common session restores 115200 baud after transfer
at 460800; its fallback command rate is 9600.

See the [current OTA reference, regression gates and physical validation](../docs/integration/nextion-ota.md).
The manual portal's raw upload remains a separate maintenance path.

## Direct RemoteDisplay firmware OTA (0.7.3)

The RemoteDisplay ESP32 has **no external PSRAM**. Firmware upgrades are
written to the inactive OTA partition while downloading from the existing
Flow.io release server; there is no complete firmware copy in ESP32 RAM,
Flow.io PSRAM, the browser, or SPIFFS.

Flow.io reads and structurally validates `manifest.json` from the HTTP host
and directory configured in `flow.io/system/fwupdate` (`update_host` and
`update_path`),
selects `FlowIO_RemoteDisplay_ESP32-<version>.bin` and sends only the
canonical URL, file name, expected length and SHA-256 through the trusted
RemoteDisplay iframe. That iframe calls the RemoteDisplay's native
`POST /api/system/firmware/pull` endpoint on **its own IP**.

The remote firmware validates the request (private IPv4 host, plain HTTP,
canonical artifact path with the expected file name, no redirects, expected length no larger than the
0x180000-byte OTA slot). It then issues a **single HTTP GET** and writes
the incoming bytes to `Update.write()` in blocks **no larger than 256 bytes**.
SHA-256 is calculated incrementally. A premature EOF, timeout, unexpected
HTTP status/length, Flash error or digest mismatch causes `Update.abort()`:
the inactive slot is not activated. `Update.end(false)` is called only
after size and SHA-256 verification.

Progress travels on the **same HTTP response** as newline-separated JSON,
with actual byte counts. The iframe relays that progress to Flow.io using
`postMessage` (no status polling during Flash writes). Upon successful
validation, RemoteDisplay schedules a reboot; only a changed boot ID can
confirm a reboot. The OTA of the connected Nextion uses its separate model-
checked mechanism and is unaffected.

**0.7.2 migration with the existing release server unchanged:** The 0.7.2
RemoteDisplay already accepts firmware bytes at `POST /api/system/firmware`
and its paired iframe advertises `auto_upload_v1`. Its firmware cannot pull
an HTTP URL itself. Flow.io instead offers the exact manifest-matched `.bin`
as a normal browser download link (which does **not** require CORS). The user
selects the downloaded file inside Flow.io; the **PC browser**, not either
ESP32, checks its canonical filename, byte length and SHA-256 against the
manifest. Flow.io then transfers the checked bytes to the existing 0.7.2
iframe bridge (`upload-file`). The RemoteDisplay receives the HTTP POST in
bounded 256-byte pieces and writes its inactive OTA partition. Real upload
byte progress and post-reboot confirmation remain visible in Flow.io.
No changes to the release host, no extra Web server, no S3 proxy and no USB
cable are required. The only manual steps are downloading and selecting the
firmware once. If the iframe bridge is unavailable, the UI refuses the
automatic action and retains the local RemoteDisplay portal as an emergency
recovery method. From 0.7.3 onward, the remote performs an automatic HTTP
download with the new `pull-url` command.

Tests:
- `python3 NextionRemoteDisplay/scripts/tests/test_remote_pull_contract.py`
  (host-side model and source protocol guards)
- `pio run -e NextionRemoteDisplay` (actual firmware compilation)
- `pio run -e all` (Flow.io, Nextion and RemoteDisplay integration build)
- Hardware validation: reconnect, progress, SHA, reboot confirmation,
  interrupted transfer, and recovery from the unchanged active partition.
