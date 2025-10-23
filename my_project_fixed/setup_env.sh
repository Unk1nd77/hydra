#!/bin/bash

# Скрипт для настройки окружения ESP8266 RTOS SDK

# Установка переменных окружения
export IDF_PATH="/home/booyakashalex/hydra/ESP8266_RTOS_SDK_official"
export PATH="/home/booyakashalex/hydra/xtensa-lx106-elf/bin:$PATH"

# Проверка установки toolchain
if ! command -v xtensa-lx106-elf-gcc &> /dev/null; then
    echo "Ошибка: xtensa-lx106-elf-gcc не найден в PATH"
    echo "Убедитесь, что toolchain установлен в /home/booyakashalex/hydra/xtensa-lx106-elf/"
    exit 1
fi

# Проверка IDF_PATH
if [ ! -d "$IDF_PATH" ]; then
    echo "Ошибка: ESP8266 RTOS SDK не найден в $IDF_PATH"
    exit 1
fi

echo "Окружение настроено успешно:"
echo "IDF_PATH: $IDF_PATH"
echo "Toolchain: $(which xtensa-lx106-elf-gcc)"

# Добавляем путь к Python скриптам ESP-IDF
export PATH="$IDF_PATH/tools:$PATH"

echo "Готово к сборке проекта!"



