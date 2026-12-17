#include <WiFi.h>
#include <HTTPClient.h>
#include "McMqtt.h"
#include <ArduinoJson.h>
#include <jpeg_decoder.h>
#include "config.h"

#include "CYD_Hardware.h"
CYD lcd;

McMqtt mqtt;
bool mqttWasConnected=false;
String fanBase, fanPending, fanNotice="";
unsigned long fanWhen=0;
String base, activeCmd, notice="No device reply yet";
unsigned long lastAttempt=0, lastWifi=0, sent=0, lastState=0, localNoticeAt=0;
bool haveState=false, power=false, deviceOffline=false, lightSample=false;
bool dirty=true, touchDown=false;
int page=0; // Home, Open Data, Camera
unsigned long requestNo=0;
constexpr unsigned long LIGHT_TTL=12000;
constexpr unsigned long DATA_TTL=25000;
constexpr size_t MAX_JPEG=48*1024;
struct Card {
  const char* name;
  String label="Waiting for school PC";
  String value="--";
  String time="";
  String source="";
  String kind="";
  bool stale=true;
  unsigned long arrived=0;
} cards[] = {{"BUS"},{"WEATHER"},{"AIR"}};
bool photoOK=false;
int jpegTop=34;

unsigned long age(unsigned long then){return millis()-then;}
void line(int x,int y,const String &s,uint16_t col=0xFFFF,int size=1){
  lcd.setTextColor(col); lcd.setTextSize(size); lcd.setCursor(x,y); lcd.print(s);
}
void button(int x,int y,int w,int h,const String &s,uint16_t col=0x3A29){
  lcd.fillRoundRect(x,y,w,h,5,col); line(x+8,y+(h-8)/2,s);
}
void bar(const char *title){
  lcd.fillScreen(0x1187);
  lcd.fillRect(0,0,320,27,0x21ED);
  line(9,7,title,0xFFFF,2);
}
String clipped(const String &s,size_t n){return s.length()>n?s.substring(0,n):s;}
void render(){
  if(page==0) {
    bar("HOME LAB");
    line(11,35,WiFi.status()!=WL_CONNECTED?"Wi-Fi offline":mqtt.connected()?"Wi-Fi + MQTT online":"MQTT offline",0x9EDD);
    line(11,60,"GROUP "+String(GROUP_ID)+" LIGHT",0xFFFF,2);
    line(11,83,(mqtt.connected() && haveState && !deviceOffline && age(lastState)<LIGHT_TTL)
                ? (lightSample?(power?"SAMPLE lamp: ON":"SAMPLE lamp: OFF"):(power?"Reported: ON":"Reported: OFF")) : "Reported: UNKNOWN");
    button(10,103,142,40,"TURN ON",0x0350);
    button(170,103,140,40,"TURN OFF",0x6147);
    line(11,147,clipped(notice,48),0xE6D4);
    if(ENABLE_FAN){
      line(11,159,clipped(fanNotice,45),0x8FDF);
      button(10,170,142,16,"FAN ON"); button(170,170,140,16,"FAN OFF");
    }
    button(10,187,142,42,"OPEN DATA");
    button(170,187,140,42,"CAMERA");
  } else if(page==1){
    bar("OPEN DATA");
    for(int i=0;i<3;i++){
      int y=32+57*i; auto &c=cards[i];
      lcd.fillRoundRect(7,y,306,54,4,0x21ED);
      line(13,y+4,String(c.name)+"  "+clipped(c.label,34),0x8FDF);
      line(13,y+16,clipped(c.value,23),0xFFFF,2);
      bool old=c.stale||!mqtt.connected()||!c.arrived||age(c.arrived)>DATA_TTL;
      String marker=c.kind=="sample"?(old?"SAMPLE (STALE)":"SAMPLE"):(old?"STALE / UNKNOWN":"LIVE");
      line(13,y+35,marker+"  "+clipped(c.time,27),old?0xFD20:0xFFFF);
      line(13,y+45,clipped(c.source,45),0xB6DC);
    }
    button(10,208,120,28,"BACK");
  } else {
    bar("CAMERA");
    line(10,42,photoOK?"Image displayed":"Open or retry snapshot");
    button(10,211,140,26,"BACK"); button(168,211,140,26,"SNAPSHOT");
  }
  dirty=false;
}
void snapshot(){
  photoOK=false; render(); line(10,68,"Requesting fresh image...");
  if(WiFi.status()!=WL_CONNECTED || !String(CAMERA_URL).startsWith("http://")){
    lcd.fillRect(0,68,320,28,0x1187); line(10,68,"No Wi-Fi or camera URL"); return;
  }
  WiFiClient cam;
  HTTPClient http;
  http.setConnectTimeout(2000); http.setTimeout(3000);
  if(!http.begin(cam,CAMERA_URL)){line(10,88,"Invalid camera URL"); return;}
  const char *headers[]={"X-Lesson-Mode"};http.collectHeaders(headers,1);
  int status=http.GET(), n=http.getSize();
  bool sample=http.header("X-Lesson-Mode")=="sample";
  if(status!=HTTP_CODE_OK || n<=0 || n>int(MAX_JPEG)){
    line(10,88,"Unavailable / invalid / oversized");
    line(10,104,"Use QVGA JPEG with Content-Length");
    Serial.printf("camera HTTP=%d length=%d\n",status,n);
    http.end(); return;
  }
  auto *buf=(uint8_t*)malloc(n);
  if(!buf){http.end(); line(10,88,"Not enough memory");return;}
  size_t got=http.getStream().readBytes(buf,(size_t)n);
  http.end();
  if(got==(size_t)n && n>2 && buf[0]==0xff && buf[1]==0xd8){
    esp_jpeg_image_cfg_t cfg{}; esp_jpeg_image_output_t image{};
    cfg.indata=buf;cfg.indata_size=n;cfg.out_scale=JPEG_IMAGE_SCALE_1_2;
    cfg.out_format=JPEG_IMAGE_FORMAT_RGB565;
    if(esp_jpeg_get_image_info(&cfg,&image)==ESP_OK && image.width>0 && image.height>0 &&
       image.width<=320 && image.height<=150 &&
       image.output_len>0 && image.output_len<=320*176*2){
      cfg.outbuf=(uint8_t*)malloc(image.output_len);cfg.outbuf_size=image.output_len;
      if(cfg.outbuf){
        if(esp_jpeg_decode(&cfg,&image)==ESP_OK){
          lcd.fillRect(0,29,320,181,0x1187);
          lcd.setSwapBytes(true);
          lcd.pushImage((320-image.width)/2,jpegTop,image.width,image.height,(uint16_t*)cfg.outbuf);
          photoOK=true;
          line(10,194,sample?"SAMPLE PHOTO - NOT LIVE":"Fresh snapshot received",0x8FDF);
        }
        free(cfg.outbuf);
      }
    }
  }
  free(buf);
  if(!photoOK){lcd.fillRect(0,29,320,181,0x1187); line(10,55,"No fresh JPEG. Try again.");}
}
void message(char* topic, byte* payload, unsigned len) {
  String name(topic);
  if(name==base+"/availability"){
    deviceOffline=!(len==6 && memcmp(payload,"online",6)==0);
    if(deviceOffline) haveState=false;
    if(page!=2) dirty=true;
    return;
  }
  JsonDocument d;
  if(deserializeJson(d,payload,len)) return;
  if(name==fanBase+"/result" && ENABLE_FAN){
    if(fanPending.length() && fanPending==(d["id"]|"")){
      fanNotice=String(d["result"]|"")=="sent"?"IR sent; fan state not verified":"IR not sent"; fanPending="";
    }
  } else if(name==base+"/state"){
    if(!d["power"].is<bool>()) return;
    power=d["power"].as<bool>(); lightSample=String(d["kind"]|"")=="sample"; haveState=true; deviceOffline=false; lastState=millis();
    if(activeCmd.length() && activeCmd==(d["id"]|"")){
      notice=lightSample?(power?"Mock reply: ON":"Mock reply: OFF"):(power?"ESP32 replied: ON":"ESP32 replied: OFF"); activeCmd="";
    }
  } else {
    const char* keys[]={"bus","weather","air"};
    for(int i=0;i<3;i++) if(name==String(MQTT_PREFIX)+"/open/"+keys[i]){
      auto &c=cards[i];
      c.label=d["label"]|""; c.value=d["value"]|"--"; c.time=d["time"]|"";
      c.source=d["source"]|""; c.kind=d["kind"]|""; c.stale=d["stale"]|true; c.arrived=millis();
    }
  }
  if(page!=2) dirty=true;
}
void command(bool requested){
  if(!mqtt.connected()){notice="MQTT offline; nothing sent";dirty=true;return;}
  if(activeCmd.length()) {notice="Still waiting for last command"; dirty=true; return;}
  JsonDocument d;
  activeCmd=String((uint32_t)ESP.getEfuseMac(),HEX)+"-"+String(esp_random(),HEX)+"-"+String(++requestNo);
  d["id"]=activeCmd; d["power"]=requested;
  char out[140]; serializeJson(d,out,sizeof(out));
  sent=millis();
  if(mqtt.publish((base+"/set").c_str(),out,false)) notice="Sent; waiting for device reply";
  else {notice="Publish failed";activeCmd="";}
  dirty=true;
}
void fan(bool requested){
  if(!mqtt.connected()){fanNotice="MQTT offline; nothing sent";dirty=true;return;}
  if(fanPending.length()) return;
  JsonDocument d;
  fanPending=String((uint32_t)ESP.getEfuseMac(),HEX)+"-"+String(esp_random(),HEX)+"-"+String(++requestNo);
  d["id"]=fanPending; d["power"]=requested;
  char out[140]; serializeJson(d,out,sizeof(out));
  fanWhen=millis();
  if(mqtt.publish((fanBase+"/set").c_str(),out,false)) fanNotice="Requested IR command";
  else {fanNotice="Publish failed";fanPending="";}
  dirty=true;
}
void click(uint16_t x,uint16_t y){
  if(page==0){
    if(y>=103 && y<143){if(x>=10 && x<152) command(true); if(x>=170 && x<310) command(false);}
    if(ENABLE_FAN && y>=170 && y<186){if(x>=10 && x<152) fan(true); if(x>=170 && x<310) fan(false);}
    if(y>=187 && y<229){
      if(x>=10 && x<152){page=1;dirty=true;}
      if(x>=170 && x<310){page=2;snapshot();}
    }
  } else if(page==1 && y>=208 && x>=10 && x<130){page=0;dirty=true;}
  else if(page==2 && y>=211){
    if(x>=10 && x<150){page=0;dirty=true;}
    if(x>=168 && x<308) snapshot();
  }
}
void setup(){
  Serial.begin(115200); lcd.init(); lcd.setRotation(1); lcd.setBrightness(180);
  base=String(MQTT_PREFIX)+"/"+GROUP_ID+"/light";
  fanBase=String(MQTT_PREFIX)+"/"+GROUP_ID+"/fan";
  WiFi.mode(WIFI_STA); WiFi.begin(WIFI_SSID,WIFI_PASSWORD);
  mqtt.setServer(MQTT_HOST,MQTT_PORT); mqtt.setCallback(message);
  String id="mc12-panel-"+String((uint32_t)ESP.getEfuseMac(),HEX);
  if(!mqtt.start(id.c_str(),MQTT_USER,MQTT_PASSWORD))Serial.println("MQTT init failed");
}
void loop(){
  if(WiFi.status()!=WL_CONNECTED && age(lastWifi)>15000){lastWifi=millis();WiFi.reconnect();}
  bool up=mqtt.connected();
  if(up && !mqttWasConnected){
    haveState=false; deviceOffline=false;
    for(auto &c:cards)c.arrived=0;
    if(ENABLE_FAN) mqtt.subscribe((fanBase+"/result").c_str());
    mqtt.subscribe((base+"/state").c_str());mqtt.subscribe((base+"/availability").c_str());
    mqtt.subscribe((String(MQTT_PREFIX)+"/open/+").c_str());
  }
  if(up!=mqttWasConnected && page!=2) dirty=true;
  mqttWasConnected=up;
  mqtt.loop();
  if(activeCmd.length() && (!mqtt.connected()||age(sent)>5000)){
    activeCmd=""; notice="No matching reply; check device";
    if(page==0)dirty=true;
  }
  if(fanPending.length() && (!mqtt.connected()||age(fanWhen)>5000)) {fanPending="";fanNotice="No IR bridge reply";if(page==0) dirty=true;}
  if(page!=2 && age(localNoticeAt)>1000){localNoticeAt=millis();dirty=true;}
  uint16_t x=0,y=0;
  bool pressed=lcd.getTouch(&x,&y);
  if(pressed&&!touchDown) click(x,y);
  touchDown=pressed;
  if(dirty)render();
  delay(12);
}

