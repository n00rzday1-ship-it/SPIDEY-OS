#pragma once
#include <Arduino.h>
#include "tft_setup.h"
static constexpr char APP_NAME[]="SPIDEY OS";
static constexpr char AP_SSID[]="SPIDEY_BikeOS";
static constexpr char AP_PASSWORD[]="spideybike01";
static constexpr char BLE_NAME[]="SPIDEY_BikeOS";
static constexpr uint32_t GPS_STALE_MS=12000;
static constexpr uint32_t GPS_SPEED_STALE_MS=5000;
static constexpr float GPS_MAX_ACCURACY_M=100.0f;
static constexpr float GPS_MIN_STEP_M=1.8f;
static constexpr uint8_t TFT_ROTATION=1;
static constexpr int SD_CS=5;
static constexpr int TOUCH_X_MIN=250, TOUCH_X_MAX=3850;
static constexpr int TOUCH_Y_MIN=250, TOUCH_Y_MAX=3850;

// Verify the calibration and SD wiring on your actual CYD revision.
#define TOUCH_SWAP_XY 0
#define TOUCH_INVERT_X 0
#define TOUCH_INVERT_Y 0
static constexpr int SD_CLK=18, SD_MISO=19, SD_MOSI=23;
static constexpr float GPS_RIDE_ACCURACY_M=35.0f;
static constexpr uint32_t PHONE_STALE_MS=12000;
