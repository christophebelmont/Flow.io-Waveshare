# Nextion 5-inch/7-inch shared 800x480 HMI 7.0.0 candidate

**Not an OTA release. Do not copy to binary/ or the update manifest until both physical screen models are validated.**

The source was extracted from the archived common 6.0.0 HMI unchanged. The project has one editable source/, one 5-inch TFT and one 7-inch TFT under candidate/.

All nine preview images under previews/ are actual nxwright headless simulations at 800x480 and were pixel-identical to 6.0.0. The complete set of 10 Nextion .nx program/event files was byte-identical to 6.0.0. TFT checksum, resolution and hardware model checks passed in GitHub Actions.

**A real-device test is still required** for power-on, sleep/wake, touch, gauge changes, UART local and UDP RemoteDisplay. The nxwright P-series gauge pco2 compatibility shim preserves legacy dynamic colour assignments.

## SHA-256

- FlowIO_Nextion_NX8048P050_011-7.0.0.HMI: 8bddd2e68e4133304596b78458153ba66140b5a0e44878e33f0f0312d97a1136
- FlowIO_Nextion_NX8048P050_011-7.0.0.tft: 3ac40c9a6e22e8ce80372b7a3fea83263944ba4c0d68256f7655fc653ae9bc4e
- FlowIO_Nextion_NX8048P070_011-7.0.0.tft: 1e67216517cb77fd33e2fb0fd6b8da7f7ff6d78a1c97c4d7157b0f5f1d458049
