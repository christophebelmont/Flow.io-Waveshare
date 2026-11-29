# Shared HMI source of truth

There is ONE implementation of the UDP v7 packet format, CRC, event conversion
and RTC conversion: `HmiUdpProtocol.cpp/.h` in this directory.

| Location | Function |
| --- | --- |
| `shared/hmi/HmiUdpProtocol.cpp/.h` | Real implementation and wire structures |
| `src/Core/Hmi/HmiUdpProtocol.cpp/.h` | ESP32-S3 compile/include adapters only |
| `NextionRemoteDisplay/src/Core/Hmi/HmiUdpProtocol.cpp/.h` | Classic ESP32 compile/include adapters only |
| `shared/hmi/NextionDisplayIdentity.cpp/.h` | Real Nextion model parser (also forwarded by both firmware trees) |
| `shared/hmi/HmiCommandIds.h` | One canonical command ID list |
| `shared/hmi/HmiDriverTypes.h` | One canonical wire-facing HMI type/driver interface header |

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
