# Shared WiFi reconnect policy

`WifiRetryPolicy.h` is used by both
`src/Modules/Network/WifiModule/WifiModule.cpp` (ESP32-S3) and
`NextionRemoteDisplay/src/Modules/Network/WifiModule/WifiModule.cpp` (ESP32).

Common rules: 1.5 s backoff after a successful `WiFi.begin()`, 8 s after
`WL_CONNECT_FAILED`, timeout comparisons using unsigned 32-bit millisecond
deltas, and startup deadline handling across `millis()` wraparound.

The two targets already shared the state-machine approach: no overlapping
`WiFi.reconnect()` calls while an attempt is pending, error wait and retry,
preservation of the provisioning AP. The S3 schedules its loop via
`delayNextCycle`, whereas RemoteDisplay uses `vTaskDelay`; **keep these
executors separate**.

The actual STA state machine, AP provisioning and hardware networking remain
in each target. See `scripts/tests/test_shared_lot1_contract.py`.
