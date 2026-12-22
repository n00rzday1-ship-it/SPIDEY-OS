// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
// Store aggregate observations only. No packet payloads, hardware IDs or coordinates.
struct SurveySample {
  uint32_t elapsed_ms;
  uint16_t count;
  int16_t average_dbm, peak_dbm;
  bool ble;
  bool ok;
  uint16_t channels[14];
};
constexpr unsigned SURVEY_CAP=120;
inline int16_t boundedRssi(int value){return value < -127 ? -127 : value > 0 ? 0 : value;}
