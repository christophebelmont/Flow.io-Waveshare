# Nextion RemoteDisplay (ESP32)

Source imported from [stephdust/Flow.io-RemoteDisplay](https://github.com/stephdust/Flow.io-RemoteDisplay), main branch, on 2026-11-29. The original source tree and ESP32-only partition map are preserved under this folder; the old HMI/TFT binaries are deliberately not imported because the repository's `nextion/` is the authoritative display source.

## Build and flash

From repository root:

```bash
pio run -e NextionRemoteDisplay
pio run -e NextionRemoteDisplay -t upload
pio device monitor -b 115200
```

This environment uses ESP32 DevKit V1, Arduino/pioarduino 55.03.38, without PSRAM. Firmware and its SHA-256 manifest are exported to `NextionRemoteDisplay/binary/` without affecting the Waveshare `binary/`, release manifests or OTA paths.

The default `pio run` behavior and `pio run -e nextion` are unchanged. `NextionRemoteDisplay/src` and `NextionRemoteDisplay/include` are isolated from the main S3 sources.

## Compatibility and status

The remote ESP32 uses UART for its Nextion screen and UDP port 42110 for Flow.io communications. The imported firmware reports remote version 0.7.2 and still carries its historical Nextion version 6.0.0 setting; support for the latest Nextion HMI must be checked on real hardware. Do not remove the original repository until ESP32 build, Wi-Fi onboarding, UDP pairing, touch navigation and OTA have passed.

Original remote repository history remains available at the URL above; this folder is a source snapshot, not a Git subtree preserving the commit ancestry.
