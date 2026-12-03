# Hardware notes

For common ESP32-2432S028 variants: TFT SCLK14 MOSI13 MISO12 CS15 DC2 BL21; XPT2046 CLK25 MOSI32 MISO39 CS33 IRQ36; SD CS5. Confirm revision pinout and LCD controller before flashing. The current firmware uses TFT_eSPI 2.5.43 with ESP32 Arduino 2.x (PlatformIO espressif32 6.10.0) due to the HSPI_HOST API. XPT2046 uses a separate VSPI bus. Raw touch calibration values are generic and must be calibrated.

The board has no GNSS receiver; phone GPS must be forwarded. Satellite count cannot be inferred accurately from GPS accuracy. This project is not safety certified.
