#!/bin/bash

# Скрипт для запуска menuconfig

set -e

echo "═══════════════════════════════════════════════════════════"
echo "  Запуск menuconfig для Hydra-L"
echo "═══════════════════════════════════════════════════════════"
echo

# Настройка переменных окружения
if [ -z "$IDF_PATH" ]; then
    echo "Настройка IDF_PATH..."
    export IDF_PATH="/Users/dmitriy/Downloads/Telegram Desktop/hydra/ESP8266_RTOS_SDK"
fi

if [ -z "$(which xtensa-lx106-elf-gcc)" ]; then
    echo "Добавление toolchain в PATH..."
    export PATH="/Users/dmitriy/Downloads/Telegram Desktop/hydra/xtensa-lx106-elf/bin:$PATH"
fi

echo "IDF_PATH: $IDF_PATH"
echo "Toolchain: $(which xtensa-lx106-elf-gcc)"
echo

# Запуск menuconfig
echo "Запуск menuconfig..."
echo
echo "НАВИГАЦИЯ:"
echo "  ↑↓ - перемещение"
echo "  Enter - войти в меню"
echo "  Esc - выйти"
echo "  Space - выбрать"
echo "  / - поиск"
echo "  S - сохранить"
echo "  Q - выход"
echo
echo "ВАЖНЫЕ РАЗДЕЛЫ WiFi:"
echo "  Component config → ESP8266-specific → WiFi"
echo "  Component config → Wi-Fi"
echo
sleep 2

idf.py menuconfig







