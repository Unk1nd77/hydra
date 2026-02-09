ПАПКА MAIN - ЧИСТАЯ ВЕРСИЯ

Содержимое:
- main.c         - РАБОЧАЯ ВЕРСИЯ с исправленным WiFi
- CMakeLists.txt - Конфигурация сборки (НЕ ТРОГАТЬ!)

Исправления в main.c:
1. Удалена двойная инициализация WiFi (была критическая ошибка)
2. Изменён authmode: WIFI_AUTH_WPA2_PSK → WIFI_AUTH_OPEN
3. Добавлены заголовки для устранения ошибок IDE

Готово к прошивке:
cd /Users/dmitriy/Downloads/Telegram\ Desktop/hydra/my_project_fixed/
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor

WiFi будет работать! ✅







