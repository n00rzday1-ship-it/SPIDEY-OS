// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Arduino.h>
#include "config.h"

// The TFT occupies HSPI. SD uses VSPI; the touch controller has distinct pins.
// A small software-SPI driver avoids reconfiguring VSPI while the SD is mounted.
class TouchSoft {
  uint8_t transfer(uint8_t value) {
    uint8_t result=0;
    for (int i=7;i>=0;i--) {
      digitalWrite(TOUCH_MOSI,(value>>i)&1);
      digitalWrite(TOUCH_CLK,HIGH);
      result=(result<<1)|digitalRead(TOUCH_MISO);
      digitalWrite(TOUCH_CLK,LOW);
    }
    return result;
  }
  uint16_t read12(uint8_t command) {
    transfer(command);
    uint16_t data=uint16_t(transfer(0))<<8;
    data|=transfer(0);
    return (data>>3)&0xfff;
  }
public:
  void begin() {
    pinMode(TOUCH_CS,OUTPUT); digitalWrite(TOUCH_CS,HIGH);
    pinMode(TOUCH_CLK,OUTPUT); digitalWrite(TOUCH_CLK,LOW);
    pinMode(TOUCH_MOSI,OUTPUT); pinMode(TOUCH_MISO,INPUT);
    pinMode(TOUCH_IRQ,INPUT);
  }
  bool point(int &x,int &y) {
    if (digitalRead(TOUCH_IRQ)!=LOW) return false;
    digitalWrite(TOUCH_CS,LOW);
    int ax=0,ay=0;
    for(int i=0;i<3;i++) { ax+=read12(0x91); ay+=read12(0xd1); }
    read12(0xd0); // power down; restore PENIRQ
    digitalWrite(TOUCH_CS,HIGH);
    // Rotation 1 matches the original CYD landscape calibration.
    int rx=ax/3,ry=ay/3;
#if TOUCH_SWAP_XY
    int tmp=rx;rx=ry;ry=tmp;
#endif
#if TOUCH_INVERT_X
    rx=4095-rx;
#endif
#if TOUCH_INVERT_Y
    ry=4095-ry;
#endif
    x=constrain(map(rx,TOUCH_X_MIN,TOUCH_X_MAX,0,319),0,319);
    y=constrain(map(ry,TOUCH_Y_MIN,TOUCH_Y_MAX,0,239),0,239);
    return true;
  }
};
