# Smart Lock → Home Assistant через ESP32

Замок с отпечатком по Bluetooth не достаёт до компа. **ESP32** ставится рядом с замком, подключается к нему по BLE и по Wi‑Fi шлёт данные в **Home Assistant** через MQTT. Управление — только из HA.

**Схема:** замок (BLE) ↔ ESP32 (прошивка-мост) ↔ MQTT ↔ Home Assistant.

---

## Что в проекте

- **`firmware/`** — прошивка для ESP32 (PlatformIO):
  - подключение к замку по Tuya BLE;
  - публикация состояния замка и батареи в MQTT;
  - приём команд UNLOCK/LOCK из HA по MQTT;
  - MQTT Discovery — замок сам появляется в HA как `lock.smartlock`.

Никакого ESPHome и BLE Proxy — только эта прошивка и твой MQTT-брокер (часто уже есть в HA).

---

## Что нужно

1. **ESP32**, USB-кабель.
2. **Home Assistant** с включённым MQTT (добавить интеграцию «MQTT» или «Mosquitto broker»).
3. **Данные замка** для расшифровки BLE: MAC, device id, local key, uuid. Один раз вытаскиваются через [tuya-local-key-extractor](https://github.com/redphx/tuya-local-key-extractor) или Tuya IoT API.

---

## Как собрать и прошить

1. Установи [PlatformIO](https://platformio.org/install) (IDE или CLI).

2. **Создай `firmware/config.h`** — файл с твоими настройками (Wi‑Fi, MQTT, ключи замка). Его не выкладывают и никому не отдают — там пароли. Содержимое — как ниже; подставь свои данные:
   ```c
   #ifndef CONFIG_H
   #define CONFIG_H
   #define WIFI_SSID       "твой_wi-fi"
   #define WIFI_PASSWORD   "твой_пароль"
   #define MQTT_HOST       "192.168.1.100"
   #define MQTT_PORT       1883
   #define MQTT_USER       ""
   #define MQTT_PASSWORD   ""
   #define MQTT_TOPIC_PREFIX "smartlock"
   #define LOCK_MAC        "AA:BB:CC:DD:EE:FF"
   #define LOCK_UUID       "твой_uuid"
   #define LOCK_DEVICE_ID  "твой_device_id"
   #define LOCK_LOCAL_KEY  "твой_local_key"
   #endif
   ```

3. Собери и залей:
   ```bash
   cd firmware
   pio run -t upload
   ```

4. Поставь ESP32 рядом с замком (1–3 м). В Home Assistant: **Настройки → Устройства и службы → MQTT**. Должно появиться новое устройство с замком (если включён MQTT Discovery). Либо добавь замок вручную через MQTT Lock, топики указаны в коде (`smartlock/state`, `smartlock/set`).

---

## Зачем MAC, device id, local key, uuid? Разве не «подключаемся к Tuya»?

**Нет.** К облаку Tuya мы не подключаемся. Замок по железу говорит по протоколу Tuya BLE: при первой настройке в приложении с ним по Bluetooth был согласован ключ (local key). Все команды и ответы между замком и любым клиентом (телефон или наш ESP32) **шифруются этим ключом локально**. Device id, uuid и local key нужны только чтобы ESP32 мог **расшифровать** то, что шлёт замок, и **зашифровать** команды обратно. Никакой отправки данных на сервера Tuya нет.

## Как получить MAC, device id и local key замка

- **MAC** — в приложении Tuya/Smart Life (инфо об устройстве) или BLE-сканером на телефоне.
- **Device id и local key** — один раз вытащить через [tuya-local-key-extractor](https://github.com/redphx/tuya-local-key-extractor) или Tuya IoT API (аккаунт разработчика).

Без local key прошивка не сможет расшифровать BLE-трафик замка и он не будет реагировать на команды.

---

## Топики MQTT (префикс по умолчанию `smartlock`)

| Топик | Назначение |
|-------|------------|
| `smartlock/state` | Состояние: `LOCKED` / `UNLOCKED` |
| `smartlock/set` | Команды: `LOCK` / `UNLOCK` |
| `smartlock/battery` | Уровень батареи (0–3) |
| `smartlock/availability` | `online` / `offline` |

Префикс меняется в `config.h` (`MQTT_TOPIC_PREFIX`).

---

## Если замок другой модели (не «simple lock»)

Прошивка рассчитана на Tuya BLE «simple lock» (DP 6 — команда открыть, DP 47 — состояние, DP 9 — батарея). Если у тебя замок с отпечатком с другим набором Data Points, в коде нужно будет подставить свои DP и при необходимости использовать базовый класс `TuyaBLEDevice` вместо `TuyaBLESimpleLock`. Документация Tuya: [BLE Door Lock](https://developer.tuya.com/en/docs/iot/ble-doorlock-functions-introduction?id=K9n126a37alvp).

---

## Ссылки

- [ESP-TuyaBLE](https://github.com/andreasverhoeven/esp-tuyable) — библиотека для Tuya BLE на ESP32.
- [MQTT Lock в Home Assistant](https://www.home-assistant.io/integrations/lock.mqtt/).
- [tuya-local-key-extractor](https://github.com/redphx/tuya-local-key-extractor) — получение local key.
