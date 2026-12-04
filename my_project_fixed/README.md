# Hydra-L: прошивка под ESP8266 RTOS SDK

Метеостанция на Wemos D1 mini: датчик BME280, LCD 16×2 по I2C, две кнопки. Код — `main/main.c`,
драйверы — `components/bme280` и `components/lcd`.

## Сборка и прошивка (Linux x86-64)

Из корня репозитория:

```bash
./install.sh                 # один раз: зависимости и Python-окружение
source setup_env.sh          # IDF_PATH и компилятор в PATH (пути внутри поправь под свою папку)
cd my_project_fixed
./build.sh                   # полная пересборка
./flash.sh                   # прошивка; или: python3 $IDF_PATH/tools/idf.py -p /dev/ttyUSB0 flash monitor
```

`scripts/build.sh` перед каждой сборкой удаляет `sdkconfig` и создаёт его из `config/sdkconfig.defaults`
(Flash 4 MB, таблица разделов `partitions.csv`: nvs, phy, приложение 1 MB, spiffs ~2.9 MB).
Изменения из `idf.py menuconfig` переноси туда, иначе следующая сборка их сотрёт.

## Что делает прошивка

| Задача | Период | Что делает |
|---|---|---|
| `sensor_task` | 5 с | читает BME280, среднее по 5 замерам |
| `lcd_task` | 2 с | выводит экран по режиму: `0` — T/H и давление, `1` — две строки текста, `2` — IP |
| `server_task` | 60 с | отправляет JSON на `http://188.35.161.31/core/jsonadd.php` |
| `button_task` | — | кнопка GPIO12 переключает режим, GPIO13 — подсветку |

Wi-Fi работает только в режиме клиента. Имя устройства, Akey, сеть и пароль читаются из `/spiffs/config.txt`
(образец — `data/config.txt`, четыре строки), иначе берутся значения из `main.c`.

HTTP API на порту 80:

```bash
curl http://<ip>/getData                       # {"temperature":..,"humidity":..,"pressure":..,"rssi":..,"mac":"..","ip":".."}
curl -X POST http://<ip>/setMode -d 1          # режим экрана 0, 1 или 2
curl -X POST http://<ip>/setLCD  -d '1=Hello'     # строка 1 или 2 для режима 1, до 16 символов
curl -X POST http://<ip>/setLED  -d 1          # подсветка: 1 — вкл, иначе выкл
```

Подключение: I2C SDA — GPIO4 (D2), SCL — GPIO5 (D1); кнопки — GPIO12 (D6) и GPIO13 (D7).

## Что не работает

- Wi-Fi не находит точки доступа (`reason=201`), хотя Arduino-версия на том же железе подключается.
  Подробности — в `../Hydra-L_Report.txt`.
- Раздел SPIFFS есть (`partitions.csv`, 4 MB Flash, перенесено из проверочной сборки Codex 10.09.2026),
  но сборка не записывает в него `data/config.txt`: в этом SDK нет `spiffsgen`. При первом запуске раздел
  форматируется пустым, и прибор берёт настройки из `main.c`, пока `config.txt` не залить отдельно
  (например, образом `mkspiffs` по адресу `0x110000`).
- Константы `AP_SSID`, `AP_PASS` и `OTA_URL` объявлены, но не используются.

Журнал устройства можно читать скриптом `read_logs.py` (нужен `pyserial`).
