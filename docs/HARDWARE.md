# CYD hardware notes

Common ESP32-2432S028 pin map (verify your exact revision): TFT SCLK14/MOSI13/MISO12/CS15/DC2/BL21; XPT2046 CLK25/MOSI32/MISO39/CS33/IRQ36; SD CS5/SCK18/MISO19/MOSI23. RGB LED GPIO4/16/17, LDR34, speaker26. Do not assume every clone uses the same display controller or connector pin order.

The photo shows a dual-USB board, but USB count does not identify the LCD controller. Try the ILI9341 environment first; use ST7789 only after confirming the panel. Both use the same pinout in common revisions.

The ESP32 board has no GPS receiver. Phone GPS is sent to POST /api/gps as JSON: {lat,lon,speed in m/s,accuracy in metres,altitude,timestamp}. GPS-derived satellite count is not available from this message. The speedometer shows no-fix when updates go stale.

Touch calibration defaults are generic. Measure raw touch values on your unit and update TOUCH_X/Y_MIN/MAX. Never attach a wheel sensor to GPIO without checking the connector pinout and voltage level.
