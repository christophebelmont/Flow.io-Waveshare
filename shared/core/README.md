# Shared Core (proposal 1)

These files are exact former duplicates in the ESP32-S3 and classic ESP32
firmware trees. Their original `Core/...` paths are retained as tiny
target-specific include or compile adapters.

- Helpers: ConfigBranchRef, DataModel, ModulePassive, Runtime,
  ServiceBinding, SnprintfCheck, Types/IpV4.
- Identical service contracts: IEventBus, II2cBus, ILocale, INTP,
  INetworkAccess, ITime, ITimeScheduler, IWebInterface.
- Identical implementations: ServiceRegistry, LogSinkRegistry, SystemStats.

Each build compiles the canonical implementation once through a local
`.cpp` adapter. `shared/core/` itself is not a PlatformIO source root.
Target-specific ServiceId, ConfigStore, EventBus, IConfig, IHmi,
ConfigMenuModel, UART/board definitions and OTA acquisition/orchestration
remain **separate**. Nextion runtime and TFT transfer primitives are now
[shared under HMI](../hmi/README.md). `OtaSha256.h` centralizes digest
parsing/comparison and `OtaSha256Context.h` the incremental mbedTLS context;
see [TFT OTA](../../docs/integration/nextion-ota.md).

Test: `python scripts/tests/test_shared_core_contract.py`.

## Lot 1 — RuntimeUI, buffers, JSON

- `RuntimeUi.cpp` is compiled once per target through the unchanged
  `src/Core/` forwarding adapters. Float64 remains exclusively enabled on
  Waveshare; the classic ESP32 retains its original wire-type contract.
- `BufferUsageTracker.cpp` is likewise canonical. The MQTT buffer entries
  exist only in the S3 profile to preserve the indexed `TrackedBufferId` ABI.
- `JsonStringWriter.h` supplies allocation-free, ArduinoJson-compatible string
  escaping to BOTH `Core/ConfigStore.cpp` implementations. The NVS metadata
  storage implementations remain target-specific.

Run `python scripts/tests/test_shared_lot1_contract.py` and compile both
firmware targets after changing these files.
