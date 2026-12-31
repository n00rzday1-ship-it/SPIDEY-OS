# SPIDEY OS — V2.4.1 · Ride Command

[![Build](https://github.com/n00rzday1-ship-it/SPIDEY-OS/actions/workflows/build.yml/badge.svg)](https://github.com/n00rzday1-ship-it/SPIDEY-OS/actions/workflows/build.yml) · [Latest release](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases/latest) · [All releases](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases)

**Created by Noorzzz / Hiddie.** A cycling computer for the ESP32-2432S028 CYD, ILI9341, 320 × 240 landscape.

**[Read the project write-up](docs/WRITEUP.md)** · **[Flash your CYD over USB](https://n00rzday1-ship-it.github.io/SPIDEY-OS/)** · **[Watch the 1080p demo · 1 min 10 s](https://n00rzday1-ship-it.github.io/SPIDEY-OS/demo.mp4)** · [Get the Android app](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases/latest/download/SPIDEY-OS.apk)

[![Play the SPIDEY OS demo showing the CYD ride computer and Android companion](docs/images/spidey-os.webp)](https://n00rzday1-ship-it.github.io/SPIDEY-OS/demo.mp4)

## Flash your CYD

1. Check for an **ESP32-2432S028 with a 4 MB flash chip and ILI9341 display**. Back up the board and export any saved data. The installer can identify the chip and memory size. You need to confirm the LCD model.
2. Connect the board with a USB data cable. Close any serial monitor, then open the **[SPIDEY OS web flasher](https://n00rzday1-ship-it.github.io/SPIDEY-OS/)** in desktop Chrome or Edge.
3. Choose **Update firmware** for a compatible SPIDEY OS V2 board. Choose **Full install** for a fresh board or recovery. Full install replaces the bootloader, partition table, boot_app0 and firmware. Leave **Replace LittleFS data** unchecked unless you want to overwrite that storage.
4. Open **Flash files** to see the addresses and checksums. Select **Connect device**, choose the CYD serial port and select **Review and flash**. Confirm the board and files, then select **Flash firmware**. Keep USB connected until verification finishes.
5. Press RESET if the CYD does not restart. Follow [Phone connection and GPS](#phone-connection-and-gps) to start tracking.

The website checks for a new release each time you open it. **Bundled copy** means the live check failed. Check the build number before flashing. For an exact release without a network connection, save [SPIDEY-Flash.html](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases/latest/download/SPIDEY-Flash.html) from GitHub and open it locally in desktop Chrome or Edge. [Installer source and verification](flasher/README.md)

## V2.4.1 ride update

- The speedometer uses Android measurement timestamps to estimate speed when Wi-Fi delivery is uneven. A gap of five seconds or more starts a new baseline. The gap adds no distance or estimated speed.
- The companion clears old speed and satellite readings when disconnected. A missing phone-only speed shows a dash until the phone supplies speed or the app can estimate it.
- The USB flasher and video now use GitHub Pages. [Read how the system works and how to test it on a bike](docs/WRITEUP.md).

## Device features

- **Live GNSS sky view:** real phone satellite observations, constellation and receiver ID, azimuth/elevation, C/N0, carrier frequency, used-in-fix status, and downloadable JSON. Available on the CYD and companion. No internet required.
- Removed the optional V2.3 lab feature; restored a focused cycling and diagnostics interface.
- GPS/phone disconnect, invalid data and outdated satellite snapshots now clear live indicators; GPS updates take priority over rate-limited sky uploads.
- Builds automatically publish verified firmware and Android APK together to GitHub Releases and a linked GitHub Packages OCI bundle.

- Full-size TFT framebuffer clears on every render, with a lower display SPI clock and separate link/GPS indicators.
- Animated startup, four themes, speedometer, trip statistics, stopwatch, countdown, lap timing and route trace.
- The complete responsive phone UI is embedded inside firmware; the LittleFS upload is no longer required for the companion.
- User-started Android location foreground service keeps sending new fixes over ESP32 Wi-Fi even when the screen locks or the companion is minimized. The notification provides a Stop GPS action.
- GPS diagnostics show fix age, accepted/rejected fixes, speed uncertainty, source, and actual satellites used when available. Monotonic sample age and duplicate rejection prevent old data being treated as new. GNSS-reported speed is preferred; uncertain estimates are shown as unavailable rather than fabricated zeroes.
- Phone Wi-Fi association, app heartbeat, GPS fix quality and validated phone internet are displayed separately.
- Continuous passive Wi-Fi and BLE sweeps with explicit start/stop, independent cached result lists, tap-to-inspect details, advertised security review, channel observation chart, and filtered lists.
- Detailed bounded signal survey JSON with individual public advertisement observations and aggregate sweep metrics.
- GPX export for recent route points and optional microSD CSV logs. No real GPS or radio measurements are fabricated.

## Downloads and manual installation

The [latest GitHub release](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases/latest) includes the following files.

| Download | Use |
|---|---|
| [SPIDEY-Flash.html](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases/latest/download/SPIDEY-Flash.html) | Offline USB installer with all five images |
| [SPIDEY-OS.apk](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases/latest/download/SPIDEY-OS.apk) | Android companion |
| [firmware.bin](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases/latest/download/firmware.bin) | Upgrade a compatible V2 installation |
| [SPIDEY-OS-cyd_ili9341.zip](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases/latest/download/SPIDEY-OS-cyd_ili9341.zip) | Full ILI9341 flash package |
| [SHA256SUMS.txt](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases/latest/download/SHA256SUMS.txt) | Verify downloads |

The release includes separate bootloader, partition, boot_app0, firmware and optional LittleFS binaries, flash instructions, and a machine-readable manifest. GitHub Actions remains the source of per-build artifacts. Every successful main-branch build creates a versioned release (for example, `v2.4-build.42`), after both jobs pass. The latest-release links stay stable.

GitHub Packages also receives an OCI artifact bundle at `ghcr.io/n00rzday1-ship-it/spidey-os:latest` with the same files under `/spidey/`. This is a download container, not a runnable application. GitHub may create a new package with private visibility; the repository owner can change visibility to public in Package settings and confirm the repository link. The release assets are the recommended downloads.

Back up your original firmware and storage. Confirm the board is the ILI9341 CYD with 4 MB flash. For a compatible V2 installation, write the application image alone at **0x10000**. No LittleFS upload is necessary. For a fresh install, use the full package and the offsets below; writing LittleFS replaces that partition. The microSD card is not erased by an application flash.

| Image | Offset |
|---|---|
| bootloader.bin | 0x1000 |
| partitions.bin | 0x8000 |
| boot_app0.bin | 0xE000 |
| firmware.bin | 0x10000 |
| littlefs.bin (optional) | 0x1E0000 |

Build from source:

```sh
python -m pip install platformio
python -m platformio run -e cyd_ili9341
python -m platformio run -e cyd_ili9341 -t upload
```

The Android app supports Android 8.0 or later. CI APKs are debug-signed with the runner key; if Android refuses an update due to a different signing certificate, uninstall the older SPIDEY app first (export files you want to keep), then install the new APK. The Android project requires JDK 17, Gradle 8.9 and Android SDK 35. Build with `gradle -p android :app:assembleDebug`. The APK uses the same embedded companion front end.

## Phone connection and GPS

1. Join **SPIDEY_BikeOS** Wi-Fi (default password `spideybike01`; change in `include/config.h` before sharing the network). If Android warns it has no internet, choose **stay connected**.
2. Open `http://192.168.4.1/` for the complete browser panel. Use matching firmware and app versions. Some early firmware versions may display a LittleFS message.
3. To send GPS to the ESP32, install and open the **SPIDEY OS Android companion**, tap **Start GPS**, grant precise location permission, and wait outdoors for a fresh fix. Grant notification permission if prompted. A user-started location foreground service continues when the screen is off; Android vendor battery restrictions can still interrupt it. Merely turning location and Wi-Fi on does **not** forward coordinates to the ESP32, and most browsers prohibit GPS on regular HTTP pages.
4. The device shows link status separately from GPS. A Wi-Fi connection with no heartbeat means open the companion. GPS accuracy up to 100 m is shown as a position; speed and trip calculation require 35 m or better. A position fix expires after 12 seconds and speed becomes unavailable after 5 seconds; source samples older than 8 seconds are rejected. Speed accuracy and filtering are best-effort, not calibrated bike sensor measurements. Phone internet is detected by Android's validated network status, not by an assumption that the local Wi-Fi has internet.
5. Stop GPS when done. Use Stop GPS in the app or the persistent notification. The service continues while the file picker or external map is open; Android can still stop it after force-stop, permission revocation or vendor power restrictions.

The recorded route trace works without internet and no street-map tile downloads are needed. It is not a full navigation map. OpenStreetMap opens externally only when tapped and shares the selected coordinates with that website; it requires internet. GPX exports up to 180 recent points; a mounted microSD can retain a longer CSV log. Do not rely on this experimental speedometer for safety-critical decisions.

The optional `tools/termux_gps_bridge.py` remains available as a foreground GPS sender for users of Termux and Termux:API.

## Screen gallery

[![SPIDEY OS V2.4 on the CYD with the six touchscreen controls](docs/images/cyd.webp)](docs/images/cyd.webp)

| Ride dashboard | Live satellite sky view |
|:---:|:---:|
| [<img src="docs/images/dashboard.webp" alt="Android dashboard with the speed gauge waiting for a connection" width="320">](docs/images/dashboard.webp) | [<img src="docs/images/satellites.webp" alt="GNSS sky plot with tracked satellites and signals used in the fix" width="320">](docs/images/satellites.webp) |

## Live satellite sky view

1. Connect the Android companion to the ESP32 and tap **Start GPS** (precise location required).
2. Open **SKY VIEW** on the TFT or **Satellites** in the phone app. Outdoors with clear sky, the receiver reports GPS, Galileo, GLONASS, BeiDou, QZSS, NavIC and SBAS where supported.
3. Green markers indicate satellites used in the latest fix. The sky plot uses measured true-north azimuth and elevation (horizon at the edge, zenith in the center); tap a marker or row for details. The TFT list supports paging.
4. On the phone, **Save satellite JSON** exports the current snapshot. Duplicate multi-band observations of a single constellation/SVID are merged, preferring used-in-fix and stronger reported signals. Up to 64 unique satellite rows are displayed; total/used counts reflect all validated distinct IDs from the receiver.
5. Satellite snapshots are refreshed about every three seconds when measurements are available, and expire after ten seconds. A phone without GNSS support or a stopped location service shows no live data. Browser geolocation, demo and the bare ESP32 cannot measure satellite status.

A receiver identifier such as GPS G12 is not a guaranteed spacecraft catalog name or orbital track. This is a measured navigation-satellite sky view, not an ISS/Starlink or all-object satellite tracker. Carrier frequency is shown only if Android reports it; position accuracy is the phone's estimate, not a calibrated guarantee.

## Signal survey

On the TFT, open **RF / BLE**, select **WI-FI** or **BLE**, and tap **START** for repeating passive scans. Tap **STOP** to cancel the sweep and retain both result lists. Switch the tab to inspect either cached list. Tap a result to see name, RSSI, Wi-Fi channel and advertised security mode, or BLE connectability, service count, appearance and advertised TX power (when present). BLE encryption and pairing state are not inferable from adverts. The phone companion also offers name/security filtering and a Wi-Fi channel-observation chart. Counts are not actual channel airtime utilization.

Tap **SURVEY** on the TFT or **Start survey** in the companion to alternate passive Wi-Fi and BLE sweeps in authorized environments. Stop, then **Save JSON** on the phone. New surveys replace the prior RAM data after confirmation. The export includes per-sweep metrics and individual observed names, RSSI, advertised channel/security or BLE fields. It does not include MAC addresses, packet payloads, credentials, location association or cross-session device identifiers. Bounded storage stops automatically at 120 sweeps or 240 observation records, retaining the strongest 18 per sweep; dropped/omitted counts are reported where available. BLE observations are limited by library capacity; repeated rows are observations, not unique devices. Export before rebooting.

Only inspect authorized environments and protect exported names. The ESP32 supports 2.4 GHz Wi-Fi and BLE discovery, not arbitrary RF analysis, drone identification, 5 GHz, or other radio protocols. The radar angles are illustrative, not bearings. This is a passive assessment toolkit, not an attack firmware.

## API

| Method | Path | Function |
|---|---|---|
| POST | /api/gps | JSON lat, lon, accuracy (m), speed (m/s or -1), speed_accuracy, age_ms, fix_elapsed_ms, session, altitude; legacy senders accepted |
| POST | /api/phone | Heartbeat JSON gps_on, optional internet, provider_state, satellites |
| GET | /api/status | Link, fix quality, display, telemetry, survey, settings |
| GET | /api/gnss | Current phone GNSS snapshot, live/age, unique counts and compact satellite rows |
| POST | /api/gnss | Native GPS service: session, monotonic stamp, age_ms, total, used and bounded rows [constellation,SVID,azimuth,elevation,C/N0,used,carrier MHz] |
| GET | /api/route | Recent route points |
| POST | /api/scan?kind=wifi or ble | Start repeating passive sweeps |
| GET | /api/scan | Scan state, cached Wi-Fi/BLE observations and channel totals |
| GET | /api/survey | Detailed JSON survey snapshots and observation records |
| POST | /api/control | reset_trip, timer_toggle, timer_reset, timer_mode, timer_duration, lap, theme, units, motion, scan_start, scan_stop, survey_start, survey_stop, reboot |
| GET | /api/tracks.csv | Optional SD route log |

Only allow trusted devices on the AP; its local HTTP API is not authenticated beyond Wi-Fi access. No telemetry is uploaded to a cloud service.

## Test and preview

Open `data/index.html` without the device to explore the explicitly labeled demo. See [hardware notes](docs/HARDWARE.md) for physical checks. Hardware display, touch calibration, GPS, BLE/Wi-Fi coexistence, SD wiring and real Android behavior require on-device testing. The user-started foreground service is not an always-on tracker; offline street tiles are not provided.

```sh
g++ -std=c++11 tests/test_ride.cpp -o /tmp/spidey-test && /tmp/spidey-test
python -m pip install playwright
python -m playwright install chromium
python tests/browser_smoke.py
```

Project license: GPL-3.0-or-later (see LICENSE).
