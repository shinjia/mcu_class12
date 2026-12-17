#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <BLEClient.h>
#include <BLERemoteService.h>
#include <BLERemoteCharacteristic.h>

// Set ONLY after matching your own lamp against the scan.
// Leave blank for the first scan; example syntax: AA:BB:CC:DD:EE:FF.
constexpr char TARGET_MAC[] = "";
constexpr uint32_t SCAN_SECONDS = 5;
BLEScan* scanner = nullptr;

void inspect(BLEAdvertisedDevice& dev) {
  BLEClient* c = BLEDevice::createClient();
  if (!c) {
    Serial.println("Could not create BLE client.");
    return;
  }
  if (c->connectTimeout(&dev, 8000U)) {
    // Enumerate the exposed GATT structure, not characteristic values.
    auto* services = c->getServices();
    if (services) {
      for (const auto& entry : *services) {
        auto* svc = entry.second;
        Serial.printf("Service %s\n", svc->getUUID().toString().c_str());
        auto* chars = svc->getCharacteristics();
        if (!chars) continue;
        for (const auto& item : *chars) {
          auto* ch = item.second;
          Serial.printf("  %s  R=%d W=%d WNR=%d N=%d I=%d\n",
                        ch->getUUID().toString().c_str(),
                        ch->canRead(), ch->canWrite(), ch->canWriteNoResponse(),
                        ch->canNotify(), ch->canIndicate());
        }
      }
    }
    c->disconnect();
    Serial.println("Inspection finished. No read/write of values; no lamp command sent.");
  } else {
    Serial.println("GATT connect failed. Exit the lamp's phone app, then retry.");
  }
  // Reuse one boot per inspection to avoid replacing registered clients.
  // Press the board's reset button before inspecting again.
}

bool inspected = false;
void scan(bool doInspect) {
  scanner->clearResults();
  Serial.println("Scanning...");
  auto* results = scanner->start(SCAN_SECONDS, false);
  if (!results) {
    Serial.println("Scan failed.");
    return;
  }
  bool match = false;
  for (int i = 0; i < results->getCount(); ++i) {
    BLEAdvertisedDevice dev = results->getDevice(i);
    String addr(dev.getAddress().toString().c_str());
    Serial.printf("%s  RSSI=%d  %s\n", addr.c_str(), dev.getRSSI(),
                  dev.haveName() ? dev.getName().c_str() : "(no name)");
    if (dev.haveServiceUUID()) {
      for (int j = 0; j < dev.getServiceUUIDCount(); ++j) {
        Serial.printf("  Advertised UUID: %s\n", dev.getServiceUUID(j).toString().c_str());
      }
    }
    if (doInspect && !inspected && addr.equalsIgnoreCase(TARGET_MAC)) {
      match = true;
      inspected = true;
      inspect(dev);
    }
  }
  if (doInspect && !match) Serial.println("Configured lamp address not found.");
  scanner->clearResults();
}

void setup() {
  Serial.begin(115200);
  delay(250);
  BLEDevice::init("");
  scanner = BLEDevice::getScan();
  scanner->setActiveScan(false);
  Serial.println("e-light BLE diagnostic (no control). s: scan; i: inspect TARGET_MAC.");
}
void loop() {
  if (!Serial.available()) { delay(20); return; }
  const char key = Serial.read();
  if (key == 's' || key == 'S') scan(false);
  if (key == 'i' || key == 'I') {
    if (!TARGET_MAC[0]) Serial.println("Set TARGET_MAC in the sketch and upload first.");
    else if (inspected) Serial.println("Reset the board before inspecting again.");
    else scan(true);
  }
}

