# SPIDEY OS — v2 · Ride Command

SPIDEY OS is Noorzzz's cycling computer for the ESP32-2432S028 CYD (320 × 240 landscape). The V2 redesign keeps the original GPS HTTP API and brings the physical TFT and phone companion into one visual system.

## What's new

- Custom animated boot emblem and subsystem progress; actual SD/Wi-Fi readiness is reported.
- Touch-friendly dashboard, radial speedometer, maximum/average speed and distance.
- Stopwatch, pause/resume, lap splits and 1–99 minute countdown.
- GPS route trace with recent points, live/stale indicators, GPX export, and persistent SD CSV log.
- Real asynchronous passive Wi-Fi and BLE scans, sorted by RSSI, with paginated TFT results.
- Crimson, Glacier, Volt and Violet themes, metric/imperial units, reduced motion and persistent TFT preferences.
- Matching responsive browser companion served from LittleFS. It also runs as a standalone, clearly labeled demo or phone-only GPS tracker.
- Reboot confirmation, validated GPS input, stale-fix detection, and reduced TFT flicker with an optional 8-bit framebuffer.

## Try the interface without hardware

Open `data/index.html` in a modern browser. The file opens with **Demo preview** and sample GPS/radio data so you can explore every UI screen. Select **Phone GPS only** for actual browser GPS tracking (secure origin/permission required). Demo values are never transmitted to a device.

## Build and flash

Target: **ILI9341 ESP32-2432S028** with 4 MB flash, using the existing partition layout. Confirm your PCB and LCD controller before flashing. Back up any existing firmware and storage first.

```sh
python -m pip install platformio
python -m platformio run -e cyd_ili9341
python -m platformio run -e cyd_ili9341 -t upload
python -m platformio run -e cyd_ili9341 -t uploadfs
```

`uploadfs` writes the LittleFS companion and replaces that partition's contents. It does not write the microSD card. The GitHub Actions build packages firmware and LittleFS only after successful builds. When flashing individual binaries, use:

| Image | Offset |
|---|---|
| bootloader.bin | 0x1000 |
| partitions.bin | 0x8000 |
| boot_app0.bin | 0xE000 |
| firmware.bin | 0x10000 |
| littlefs.bin | 0x1E0000 |

## Real GPS and device connection

1. Flash the firmware **and** LittleFS companion. Connect your phone to `SPIDEY_BikeOS` (default password in `include/config.h`; change it before sharing).
2. Open `http://192.168.4.1/` on the phone. The companion displays real device state, and can control the timer, reset ride, scan and set the TFT theme.
3. Tap **Start GPS** only if browser geolocation is allowed on your origin. Most modern browsers block geolocation over ordinary HTTP, including many ESP32 AP pages. The ESP32 does not have a GNSS chip.
4. For Android, the included optional foreground bridge in `tools/termux_gps_bridge.py` sends actual Android location to the ESP32 HTTP API without relying on browser geolocation. Install Termux and its matching Termux:API companion from their official distribution, grant location permission, then in Termux run `pkg install python termux-api` and `python termux_gps_bridge.py` after copying the script. Keep Termux active and use Ctrl+C to stop. Android background tracking, battery restrictions and specific device permissions require separate testing. No native APK is bundled.

The local route trace is not a street map and does not need internet. The companion's **Open street map** button opens the current position on OpenStreetMap when internet is available. GPX exports the latest 180 route points; the SD CSV is the longer persistent log. Only grant access to trusted users on the local AP: the HTTP API is not authenticated beyond Wi-Fi access. GPS readings are estimates; do not use this as a safety-critical speed measurement or navigate by watching the screen while cycling.

### API

All paths are same-origin on the ESP32. Existing GPS and status endpoints remain compatible.

| Method | Path | Function |
|---|---|---|
| POST | /api/gps | JSON: lat, lon, accuracy (m), speed (m/s or -1), altitude, timestamp |
| GET | /api/status | Device, GPS, distance, timing and health metadata |
| GET | /api/route | Recent route points |
| POST | /api/scan?kind=wifi or ble | Begin one async scan |
| GET | /api/scan | Scan state and strongest results |
| POST | /api/control | JSON action: reset_trip, timer_toggle, timer_reset, timer_mode, timer_duration, lap, theme, units, motion, reboot |
| GET | /api/tracks.csv | Download existing SD route log |

Bad GPS payloads or accuracy worse than 35 m return HTTP 422. GPS speed expires after 3.5 seconds. On-device scan results are actual Wi-Fi/BLE observations, not generated demos. Radar display angles are illustrative and are not physical bearings.

## Verification and limits

See [hardware notes](docs/HARDWARE.md). There is no hardware here for checking touch calibration, SD wiring, actual display quality or radio performance. Standalone browser tests use simulated or mocked API values. Offline street-map tiles, BLE GPS forwarding, accurate satellite counts and native Android background GPS are not implemented.

Tests:
```sh
g++ -std=c++11 tests/test_ride.cpp -o /tmp/spidey-test && /tmp/spidey-test
python -m pip install playwright
python -m playwright install chromium
python tests/browser_smoke.py
```

GPL-3.0-or-later · Developed by Noorzzz / N00Rzz.
