# Shared HMI source of truth

There is ONE implementation of the UDP v7 packet format, CRC, event conversion
and RTC conversion: `HmiUdpProtocol.cpp/.h` in this directory.

| Location | Function |
| --- | --- |
| `shared/hmi/HmiUdpProtocol.cpp/.h` | Real packet builder, CRC and public API (`.h` includes wire types) |
| `shared/hmi/HmiWireTypes.h` | Canonical UDP v7 packed payloads, flags and message IDs; fixed ABI checks |
| `src/Core/Hmi/HmiUdpProtocol.cpp/.h` | ESP32-S3 compile/include adapters only |
| `NextionRemoteDisplay/src/Core/Hmi/HmiUdpProtocol.cpp/.h` | Classic ESP32 compile/include adapters only |
| `shared/hmi/NextionDisplayIdentity.cpp/.h` | Real Nextion model parser (also forwarded by both firmware trees) |
| `shared/hmi/HmiCommandIds.h` | One canonical command ID list |
| `shared/hmi/HmiEventTypes.h` | Canonical HMI touch events, home states, alarms, field enums |
| `shared/hmi/NextionPagePolicy.h` | Model-specific native page mapping, Functions page and connection indicator policy |
| `shared/hmi/NextionHomeSkin.h` | Shared Origin/Anim navigation state machine, probes, synchronization and native/legacy policy |
| `shared/hmi/HmiDriverTypes.h` | Canonical abstract driver interface, includes event types |
| `shared/hmi/HmiViews/ConfigMenuView.h` | Shared configuration view models templated for 64/28-byte keys |

The two firmware builds intentionally compile the same common implementation
through *separate tiny source adapters*, to keep the independent PlatformIO
`PROJECT_SRC_DIR` roots and their target-specific header search paths.

The controller-side UDP **server** and remote-display UDP **client** are
different modules and must both exist. Other board-specific interfaces such
as `IHmi.h` and `ConfigMenuModel.h` are NOT identical and are therefore
not deduplicated.

When modifying common protocol structs, events, command IDs, or display model
parsing, modify only `shared/hmi/`; run
`python scripts/tests/test_shared_hmi_contract.py` and compile **both**
ESP32/ESP32-S3 environments.

## Per-target HMI view capacities (preserved)

`ConfigMenuViewTemplate<KeyCapacity>` defines a common configuration view
layout. The controller's `ConfigMenuModel.h` aliases it with
`KeyCapacity = 64`, while the classic ESP32 RemoteDisplay aliases it with
`KeyCapacity = 28`. Existing pagination remains six visible rows on both
boards; their `MaxRows`, navigation algorithms, and `IHmi.h` callbacks
remain target-specific. The UDP representation always serializes
`HmiUdpConfigViewSnapshotPayload` from `HmiWireTypes.h`, **not** a
`ConfigMenuViewTemplate` object, so neither key capacity can change the
wire format. Static assertions protect a 13-byte header, 52-byte UDP row,
and 345-byte UDP snapshot, plus a six-row fixed wire contract.

Both build environments keep their forwarding headers for auto-compilation
and legacy include compatibility.

## Native Nextion page reports

On the canonical 3.5-inch V7 HMI, native `sendme` reports physical page 5
for ConfigStore and 7 for alarms; the custom UART PAGE events use logical
10 and 11 respectively. Both drivers normalize the native reports through
`NextionPagePolicy.h` before updating the page state. Keyboard and globals
reports must not be mistaken for Home, ConfigStore or alarms. The host
regression test verifies the canonical HMI page order and exercises actual
UART frames on both drivers, including repeated reports while ConfigStore
is active. Legacy layouts retain their existing behavior.


## Shared UART implementation and TFT sessions

Both target adapters include `NextionDriverUart.inc`, which owns the component
names, version checks, UART RX reset, skin publication, page/identity invalidation
and ConfigStore visibility cache. Page transition, edit, external visibility
changes and presentation changes invalidate the cache. Touch permission commands
are always emitted, independently of cached visibility. Per-target layout
policies (wide rows, legacy arrow painting and boot timing) remain explicit.

`NextionTftUpload::Session` owns the handshake, exact image length, 4096-byte
ACK protocol, terminal ACK/ready frame and typed UART error diagnostics. The
Flow.io adapter stages and verifies the complete TFT in PSRAM; RemoteDisplay
retains the two-pass HTTP verification and ACK-before-next-read streaming path.
Both use the same baud discovery and wake command helpers. The local adapter
retains its suspended-UART echo and sleep/dim preflight; RemoteDisplay retains
its mutex, verified physical identity cache and paired-source restrictions.
`shared/core/OtaSha256*.h` owns digest parsing/comparison and the incremental
mbedTLS SHA-256 context; target-specific acquisition and progress stay separate.

Run the targeted workflow for C++ UART simulations, failure matrix, UDP/HMI
regressions, and both PlatformIO builds. No HMI/TFT rebuild is needed for
C++-only changes.
