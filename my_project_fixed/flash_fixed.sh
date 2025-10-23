#!/bin/bash

# Скрипт для прошивки ESP8266 с исправленными настройками

# Настройка окружения
source ./setup_env.sh

# Определение порта
PORT="/dev/ttyACM0"
if [ ! -e "$PORT" ]; then
    PORT="/dev/ttyUSB0"
fi

if [ ! -e "$PORT" ]; then
    echo "Ошибка: Не найден порт для ESP8266"
    echo "Проверьте подключение устройства"
    exit 1
fi

echo "Используется порт: $PORT"

# Очистка предыдущей сборки
echo "Очистка предыдущей сборки..."
idf.py fullclean

# Сборка проекта
echo "Сборка проекта..."
idf.py build

if [ $? -ne 0 ]; then
    echo "Ошибка сборки проекта"
    exit 1
fi

# Прошивка с правильными настройками
echo "Прошивка устройства..."
idf.py -p "$PORT" -b 115200 flash

if [ $? -ne 0 ]; then
    echo "Ошибка прошивки"
    exit 1
fi

# Запуск монитора с правильными настройками
echo "Запуск монитора (Ctrl+C для выхода)..."
idf.py -p "$PORT" -b 115200 monitor --print_filter="*:INFO"



