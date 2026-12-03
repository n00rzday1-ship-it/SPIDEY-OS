# SPIDEY OS — CYD bicycle computer

SPIDEY OS is an ESP32-2432S028 bicycle-computer firmware project by Noorzzz. Target display is a 2.8-inch CYD in landscape. Phone GPS supplies location and speed; the CYD itself has no GNSS receiver.

## Included
- PlatformIO environments for ILI9341 and ST7789 display variants.
- TFT_eSPI interface with boot splash, menu, speedometer, stopwatch, GPS route screen, scanner screen and About screen.
- XPT2046 touch input (generic raw calibration values must be tuned to the actual panel).
- Wi-Fi SoftAP SPIDEY_BikeOS at 192.168.4.1, HTTP GPS ingest and status API.
- Browser phone companion at / using navigator.geolocation while the page is open.
- Wi-Fi scan trigger and BLE stack initialization.
- SVG boot crest and hardware pin reference.

## Build
Install PlatformIO Core or VS Code + PlatformIO:

    pio run -e cyd_ili9341
    pio run -e cyd_st7789
    pio run -e cyd_ili9341 -t upload

The ILI9341 environment is the first test target. Do not select ST7789 unless your LCD controller is confirmed. Flash through the CH340 serial USB port using a data cable. Serial monitor: 115200 baud.

## Phone pairing
1. Connect phone to SPIDEY_BikeOS (default password spideybike01; change in include/config.h).
2. Open http://192.168.4.1/.
3. Grant location permission and press START PHONE GPS. The browser must remain active; Android may suspend browser geolocation in the background.
4. Send JSON to POST /api/gps: lat, lon, speed (m/s; use -1 if unavailable), accuracy (m), optional altitude, timestamp.
5. Read telemetry from GET /api/status.

## Engineering status
This is the initial integrated firmware commit, not a certified or hardware-verified release. It provides the working baseline for display, touch input, phone GPS HTTP transport, basic trip calculations, stopwatch, and Wi-Fi discovery trigger. Full BLE GATT GPS transport, SD tile decoding/offline map rendering, native Android background companion, persistent trip recovery, and exact panel calibration still require implementation and hardware validation. The BLE stack is initialized but not yet a functional GPS service. Do not rely on this device as a safety-critical speedometer until verified against a calibrated wheel sensor and bench/road tests.

## Hardware notes
See docs/HARDWARE.md. Common CYD pins: TFT GPIO 12/13/14/15/2/21, XPT2046 GPIO 25/32/39/33/36, and SD CS GPIO5. Clone revisions can differ. Confirm pinout before external wiring. The protocol does not provide a real satellite count, so do not infer one from GPS accuracy.

SPIDEY OS · V.01 · DEVELOPED BY Noorzzz · © 2026 Noorzzz · SPIDEY PROJECT

## License
GPL-3.0-or-later. Third-party dependencies retain their own licenses.
