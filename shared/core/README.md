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
ConfigMenuModel, UART/board definitions, OTA and all Nextion 6/7 runtime
behavior remain **separate**.

Test: `python scripts/tests/test_shared_core_contract.py`.
