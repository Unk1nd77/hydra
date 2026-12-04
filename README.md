# Hydra-L

Прошивка комнатной метеостанции Hydra-L (ESP8266, плата Wemos D1 mini; датчик BME280, LCD 16×2, две кнопки).
Исходная прошивка для Arduino переписана на C под ESP8266 RTOS SDK с FreeRTOS: отдельные задачи для датчика,
дисплея, кнопок и отправки данных; HTTP API `/getData`, `/setMode`, `/setLCD`, `/setLED`; настройки из SPIFFS.
Сборка — на Linux x86-64 компилятором из этого репозитория.

## Что где лежит

| Папка или файл | Что это |
|---|---|
| `my_project_fixed/` | **рабочая прошивка**: `main/main.c` (итог 07.11.2025), драйверы `components/bme280` и `components/lcd`, `sdkconfig`, сборка и прошивка |
| `my_project_fixed/main/*_test.c`, `main_wifi_fixed.c` | тестовые прошивки и промежуточные варианты Wi-Fi |
| `my_project_fixed/*.txt`, `*.md` | записки об исправлениях Wi-Fi, menuconfig, пересборке |
| `ESP8266_RTOS_SDK/` | ESP8266 RTOS SDK с собранными библиотеками — **не трогать** |
| `xtensa-lx106-elf/` | компилятор GCC 8.4.0 для Linux x86-64 — **не трогать** |
| `install.sh`, `setup_env.sh` | установка окружения и переменные `IDF_PATH`, `PATH` |
| `README.txt`, `CLEANUP_SUMMARY.txt` | итоговая инструкция и опись папки после уборки 05.11.2025 |
| `Hydra-L_Report.txt` | отчёт о переносе с Arduino на RTOS: архитектура, сборка, известная проблема Wi-Fi |
| `legacy/arduino/` | исходная прошивка для Arduino (`localServer.ino`, 2020–2021), веб-страница, пример настроек |
| `legacy/esp-v1/` | первая версия под SDK (до переписывания в v2.0) |
| `legacy/scripts/`, `legacy/docs/` | прежние скрипты установки и сборки, руководства, журнал ошибок |

## Сборка и прошивка (Linux)

```bash
./install.sh                 # один раз: зависимости и Python-окружение
source setup_env.sh          # IDF_PATH и компилятор в PATH (пути внутри поправь под свою папку)
cd my_project_fixed
./build.sh                   # сборка
./flash.sh                   # прошивка, или: idf.py -p /dev/ttyUSB0 flash monitor
```

Настройки устройства — `my_project_fixed/data/config.txt`, четыре строки: имя устройства, Akey, имя сети Wi-Fi,
пароль. В репозитории пароль и Akey заменены заглушками `YOUR_WIFI_PASSWORD` и `YOUR_AKEY`; в `main.c` значения
по умолчанию — тоже заглушки.

## Известная проблема

Под RTOS SDK устройство не находит точки доступа (`reason=201`), хотя Arduino-версия на том же железе работает.
Что пробовали и почему считают дефектом драйвера — в `Hydra-L_Report.txt` и `my_project_fixed/WIFI_DEBUG_ANALYSIS.md`.

## История

- 12–18.09.2025 — прошивка v2.0 (этот репозиторий, бывший `hydra-l-esp8266`).
- 18–30.09.2025 — вся рабочая папка с SDK и компилятором лежала в отдельном репозитории `hydra`
  (теперь `hydra-old`, оставлен как есть).
- до 23.10.2025 — доводка сборки на Linux; 06–07.11.2025 — исправления Wi-Fi в Cursor (каждая версия `main.c` —
  отдельный коммит); до 09.02.2026 — отчёт и инструкции.
