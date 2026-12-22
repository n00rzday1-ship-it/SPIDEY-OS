# Hardware notes — SPIDEY OS V2.4

Common ESP32-2432S028 ILI9341 variant: TFT SCLK14 MOSI13 MISO12 CS15 DC2 BL21; XPT2046 CLK25 MOSI32 MISO39 CS33 IRQ36; SD CLK18 MOSI23 MISO19 CS5. Confirm your actual PCB revision and LCD controller. This is not a universal CYD build.

TFT uses HSPI; the SD card uses the VSPI bus. The touch controller has its own physical pins and the new small software-SPI driver avoids a VSPI conflict with SD. Touch calibration, axis swap and inversions are configurable in include/config.h (measured raw min/max and TOUCH_SWAP_XY / TOUCH_INVERT_X / TOUCH_INVERT_Y); default values are generic. The SPI touch driver, SD coexistence and panel rendering require a physical-board test before normal use.

TFT_eSPI 2.5.43 uses ESP32 Arduino 2.x (PlatformIO espressif32 6.10.0). The interface attempts a 320x240 8-bit sprite for smoother updates, with direct TFT drawing if allocation fails. BLE and Wi-Fi share one radio; scans are sequential and may temporarily affect link responsiveness.

The ESP32 board has no GNSS receiver. Actual GPS must be forwarded from a phone/external sender. There is no reliable satellite count from accuracy alone. GPS route coordinates stay on the local device; map links open the selected coordinate on an external website only when tapped.

## Physical validation checklist

- Verify exact display controller, backlight and rotation.
- Confirm every touch target and adjust raw calibration/axis settings as needed.
- Insert known-good FAT32 SD; confirm a CSV record and download after a real GPS fix.
- Connect Wi-Fi AP; open embedded companion after firmware upload; test GPS POST with actual phone.
- Walk a short route; verify speed, stale-fix handling, distance, route trace and logging.
- Scan Wi-Fi, then BLE; confirm real observed names and RSSI.
- Test timer, pause, reset, countdown and laps; all device and companion screens and four themes.
- Restart; verify theme persists and the boot animation returns.
- Inspect heap and long-running stability; confirm TFT rendering is legible.
- Confirm no residual pixels in the rightmost 80 columns when changing every screen and theme.
- Confirm Android companion detects the local Wi-Fi with mobile data on/off; heartbeat goes offline after 12 seconds without a running service or companion.
- Start GPS outside, test 35 m quality threshold, stale fix and return-to-app behavior.
- Start, stop and export a survey; inspect counts and channel histogram, verify detailed rows, omitted counts and no hardware addresses or location association.

- Test GPS for 5 minutes with the display locked, then reopen; stop using the notification and check speed disappears.
- Test standing still, walking slowly, steady cycling, slowing, avoiding unsafe on-road screen interaction. Compare against a calibrated wheel sensor if available.
- Repeat with Wi-Fi/BLE scan active; inspect fix age and accepted/rejected GPS fix counters.
- Stop a sweep mid-scan; verify both cached lists remain accessible; tap details and restart.

- Start GPS outside on the updated Android companion. Open SKY VIEW on the CYD and Satellites in the app. Compare counts and C/N0 with the phone's own GNSS diagnostics if available; constellation/SVID and angles must agree.
- Tap a sky marker and a list row, page through more than four results, and inspect a JSON export. Test no satellites, no location permission, GPS stopped, Wi-Fi lost, and stale readings.
- Confirm the speedometer stops presenting live speed when GPS is stopped or the phone disconnects. Test restarting GPS without counting the gap as travel.
- Compare steady cycling and walking against a calibrated wheel sensor; assess accuracy at different GNSS signal quality and while scanning.
- Verify release checksums and flash manifest before programming; use the exact ILI9341 CYD revision with unchanged partition table.
