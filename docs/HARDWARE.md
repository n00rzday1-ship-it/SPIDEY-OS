# Hardware notes — SPIDEY-OS Cyber Recon

Target: ESP32-2432S028 CYD with ILI9341 LCD. Verify the controller and PCB revision before flashing.

Common wiring:
- TFT: SCLK 14, MOSI 13, MISO 12, CS 15, DC 2, backlight 21
- XPT2046 touch: CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36
- The firmware uses TFT_eSPI 2.5.43, a separate VSPI touch bus, and PlatformIO espressif32 6.10.0.

Capabilities and constraints:
- ESP32 classic Wi-Fi radio supports 2.4 GHz scanning, not 5 GHz.
- BLE scanner reports passive advertisement metadata only.
- The radar uses RSSI for illustrative relative signal strength; it cannot determine accurate range or direction.
- No GNSS, phone GPS bridge, or map functionality is part of Cyber Recon Edition.
- Touch calibration values are generic; calibrate for the exact panel if coordinates are inaccurate.
