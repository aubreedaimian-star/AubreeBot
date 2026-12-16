#pragma once
// Signatures copied from arduino-esp32 3.3.12 libraries/BLE (subset used by switchbot.cpp)
#include "Arduino.h"
class BLEUUID { public: BLEUUID(String){} BLEUUID(uint16_t){} bool equals(const BLEUUID&) const {return false;} String toString() const {return "";} };
class BLEAddress { public: String toString() const {return "aa:bb:cc:dd:ee:ff";} };
class BLEAdvertisedDevice { public: BLEAdvertisedDevice(){} BLEAdvertisedDevice(const BLEAdvertisedDevice&){}
  BLEAddress getAddress(){return BLEAddress();} int getRSSI(){return 0;} int getServiceDataCount(){return 0;}
  String getServiceData(int){return String();} BLEUUID getServiceDataUUID(int){return BLEUUID((uint16_t)0);} };
class BLEAdvertisedDeviceCallbacks { public: virtual ~BLEAdvertisedDeviceCallbacks(){} virtual void onResult(BLEAdvertisedDevice) = 0; };
class BLEScanResults {};
class BLEScan { public: void setAdvertisedDeviceCallbacks(BLEAdvertisedDeviceCallbacks*,bool=false,bool=true){} void setActiveScan(bool){}
  void setInterval(uint16_t){} void setWindow(uint16_t){} BLEScanResults* start(uint32_t,bool=false){return nullptr;} bool stop(){return true;} void clearResults(){} };
class BLERemoteCharacteristic;
typedef std::function<void(BLERemoteCharacteristic*, uint8_t*, size_t, bool)> notify_callback;
class BLERemoteCharacteristic { public: bool canNotify(){return true;} void registerForNotify(notify_callback,bool=true,bool=true){}
  bool writeValue(uint8_t*,size_t,bool=false){return true;} };
class BLERemoteService { public: BLERemoteCharacteristic* getCharacteristic(const char*){return nullptr;} };
class BLEClient { public: bool connect(BLEAdvertisedDevice*){return false;} int disconnect(uint8_t=0x13){return 0;} bool isConnected(){return false;}
  BLERemoteService* getService(const char*){return nullptr;} };
class BLEDevice { public: static bool init(String =""){return true;} static BLEScan* getScan(){static BLEScan s; return &s;} static BLEClient* createClient(){return new BLEClient();} };
