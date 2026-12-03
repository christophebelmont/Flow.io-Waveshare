# Nextion 3.5 shared Settings/Alarms background — preview only

The 480x320 Settings and Alarms backgrounds are exactly identical
in their first 268 rows. This variant reuses one full background
and keeps the distinctive final 52 pixels as a small footer image.

- Original official TFT: 4,160,064 bytes
- Pixel-exact compact-atlas stage: 3,766,920 bytes (ACTIVE elsewhere)
- This shared-background experiment: **3,506,136 bytes**

Successful nxwright check/build/compile/read/extract and 8-page
headless screenshot simulation:
https://github.com/stephdust/Flow.io-Waveshare/actions/runs/47117478001

Seven page screenshots are exactly identical. **Alarms differs at
919 pixels inside x217..263, y285..308**, around the numeric
footer counters, because NX4832K035 cannot use the 7-inch model's
native transparent-text attribute (sta=3).

Do NOT publish this candidate in OTA or set an ACTIVE.json marker
until the physical Alarms page and runtime counter repaint/touches
are explicitly validated. In the meantime the preceding 3,766,920
byte compact-atlas candidate remains the active feature TFT.

Original official HMI/TFT in nextion/releases/7.0.0 are unchanged.
