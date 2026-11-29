# Nextion 5-inch/7-inch shared 800x480 HMI 7.0.0 — DEV test

**DEV is the test branch.** The same compiled HMI and BOTH independently built model-specific TFTs are published in `nextion/releases/7.0.0/` and exported to local `binary/manifest.json`, like the 3.5-inch model. This does **not** certify either physical panel. Christophe will test the 5-inch later.

The source was extracted from the archived common 6.0.0 HMI unchanged. The project has one editable source/, one 5-inch TFT and one 7-inch TFT under `candidate/` for traceability, and under `releases/7.0.0/` for DEV testing.

All nine preview images under previews/ are actual nxwright headless simulations at 800x480 and were pixel-identical to 6.0.0. The complete set of 10 Nextion .nx program/event files was byte-identical to 6.0.0. TFT checksum, resolution and hardware model checks passed in GitHub Actions.

**A real-device test is still required** for power-on, sleep/wake, touch, gauge changes, UART local and UDP RemoteDisplay. The nxwright P-series gauge pco2 compatibility shim preserves legacy dynamic colour assignments.

## SHA-256

- FlowIO_Nextion_NX8048P050_011-7.0.0.HMI: 0532a1e9002667cfbe82c500a21945e342fb5ef4e284e4df09f73e3f4a1cf1ba
- FlowIO_Nextion_NX8048P050_011-7.0.0.tft: 67c0a3415d113cd282228f3080373a3bacc84106953026a9dd0acd74f0639d60
- FlowIO_Nextion_NX8048P070_011-7.0.0.tft: ad9ca49d2cbb22df53d610d2990542848e60ce1e2e08c088b8248185be15ea75
