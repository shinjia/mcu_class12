#include <WiFi.h>
#include <WebServer.h>
#include "esp_camera.h"
#include "config.h"

WebServer server(80);
bool ready=false;
unsigned long wifiRetry=0;
unsigned long cachedMillis=0;

void capture(){
  if(!ready){server.send(503,"text/plain","camera initialization failed");return;}
  // One frame buffer and WHEN_EMPTY: discard any stale prefilled frame first.
  camera_fb_t* old=esp_camera_fb_get();
  if(old) esp_camera_fb_return(old);
  camera_fb_t* fb=esp_camera_fb_get();
  if(!fb){server.send(503,"text/plain","no fresh frame");return;}
  if(!fb->len || fb->len>49152 || fb->format!=PIXFORMAT_JPEG){
    esp_camera_fb_return(fb); server.send(503,"text/plain","invalid JPEG");return;
  }
  cachedMillis=millis();
  server.sendHeader("Cache-Control","no-store");
  server.sendHeader("X-Uptime-Capture-Ms",String(cachedMillis));
  server.setContentLength(fb->len);
  server.send(200,"image/jpeg","");
  server.sendContent((const char *)fb->buf,fb->len);
  esp_camera_fb_return(fb);
}
void setup(){
  Serial.begin(115200);
  // Freenove ESP32-WROVER (not AI Thinker or ESP32-S3 camera).
  camera_config_t c{};
  c.ledc_channel=LEDC_CHANNEL_0; c.ledc_timer=LEDC_TIMER_0;
  c.pin_d0=4; c.pin_d1=5; c.pin_d2=18; c.pin_d3=19;
  c.pin_d4=36; c.pin_d5=39; c.pin_d6=34; c.pin_d7=35;
  c.pin_xclk=21; c.pin_pclk=22; c.pin_vsync=25; c.pin_href=23;
  c.pin_sccb_sda=26; c.pin_sccb_scl=27; c.pin_pwdn=-1; c.pin_reset=-1;
  c.xclk_freq_hz=20000000; c.pixel_format=PIXFORMAT_JPEG;
  c.frame_size=FRAMESIZE_QVGA; c.jpeg_quality=16; c.fb_count=1;
  c.grab_mode=CAMERA_GRAB_WHEN_EMPTY;
  c.fb_location=psramFound()?CAMERA_FB_IN_PSRAM:CAMERA_FB_IN_DRAM;
  esp_err_t result=esp_camera_init(&c);
  ready=(result==ESP_OK); Serial.printf("camera init: 0x%x\n",result);
  WiFi.mode(WIFI_STA); WiFi.begin(WIFI_SSID,WIFI_PASSWORD);
  server.on("/capture",HTTP_GET,capture);
  server.on("/",HTTP_GET,[](){server.send(200,"text/plain","GET /capture for a QVGA JPEG.");});
  server.begin();
}
void loop(){
  server.handleClient();
  static bool wasUp=false;
  bool up=WiFi.status()==WL_CONNECTED;
  if(up&&!wasUp)Serial.println("http://"+WiFi.localIP().toString()+"/capture");
  if(!up&&millis()-wifiRetry>15000){wifiRetry=millis();WiFi.reconnect();}
  wasUp=up;delay(3);
}

