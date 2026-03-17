/**
 * ESP32 мост: Tuya BLE замок -> MQTT -> Home Assistant.
 * Подключается к замку по Bluetooth, публикует состояние и команды в MQTT.
 */

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <NimBLEDevice.h>
#include <esp_bt.h>
#include <esp_bt_main.h>
#include "../config.h"
#include "TuyaBLEDevice.h"
#include "TuyaBLESimpleLock.h"
#include "TuyaDeviceCredentials.h"
#include "TuyaBLEAdvertisedDeviceInfo.h"
#include <ArduinoJson.h>

// --- WiFi ---
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

// --- Lock (Tuya BLE). SimpleLock: DP 6 = unlock, DP 47 = locked state, DP 9 = battery ---
TuyaDeviceCredentials credentials(LOCK_UUID, LOCK_DEVICE_ID, LOCK_LOCAL_KEY);
std::shared_ptr<TuyaBLESimpleLock> lock;
bool lockConnected = false;
uint32_t lastLockReconnect = 0;
const uint32_t LOCK_RECONNECT_INTERVAL = 60000; // 1 min

// --- MQTT topics ---
#define MQTT_STATE_TOPIC   MQTT_TOPIC_PREFIX "/state"
#define MQTT_CMD_TOPIC     MQTT_TOPIC_PREFIX "/set"
#define MQTT_BATTERY_TOPIC MQTT_TOPIC_PREFIX "/battery"
#define MQTT_AVAIL_TOPIC   MQTT_TOPIC_PREFIX "/availability"
#define MQTT_DISCOVERY_PREFIX "homeassistant"

void publishLockState(bool locked) {
  if (mqtt.connected()) {
    mqtt.publish(MQTT_STATE_TOPIC, locked ? "LOCKED" : "UNLOCKED", true);
  }
}

void publishBattery(int level) {
  if (mqtt.connected()) {
    char buf[8];
    snprintf(buf, sizeof(buf), "%d", level);
    mqtt.publish(MQTT_BATTERY_TOPIC, buf, true);
  }
}

void publishAvailability(bool online) {
  if (mqtt.connected()) {
    mqtt.publish(MQTT_AVAIL_TOPIC, online ? "online" : "offline", true);
  }
}

void sendMQTTDiscovery() {
  if (!mqtt.connected()) return;
  const char* topic = MQTT_DISCOVERY_PREFIX "/lock/" MQTT_TOPIC_PREFIX "/config";
  StaticJsonDocument<512> doc;
  doc["name"] = "Smart Lock";
  doc["unique_id"] = "smartlock_ble_1";
  doc["state_topic"] = MQTT_STATE_TOPIC;
  doc["command_topic"] = MQTT_CMD_TOPIC;
  doc["availability_topic"] = MQTT_AVAIL_TOPIC;
  doc["payload_lock"] = "LOCK";
  doc["payload_unlock"] = "UNLOCK";
  doc["state_locked"] = "LOCKED";
  doc["state_unlocked"] = "UNLOCKED";
  doc["optimistic"] = false;
  doc["retain"] = true;
  char buf[512];
  serializeJson(doc, buf, sizeof(buf));
  mqtt.publish(topic, buf, true);
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  if (strcmp(topic, MQTT_CMD_TOPIC) != 0) return;
  if (length == 6 && memcmp(payload, "UNLOCK", 6) == 0 && lock && lock->isReady()) {
    lock->shortRangeUnlock(1, [](TuyaBLEDevice* dev) {
      publishLockState(false);
      if (dev) dev->disconnect();
    });
  } else if (length == 4 && memcmp(payload, "LOCK", 4) == 0 && lock && lock->isReady()) {
    lock->shortRangeLock(1, [](TuyaBLEDevice* dev) {
      publishLockState(true);
      if (dev) dev->disconnect();
    });
  }
}

void connectMQTT() {
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setBufferSize(512);
  mqtt.setCallback(mqttCallback);
  if (strlen(MQTT_USER) > 0) {
    mqtt.connect("smartlock-bridge", MQTT_USER, MQTT_PASSWORD);
  } else {
    mqtt.connect("smartlock-bridge");
  }
  if (mqtt.connected()) {
    mqtt.subscribe(MQTT_CMD_TOPIC);
    sendMQTTDiscovery();
    publishAvailability(true);
  }
}

void connectLock() {
  if (lock && lock->isConnected()) return;
  if (millis() - lastLockReconnect < LOCK_RECONNECT_INTERVAL) return;
  lastLockReconnect = millis();

  NimBLEAddress addr(LOCK_MAC);
  lock = std::make_shared<TuyaBLESimpleLock>(addr, credentials);
  lock->setOnReadyCallback([](TuyaBLEDevice* dev) {
    lockConnected = true;
    publishAvailability(true);
    publishLockState(lock->isLocked());
    int bat = lock->reportedValueDataPoint(9, 0);
    if (bat >= 0 && bat <= 3) publishBattery(bat);
    dev->requestDataPointsUpdate();
  });
  lock->setOnDisconnectedCallback([](TuyaBLEDevice*) {
    lockConnected = false;
  });
  lock->setOnReceivedDataPointCallback([](TuyaBLEDevice* dev, const TuyaDataPoint& dp) {
    if (dp.dp() == 47) publishLockState(!dp.boolean());
    if (dp.dp() == 9) publishBattery(dp.enumeration());
  });
  lock->connect();
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\nSmart Lock Bridge");

  // Важно: инициализируем BLE ДО Wi‑Fi, иначе на некоторых core 3.x
  // BT-контроллер оказывается уже в "неправильном" состоянии и NimBLE падает с INVALID_STATE.
  esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
  NimBLEDevice::init("");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi OK");
  connectMQTT();
  connectLock();
}

void loop() {
  if (!mqtt.connected()) {
    if (mqtt.connect("smartlock-bridge", MQTT_USER, MQTT_PASSWORD)) {
      mqtt.subscribe(MQTT_CMD_TOPIC);
      sendMQTTDiscovery();
      if (lockConnected) publishAvailability(true);
    }
  } else {
    mqtt.loop();
  }

  if (!lock || !lock->isConnected()) {
    connectLock();
  }

  delay(100);
}
