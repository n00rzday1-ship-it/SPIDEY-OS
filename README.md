# SPIDEY-OS — CYBER RECON EDITION

A colorful passive wireless reconnaissance interface for the ESP32-2432S028 CYD (ILI9341 variant).

## V3 direction

- No GPS, phone GPS bridge, route map, or GPS-related UI.
- Live Wi-Fi 2.4 GHz access-point discovery: SSID, BSSID, RSSI, channel, and open/secured state.
- Passive BLE advertisement discovery: advertised local name, address exposed by the advertisement, and RSSI.
- Signal radar: illustrative placement based on RSSI, not physical distance estimation.
- Sports mode: stopwatch, lap counter, and 30-second work / 15-second rest interval timer.
- Colorful responsive companion dashboard served by the CYD.
- TFT home, radar, Wi-Fi, BLE, sports, and system screens.
- Original vector SPIDEY spider/RF emblem drawn by the firmware. No splash screen or GPS boot animation.

## Build and flash

GitHub Actions builds the firmware and LittleFS filesystem. Do not flash until the workflow is green and the artifact is present.

| File | Offset |
|---|---:|
| bootloader.bin | 0x1000 |
| partitions.bin | 0x8000 |
| boot_app0.bin | 0xE000 |
| firmware.bin | 0x10000 |
| littlefs.bin | 0x1E0000 |

4 MB flash layout; confirm the actual CYD PCB revision, LCD controller, and flash size before flashing. Use the packaged FLASH-README.txt as the source of truth for the artifact.

## Connect to the device

1. Flash all package files at their listed offsets, including littlefs.bin.
2. Join Wi-Fi network SPIDEY-OS.
3. Password: spideyRecon26! (change it in include/config.h before public use).
4. Open http://192.168.4.1/ in a browser on the connected phone or laptop.

## Radio scope and limitations

- Classic ESP32 Wi-Fi scanning is 2.4 GHz only; it does not discover 5 GHz access points.
- BLE scanning is passive advertisement discovery. It does not pair, connect, read GATT characteristics, or guarantee discovery of every nearby device.
- BLE private/random addresses can rotate. Advertised addresses are not reliable personal identifiers.
- RSSI varies with obstacles, antenna orientation, and transmit power. Radar ring position is a visual signal-strength aid, not a distance meter.
- The CYD has no external GNSS receiver; GPS and maps have deliberately been removed from this edition.
- The sports timer is a stopwatch/interval timer, not a speedometer or medical fitness measurement.

## Hardware

Common ESP32-2432S028 wiring is documented in docs/HARDWARE.md. Confirm the exact board revision before flashing.
