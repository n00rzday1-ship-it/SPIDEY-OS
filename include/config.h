#pragma once
#include <Arduino.h>
static constexpr char APP_NAME[]="SPIDEY";
static constexpr char AP_SSID[]="SPIDEY_BikeOS";
static constexpr char AP_PASSWORD[]="spideybike01";
static constexpr char BLE_NAME[]="SPIDEY_BikeOS";
static constexpr uint32_t GPS_STALE_MS=3500;
static constexpr float GPS_MAX_ACCURACY_M=35.0f;
static constexpr float GPS_MIN_STEP_M=1.8f;
static constexpr uint8_t TFT_ROTATION=1;
static constexpr int TOUCH_CS=33, TOUCH_IRQ=36, TOUCH_CLK=25, TOUCH_MOSI=32, TOUCH_MISO=39;
static constexpr int SD_CS=5;
static constexpr int TOUCH_X_MIN=250, TOUCH_X_MAX=3850;
static constexpr int TOUCH_Y_MIN=250, TOUCH_Y_MAX=3850;
