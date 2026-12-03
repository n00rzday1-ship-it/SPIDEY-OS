# SPIDEY OS — ESP32-2432S028 CYD

SPIDEY OS V.01 by Noorzzz. Landscape 320x240. Target build: ILI9341 CYD; confirm actual LCD controller before flashing.

## Browser install
GitHub Actions produces a ZIP with bootloader.bin, partitions.bin, boot_app0.bin and firmware.bin only after the PlatformIO build passes. Offsets: bootloader 0x1000, partitions 0x8000, boot_app0 0xE000, firmware 0x10000. Use a flasher supporting multiple files/offsets.

## Current feature limits
This is a compile/test baseline, not the complete bicycle computer. It currently includes basic TFT screens, touch input, Wi-Fi AP/API, phone GPS POST receiver, basic trip computation, Wi-Fi scan trigger and SD CSV route logging. BLE GATT GPS, offline map tile rendering, hosted companion-page integration, Android background GPS, real satellite metrics and calibrated touch remain unimplemented. Browser geolocation may be blocked by an insecure local HTTP origin. Do not rely on it for safety-critical speed measurement.

SSID: SPIDEY_BikeOS. Default password: spideybike01. GPS POST /api/gps JSON fields: lat, lon, speed m/s, accuracy m, altitude, timestamp. Status GET /api/status.

Common CYD wiring: TFT 12/13/14/15/2/21; touch 25/32/39/33/36; SD CS5. Verify PCB revision.

GPL-3.0-or-later.
