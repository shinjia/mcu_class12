#pragma once
#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include "config.h"

class CYD: public TFT_eSPI {
  SPIClass bus{HSPI};
  XPT2046_Touchscreen touch{33};
 public:
  void init(){
    TFT_eSPI::init(); pinMode(21,OUTPUT);digitalWrite(21,HIGH);
    bus.begin(25,39,32,33);touch.begin(bus);touch.setRotation(1);
  }
  void setBrightness(int){}
  bool getTouch(uint16_t *x, uint16_t *y){
    auto p=touch.getPoint();
    if(p.z<400)return false;
    if(PRINT_TOUCH_RAW)Serial.printf("Touch raw: %d, %d (%d)\n",p.x,p.y,p.z);
    int rx=TOUCH_SWAP_XY?p.y:p.x, ry=TOUCH_SWAP_XY?p.x:p.y;
    int a=constrain(map(rx,TOUCH_X_MIN,TOUCH_X_MAX,0,319),0,319);
    int b=constrain(map(ry,TOUCH_Y_MIN,TOUCH_Y_MAX,0,239),0,239);
    *x=TOUCH_FLIP_X?319-a:a;*y=TOUCH_FLIP_Y?239-b:b;return true;
  }
};

