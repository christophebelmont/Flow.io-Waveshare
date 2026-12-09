# Shared HMI source of truth

There is ONE implementation of the UDP v7 packet format, CRC, event conversion
and RTC conversion: `HmiUdpProtocol.cpp/.h` in this directory.

| Location | Function |
| --- | --- |
| `shared/hmi/HmiUdpProtocol.cpp/.h` | Real packet builder, CRC and public API (`.h` includes wire types) |
| `shared/hmi/HmiUdpTransport.h` | Common reliable slot, ACK, sequence arithmetic, bounded receive, datagram send, queues, peer filtering and lease helpers |
| `shared/hmi/HmiUdpTiming.h` | Common discovery, heartbeat, lease and retransmission timing |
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

The [current TFT OTA guide and hardware validation](../../docs/integration/nextion-ota.md)
records the 8/8 physical updates on 3.5″ and 7″, with 5″ not physically tested.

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
Both use the same baud discovery and wake command helpers. The common TFT
session fixes transfer speed at 460800 baud for both targets; normal HMI
communication remains configured at 115200 baud. Recovery at 9600 baud is
for the initial command only, never for TFT data. No board-specific upload
rate can override the common session. The local adapter
retains its suspended-UART echo and sleep/dim preflight; RemoteDisplay retains
its mutex, verified physical identity cache and paired-source restrictions.
`shared/core/OtaSha256*.h` owns digest parsing/comparison and the incremental
mbedTLS SHA-256 context; target-specific acquisition and progress stay separate.

Run the targeted workflow for C++ UART simulations, failure matrix, UDP/HMI
regressions, and both PlatformIO builds. No HMI/TFT rebuild is needed for
C++-only changes.


## UDP v7 transport and session policy

Both endpoints use `HmiUdpTransport.h` with their existing packet storage:
Flow.io keeps its packet buffers in PSRAM; RemoteDisplay uses internal RAM.
The packed protocol, CRC, message identifiers, payload sizes and UDP port
are unchanged. The receiver validates message direction and exact length
before updating the lease or acknowledging a message. Unpaired server/client
discovery starts with Hello/Welcome respectively; once paired, non-peer
addresses cannot update the session or acknowledge transactions. Re-pairing
from a new address is possible after the existing 4-second lease expires.
This is peer filtering, not cryptographic authentication.

The reliable slot retains identical bytes and sequence across retries:
150, 300, 600, 1200 and capped 2000 ms; there is no finite retry limit.
ACK matching, sequence wrap, queue operations and lease timing use shared
primitives. The server retains event deduplication on transient link loss
and clears display-bound pending data before a fresh snapshot. The client
retains a pending user event across link loss, but not stale RTC responses.
The model identity ACK remains an independent channel. Coalescing and
the moment at which application-specific ACKs are emitted remain the
responsibility of their respective endpoints. RX budgets are 4 datagrams
per server tick and 8 per client tick (no extra parse beyond the budget).

Targeted native regressions: `test/host/hmi_udp_transport.cpp` exercises
sequence wrap, direction/length checks, retry saturation, peer filtering,
ring wrap, short writes and receive bursts; the Python integration tests
also execute production server adapter functions against fake UDP/PSRAM.
