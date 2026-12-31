# SPIDEY OS · Building a cycling computer with an ESP32 and an Android phone

**V2.4.1 · Created by Noorzzz / Hiddie**

[Watch the 70-second demo](https://n00rzday1-ship-it.github.io/SPIDEY-OS/demo.mp4) · [Open the USB flasher](https://n00rzday1-ship-it.github.io/SPIDEY-OS/) · [Download the release](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases/latest)

A rider can join the bike computer’s Wi-Fi, switch on location and still see a blank speedometer. That was the central problem behind SPIDEY OS. The display board has no built-in GNSS receiver. Joining its Wi-Fi gives the phone a way to send data, but Android still needs permission and a running app to share each location fix.

SPIDEY OS puts the ride controls on a 320 × 240 touchscreen and uses the phone as the location sensor. Once installed, the two devices can record a ride without mobile data.

![SPIDEY OS on the CYD touchscreen, showing six ride controls](images/cyd.webp)

## From phone to handlebars

| Component | What it does |
| --- | --- |
| Android companion | Starts location sharing when the rider taps **Start GPS**. A foreground service requests location updates and listens for satellite measurements. The rider can stop sharing from the app or its notification. |
| Local Wi-Fi | The ESP32 creates the **SPIDEY_BikeOS** network. The app sends measurements to the board at `192.168.4.1` and reports the phone’s internet status separately. |
| ESP32 firmware | Checks the age and accuracy of each fix, calculates speed and distance, keeps a recent route and draws the dashboard. A microSD card can retain a longer CSV record. |
| Phone interface | The Android app and the ESP32 both use [the same interface](../data/index.html). The firmware embeds a compressed copy so a separate filesystem upload is optional. |
| USB installer | Runs in desktop Chrome or Edge. It reads the published release, checks the selected images and asks for confirmation before writing to the CYD. |

## Why speed can show a dash

A zero is a measurement. A dash means the system cannot give a reliable speed. The distinction matters when riding slowly, passing under cover or reconnecting a phone.

The [ride calculation](../include/ride.h) prefers speed reported by the phone. It checks the reported uncertainty when Android provides it. With no usable speed, it can estimate movement from two positions if the separation is large enough compared with the reported accuracy.

For example, suppose the phone measures two positions 10 metres apart over two seconds on a straight path. That works out to 5 m/s or 18 km/h. If Wi-Fi delivers the messages only one second apart, timing the deliveries would double the estimate. V2.4.1 uses the phone’s elapsed measurement time for this calculation. This is an illustrative calculation, not a measured road result.

| Condition on the CYD | Result |
| --- | --- |
| Reported horizontal accuracy above 35 m and up to 100 m | The position can be displayed. Speed and distance calculations pause. |
| Accuracy worse than 100 m, or a sample already older than 8 seconds | The board rejects that sample. |
| Five seconds without a fresh speed sample | Live speed clears. A five-second gap between fixes also breaks the distance calculation across that gap. |
| Ten seconds without a new satellite snapshot | The sky view expires. |
| Twelve seconds without a fresh position or a phone heartbeat | The corresponding GPS or phone-link indicator expires. |

The route view keeps up to 180 recent points for GPX export. Its line connects the recorded points and can cross a gap in coverage. The distance counter skips that gap. A mapped street view requires opening an external map and sharing the selected coordinates with it.

## Reading the sky

| Ride dashboard | Android satellite view |
| :---: | :---: |
| [<img src="images/dashboard.webp" width="300" alt="The speedometer waiting for data">](images/dashboard.webp) | [<img src="images/satellites.webp" width="300" alt="GNSS satellite positions and signals used in the fix">](images/satellites.webp) |

The sky plot places north at the top, the horizon at the edge and overhead signals at the centre. Tap a marker or a list entry to see its constellation, receiver ID, angles, signal quality and whether it contributed to the latest fix. Multiple frequencies from one constellation and satellite ID count once. The phone can export a snapshot as JSON. The display depends on measurements the phone makes available.

## Try it on your board

1. Confirm a **classic ESP32-2432S028 CYD with 4 MB flash and an ILI9341 display**. Check the [hardware notes](HARDWARE.md) for pin assignments and touch calibration. Back up existing data.
2. Use a USB data cable and the [web flasher](https://n00rzday1-ship-it.github.io/SPIDEY-OS/). Choose **Update firmware** for the matching V2 layout or **Full install** on a new board. Replacing LittleFS overwrites its contents.
3. Install the matching [Android app](https://github.com/n00rzday1-ship-it/SPIDEY-OS/releases/latest/download/SPIDEY-OS.apk). The CI build is debug-signed. If an earlier installation uses another signing key, export its data before uninstalling it.
4. Join **SPIDEY_BikeOS** and stay connected when Android reports no internet. Follow the [connection guide](../README.md#phone-connection-and-gps), grant precise location and tap **Start GPS** outdoors.
5. Check **LINK ON** and **GPS LIVE** while stationary. Walk a short route, stop and check the speed display. Export the GPX before resetting the trip or switching the device off.

### If a reading is missing

| Display | First check |
| --- | --- |
| Wi-Fi joined, no heartbeat | Open the companion. Confirm the phone stayed on the board’s network. |
| Link on, GPS waiting | Check precise location permission and the GPS notification. Move outdoors for a clear view of the sky. |
| GPS live, speed unavailable | Check fix age and speed uncertainty. A fresh position alone may be insufficient to calculate speed. |
| No live satellites | Start GPS in the native Android app. The browser-only panel cannot measure satellite status. |

## Verification and limitations

[Automated builds](https://github.com/n00rzday1-ship-it/SPIDEY-OS/actions/workflows/build.yml) compile the firmware and APK. [Host tests](../tests/test_ride.cpp) cover distance, time gaps, invalid fixes and sky geometry. [Browser tests](../tests/browser_smoke.py) exercise the interface with simulated device responses. [Installer tests](../flasher/test.mjs) check damaged downloads, incompatible targets and simulated writes using actual build images.

Physical USB transfer, touch alignment, SD logging and real cycling accuracy still require a board and phone. For a road check, compare a recorded ride with a calibrated wheel sensor and inspect the logs after stopping. Record any intervals where GPS was lost. The project makes no calibrated accuracy claim.

The local HTTP API relies on access to the Wi-Fi network. Use trusted devices, change the default password in [config.h](../include/config.h) before sharing a build and keep route exports private. The [installer guide](../flasher/README.md) explains what the integrity checks cover.
