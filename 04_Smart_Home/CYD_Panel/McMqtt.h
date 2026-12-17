#pragma once
#include <Arduino.h>
#include <mqtt_client.h>
#include <atomic>

// Small adapter for the ESP-IDF MQTT client bundled with Arduino-ESP32 3.x.
// Messages are copied to a queue; only the Arduino loop touches the LCD or GPIO.
class McMqtt {
  struct Item { char topic[97]; uint8_t body[640]; int length; };
  QueueHandle_t inbox=nullptr;
  esp_mqtt_client_handle_t handle=nullptr;
  std::atomic<bool> connectedFlag{false};
  const char *host=nullptr;
  int port=1883;
  int keepAlive=10;
  String clientId;
  String willTopic;
  using Fn=void(*)(char*,uint8_t*,unsigned);
  Fn fn=nullptr;
  static void event(void *a,esp_event_base_t,int32_t type,void *data){
    auto *self=static_cast<McMqtt*>(a);
    auto e=static_cast<esp_mqtt_event_handle_t>(data);
    if(type==MQTT_EVENT_CONNECTED) self->connectedFlag=true;
    if(type==MQTT_EVENT_DISCONNECTED || type==MQTT_EVENT_ERROR){
      self->connectedFlag=false; xQueueReset(self->inbox);
    }
    if(type==MQTT_EVENT_DATA && e && !e->retain && e->current_data_offset==0 &&
       e->data_len==e->total_data_len && e->data_len>=0 && e->data_len<=640 &&
       e->topic && e->topic_len>0 && e->topic_len<=96){
      Item i{}; memcpy(i.topic,e->topic,e->topic_len);
      if(e->data_len) memcpy(i.body,e->data,e->data_len);
      i.length=e->data_len; xQueueSend(self->inbox,&i,0);
    }
  }
 public:
  void setServer(const char *h,int p){host=h;port=p;}
  void setCallback(Fn f){fn=f;}
  void setKeepAlive(int seconds){keepAlive=seconds;}
  bool start(const char *id,const char *user,const char *pass,const char *will=nullptr){
    if(handle) return true;
    clientId=id;
    if(!inbox) inbox=xQueueCreate(6,sizeof(Item));
    if(!inbox)return false;
    if(will) willTopic=will;
    esp_mqtt_client_config_t c{};
    c.broker.address.hostname=host; c.broker.address.port=port;
    c.broker.address.transport=MQTT_TRANSPORT_OVER_TCP;
    c.credentials.client_id=clientId.c_str();
    if(user && *user){ c.credentials.username=user; c.credentials.authentication.password=pass; }
    c.session.keepalive=keepAlive;
    c.session.protocol_ver=MQTT_PROTOCOL_V_3_1_1;
    if(will){c.session.last_will.topic=willTopic.c_str();c.session.last_will.msg="offline";c.session.last_will.qos=1;c.session.last_will.retain=true;}
    c.network.timeout_ms=2000;
    handle=esp_mqtt_client_init(&c);
    if(!handle) return false;
    if(esp_mqtt_client_register_event(handle,MQTT_EVENT_ANY,event,this)!=ESP_OK ||
       esp_mqtt_client_start(handle)!=ESP_OK){
      esp_mqtt_client_destroy(handle);handle=nullptr;return false;
    }
    return true;
  }
  bool connected(){return connectedFlag.load();}
  void subscribe(const char *topic){if(connected())esp_mqtt_client_subscribe(handle,topic,0);}
  bool publish(const char *topic,const char *payload,bool retain){
    if(!connected())return false;
    return esp_mqtt_client_publish(handle,topic,payload,strlen(payload),retain?1:0,retain)>=0;
  }
  void loop(){
    if(!connected() || !inbox || !fn)return;
    for(int j=0;j<6;j++){Item i;if(xQueueReceive(inbox,&i,0)!=pdTRUE)break;fn(i.topic,i.body,i.length);}
  }
};

