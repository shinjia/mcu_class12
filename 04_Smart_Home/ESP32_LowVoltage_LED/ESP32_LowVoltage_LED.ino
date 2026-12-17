#include <WiFi.h>
#include "McMqtt.h"
#include <ArduinoJson.h>
#include "config.h"

McMqtt mqtt;
bool mqttWasConnected=false;
String base;
bool power=false;
unsigned long lastConnect=0,lastWiFi=0,lastReport=0;

void report(const char *id="") {
  JsonDocument d; d["power"]=power; d["id"]=id;
  char buf[180]; serializeJson(d,buf,sizeof(buf));
  mqtt.publish((base+"/state").c_str(),buf,false);
  lastReport=millis();
}
void onMessage(char *topic,byte *payload,unsigned len) {
  if (String(topic)!=base+"/set") return;
  JsonDocument d; if (deserializeJson(d,payload,len) || !d["power"].is<bool>() || !d["id"].is<const char*>()) return;
  const char *id=d["id"]; if(!id || strlen(id)<1 || strlen(id)>60) return;
  power=d["power"].as<bool>(); digitalWrite(LED_PIN,power?HIGH:LOW);
  report(id);
}
void setup(){
  Serial.begin(115200);
  digitalWrite(LED_PIN,LOW); pinMode(LED_PIN,OUTPUT);
  base=String(MQTT_PREFIX)+"/"+GROUP_ID+"/light";
  WiFi.mode(WIFI_STA); WiFi.begin(WIFI_SSID,WIFI_PASSWORD);
  mqtt.setServer(MQTT_HOST,MQTT_PORT); mqtt.setCallback(onMessage);
  mqtt.setKeepAlive(10);
  String id="mc12-led-"+String((uint32_t)ESP.getEfuseMac(),HEX);
  if(!mqtt.start(id.c_str(),MQTT_USER,MQTT_PASSWORD,(base+"/availability").c_str()))Serial.println("MQTT init failed");
}
void loop(){
  unsigned long now=millis();
  if(WiFi.status()!=WL_CONNECTED && now-lastWiFi>15000){lastWiFi=now; WiFi.reconnect();}
  bool up=mqtt.connected();
  if(up && !mqttWasConnected){
    mqtt.publish((base+"/availability").c_str(),"online",true);
    mqtt.subscribe((base+"/set").c_str());
    report();
  }
  mqttWasConnected=up;
  mqtt.loop();
  if(mqtt.connected() && millis()-lastReport>3000) report();
  delay(8);
}

