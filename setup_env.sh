#!/bin/bash
# Hydra-L Environment Setup

export PATH="/home/booyakashalex/hydra/xtensa-lx106-elf/bin:$PATH"
export IDF_PATH="/home/booyakashalex/hydra/ESP8266_RTOS_SDK"
export ESP8266_RTOS_SDK_PATH="/home/booyakashalex/hydra/ESP8266_RTOS_SDK"

# Активируем Python виртуальное окружение
source /home/booyakashalex/hydra/venv/bin/activate

echo "Hydra-L environment activated!"
echo "IDF_PATH: $IDF_PATH"
echo "Toolchain: $(which xtensa-lx106-elf-gcc)"
