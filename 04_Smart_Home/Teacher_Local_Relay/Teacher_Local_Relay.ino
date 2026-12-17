#include "CYD_Hardware.h"
CYD lcd;

bool have=false,on=false,down=false;
void draw(){
  lcd.fillScreen(0x1187);lcd.setTextColor(0xFFFF);lcd.setTextSize(2);
  lcd.setCursor(10,12);lcd.print("LOCAL RELAY DEMO");
  lcd.setCursor(10,50);lcd.print(RELAY_PIN<0?"Pin not configured":on?"Output: ON":"Output: OFF");
  lcd.setTextSize(1);lcd.setCursor(10,78);lcd.print("Logic output, not a verified load state");
  lcd.fillRoundRect(10,120,140,68,6,0x0350);lcd.fillRoundRect(170,120,140,68,6,0x6147);
  lcd.setTextSize(2);lcd.setCursor(50,145);lcd.print("ON");lcd.setCursor(214,145);lcd.print("OFF");
}
void setRelay(bool next){
  if(RELAY_PIN<0)return;
  on=next; digitalWrite(RELAY_PIN,(next==RELAY_ACTIVE_HIGH)?HIGH:LOW);
}
void setup(){
  Serial.begin(115200);
  // Safe software default only; hardware must provide the idle state while booting.
  if(RELAY_PIN>=0){digitalWrite(RELAY_PIN,RELAY_ACTIVE_HIGH?LOW:HIGH);pinMode(RELAY_PIN,OUTPUT);}
  lcd.init();lcd.setRotation(1);lcd.setBrightness(180);draw();
}
void loop(){
  uint16_t x=0,y=0;bool pressed=lcd.getTouch(&x,&y);
  if(pressed&&!down&&y>=120&&y<188){
    if(x>=10&&x<150){setRelay(true);draw();}
    if(x>=170&&x<310){setRelay(false);draw();}
  }
  down=pressed;delay(12);
}

