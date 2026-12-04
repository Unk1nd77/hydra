#!/bin/bash

# =============================================================================
# Hydra-L Minimal Installation Script
# Полностью обходит проблемы с репозиториями Fedora
# =============================================================================

set -e

# Цвета для вывода
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

log() {
    echo -e "${GREEN}[$(date +'%Y-%m-%d %H:%M:%S')] $1${NC}"
}

warn() {
    echo -e "${YELLOW}[WARNING] $1${NC}"
}

error() {
    echo -e "${RED}[ERROR] $1${NC}"
    exit 1
}

echo -e "${BLUE}"
echo "=========================================="
echo "    Hydra-L Minimal Installation"
echo "    Обход проблем с репозиториями Fedora"
echo "=========================================="
echo -e "${NC}"

# Проверка прав root
if [[ $EUID -eq 0 ]]; then
    error "Не запускайте этот скрипт от root! Используйте sudo только для установки пакетов."
fi

# Проверка архитектуры
ARCH=$(uname -m)
if [[ "$ARCH" != "x86_64" ]]; then
    error "Неподдерживаемая архитектура: $ARCH. Требуется x86_64."
fi
log "Архитектура: $ARCH ✓"

# Получаем текущую директорию проекта
PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$PROJECT_DIR"

# Пропускаем обновление системы полностью
log "Пропускаем обновление системы (проблемы с зеркалами Fedora)"
warn "Рекомендуется обновить систему вручную позже: sudo dnf update"

# Установка только критически важных пакетов
log "Установка критически важных пакетов..."

# Список критически важных пакетов
CRITICAL_PACKAGES=(
    "gcc"
    "gcc-c++"
    "make"
    "cmake"
    "git"
    "wget"
    "python3"
    "python3-pip"
)

# Устанавливаем только критически важные пакеты
for package in "${CRITICAL_PACKAGES[@]}"; do
    log "Проверка $package..."
    if rpm -q "$package" >/dev/null 2>&1; then
        log "$package уже установлен ✓"
    else
        log "Установка $package..."
        if sudo dnf install -y --setopt=timeout=30 --setopt=retries=1 --skip-broken "$package"; then
            log "$package установлен ✓"
        else
            warn "Не удалось установить $package"
            warn "Попробуйте установить вручную: sudo dnf install $package"
        fi
    fi
done

# Остальные пакеты устанавливаем опционально
log "Установка дополнительных пакетов (опционально)..."

OPTIONAL_PACKAGES=(
    "ninja-build"
    "unzip"
    "python3-devel"
    "ncurses-devel"
    "flex"
    "bison"
    "gperf"
    "libffi-devel"
    "openssl-devel"
    "libusb1-devel"
    "pkgconfig"
    "ccache"
    "dfu-util"
    "SDL2-devel"
)

for package in "${OPTIONAL_PACKAGES[@]}"; do
    log "Проверка $package..."
    if rpm -q "$package" >/dev/null 2>&1; then
        log "$package уже установлен ✓"
    else
        log "Попытка установки $package..."
        if sudo dnf install -y --setopt=timeout=30 --setopt=retries=1 --skip-broken "$package" 2>/dev/null; then
            log "$package установлен ✓"
        else
            warn "Не удалось установить $package (пропускаем)"
        fi
    fi
done

log "Установка системных пакетов завершена ✓"

# Загрузка ESP8266 Toolchain
log "Загрузка ESP8266 Toolchain..."

if [[ ! -d "xtensa-lx106-elf" ]]; then
    mkdir -p xtensa-lx106-elf
    
    # Проверяем доступность интернета
    if ! ping -c 1 github.com >/dev/null 2>&1; then
        error "Нет подключения к интернету. Проверьте соединение."
    fi
    
    # Используем правильный URL для toolchain версии 8.4.0
    TOOLCHAIN_URL="https://dl.espressif.com/dl/xtensa-lx106-elf-gcc8_4_0-esp-2020r3-linux-amd64.tar.gz"
    
    log "Загрузка toolchain с $TOOLCHAIN_URL..."
    if ! wget -O toolchain.tar.gz "$TOOLCHAIN_URL"; then
        # Fallback URL
        TOOLCHAIN_URL_FALLBACK="https://github.com/espressif/crosstool-NG/releases/download/xtensa-1.22.0/xtensa-lx106-elf-8.4.0.tar.gz"
        log "Пробуем альтернативный URL: $TOOLCHAIN_URL_FALLBACK"
        if ! wget -O toolchain.tar.gz "$TOOLCHAIN_URL_FALLBACK"; then
            error "Не удалось загрузить toolchain. Проверьте интернет соединение."
        fi
    fi
    
    log "Распаковка toolchain..."
    tar -xzf toolchain.tar.gz -C xtensa-lx106-elf --strip-components=1
    rm toolchain.tar.gz
    
    # Исправления
    if [[ -f "xtensa-lx106-elf/bin/xtensa-lx106-elf-g++" ]]; then
        log "Исправление g++ wrapper..."
        mv xtensa-lx106-elf/bin/xtensa-lx106-elf-g++ xtensa-lx106-elf/bin/xtensa-lx106-elf-g++.wrapper
        cp xtensa-lx106-elf/bin/xtensa-lx106-elf-gcc xtensa-lx106-elf/bin/xtensa-lx106-elf-g++
    fi
    
    if [[ -f "xtensa-lx106-elf/libexec/gcc/xtensa-lx106-elf/8.4.0/liblto_plugin.so.0.0.0" ]]; then
        log "Исправление liblto_plugin.so..."
        ln -sf liblto_plugin.so.0.0.0 xtensa-lx106-elf/libexec/gcc/xtensa-lx106-elf/8.4.0/liblto_plugin.so
    fi
    
    log "Toolchain установлен ✓"
else
    log "Toolchain уже установлен ✓"
fi

# Загрузка ESP8266 RTOS SDK
log "Загрузка официального ESP8266 RTOS SDK..."

if [[ ! -d "ESP8266_RTOS_SDK_official" ]]; then
    SDK_URL="https://github.com/espressif/ESP8266_RTOS_SDK.git"
    
    log "Клонирование официального SDK с $SDK_URL..."
    if ! git clone --recursive "$SDK_URL" ESP8266_RTOS_SDK_official; then
        error "Не удалось клонировать SDK. Проверьте интернет соединение."
    fi
    
    # Исправления
    if [[ -f "ESP8266_RTOS_SDK_official/components/pthread/CMakeLists.txt" ]]; then
        log "Исправление pthread CMakeLists.txt..."
        sed -i 's/pthread_include_pthread_cond_impl/pthread_include_pthread_cond_var_impl/' ESP8266_RTOS_SDK_official/components/pthread/CMakeLists.txt
    fi
    
    log "Официальный SDK загружен ✓"
else
    log "Официальный SDK уже загружен ✓"
fi

# Создание Python виртуального окружения
log "Настройка Python окружения..."

if [[ ! -d "venv" ]]; then
    python3 -m venv venv
fi

source venv/bin/activate

# Обновляем pip
pip install --upgrade pip

# Устанавливаем Python пакеты
if [[ -f "ESP8266_RTOS_SDK_official/requirements.txt" ]]; then
    log "Установка Python пакетов из официального SDK..."
    pip install -r ESP8266_RTOS_SDK_official/requirements.txt
else
    # Fallback пакеты
    pip install \
        pyyaml \
        click \
        pyparsing \
        pyelftools \
        cryptography \
        future \
        pycryptodome
fi

log "Python окружение настроено ✓"

# Создание символических ссылок для библиотек
log "Создание символических ссылок для библиотек..."

if [[ -f "xtensa-lx106-elf/lib/gcc/xtensa-lx106-elf/8.4.0/libgcc.a" ]]; then
    mkdir -p ESP8266_RTOS_SDK_official/components/esp8266/lib
    ln -sf "$PROJECT_DIR/xtensa-lx106-elf/lib/gcc/xtensa-lx106-elf/8.4.0/libgcc.a" ESP8266_RTOS_SDK_official/components/esp8266/lib/libgcc.a
    log "Создана ссылка для libgcc.a ✓"
fi

# Создание переменных окружения
log "Настройка переменных окружения..."

cat > "$PROJECT_DIR/setup_env.sh" << EOF
#!/bin/bash
# Hydra-L Environment Setup

export PATH="$PROJECT_DIR/xtensa-lx106-elf/bin:\$PATH"
export IDF_PATH="$PROJECT_DIR/ESP8266_RTOS_SDK_official"
export ESP8266_RTOS_SDK_PATH="$PROJECT_DIR/ESP8266_RTOS_SDK_official"

# Активируем Python виртуальное окружение
source $PROJECT_DIR/venv/bin/activate

echo "Hydra-L environment activated!"
echo "IDF_PATH: \$IDF_PATH"
echo "Toolchain: \$(which xtensa-lx106-elf-gcc)"
EOF

chmod +x "$PROJECT_DIR/setup_env.sh"

# Добавляем в .bashrc
if ! grep -q "Hydra-L" ~/.bashrc; then
    echo "" >> ~/.bashrc
    echo "# Hydra-L Environment" >> ~/.bashrc
    echo "source $PROJECT_DIR/setup_env.sh" >> ~/.bashrc
fi

# Создание проекта
log "Создание проекта..."

if [[ ! -d "my_project_fixed" ]]; then
    mkdir -p my_project_fixed
    
    # Создаем основные файлы проекта
    cat > my_project_fixed/CMakeLists.txt << 'EOF'
cmake_minimum_required(VERSION 3.5)

# Установка политик для совместимости с новыми версиями CMake
if(POLICY CMP0115)
    cmake_policy(SET CMP0115 OLD)
endif()
if(POLICY CMP0148)
    cmake_policy(SET CMP0148 OLD)
endif()

# Установка пути к ESP8266 RTOS SDK
set(IDF_PATH $ENV{IDF_PATH})
if(NOT IDF_PATH)
    set(IDF_PATH ${CMAKE_CURRENT_SOURCE_DIR}/../ESP8266_RTOS_SDK_official)
endif()

# Настройки для pthread поддержки
set(CONFIG_PTHREAD_TASK_STACK_SIZE_DEFAULT 2048)
set(CONFIG_PTHREAD_STACK_MIN 768)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(hydra_l)
EOF

    # Создаем директорию main
    mkdir -p my_project_fixed/main
    
    # Создаем основной файл
    cat > my_project_fixed/main/main.c << 'EOF'
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_log.h"

static const char *TAG = "hydra_l";

void app_main(void)
{
    ESP_LOGI(TAG, "Hydra-L firmware started successfully!");
    
    while (1) {
        ESP_LOGI(TAG, "System running...");
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
EOF

    # Создаем CMakeLists.txt для main
    cat > my_project_fixed/main/CMakeLists.txt << 'EOF'
idf_component_register(SRCS "main.c"
                    INCLUDE_DIRS ".")
EOF

    log "Проект создан ✓"
else
    log "Проект my_project_fixed уже существует ✓"
fi

# Создание скрипта сборки
log "Создание скрипта сборки..."

cat > "$PROJECT_DIR/build_hydra.sh" << EOF
#!/bin/bash

# Hydra-L Build Script
set -e

# Активируем окружение
source $PROJECT_DIR/setup_env.sh

# Переходим в директорию проекта
cd $PROJECT_DIR/my_project_fixed

echo "Building Hydra-L project..."

# Очищаем предыдущую сборку
idf.py fullclean

# Конфигурируем проект
idf.py menuconfig

# Собираем проект
idf.py build

echo "Build completed successfully!"
echo "Firmware: build/hydra-l.bin"
EOF

chmod +x "$PROJECT_DIR/build_hydra.sh"

# Проверка установки
log "Проверка установки..."

if [[ -f "$PROJECT_DIR/xtensa-lx106-elf/bin/xtensa-lx106-elf-gcc" ]]; then
    log "Toolchain: ✓"
else
    error "Toolchain не найден!"
fi

if [[ -d "$PROJECT_DIR/ESP8266_RTOS_SDK_official" ]]; then
    log "Официальный SDK: ✓"
else
    error "Официальный SDK не найден!"
fi

if [[ -d "$PROJECT_DIR/venv" ]]; then
    log "Python окружение: ✓"
else
    error "Python окружение не найдено!"
fi

if [[ -d "$PROJECT_DIR/my_project_fixed" ]]; then
    log "Проект: ✓"
else
    error "Проект не найден!"
fi

echo -e "${GREEN}"
echo "=========================================="
echo "    УСТАНОВКА ЗАВЕРШЕНА УСПЕШНО!"
echo "=========================================="
echo -e "${NC}"

echo -e "${YELLOW}Следующие шаги:${NC}"
echo "1. Перезагрузите терминал или выполните: source ~/.bashrc"
echo "2. Перейдите в директорию проекта: cd $PROJECT_DIR/my_project_fixed"
echo "3. Запустите сборку: $PROJECT_DIR/build_hydra.sh"
echo "4. Или используйте команды:"
echo "   - idf.py menuconfig  # для конфигурации"
echo "   - idf.py build       # для сборки"
echo "   - idf.py flash       # для прошивки"

echo -e "${BLUE}Переменные окружения:${NC}"
echo "IDF_PATH: $PROJECT_DIR/ESP8266_RTOS_SDK_official"
echo "Toolchain: $PROJECT_DIR/xtensa-lx106-elf/bin"
echo "Python venv: $PROJECT_DIR/venv"

echo -e "${GREEN}Исправления применены:${NC}"
echo "✓ Исправлен g++ wrapper"
echo "✓ Исправлен liblto_plugin.so"
echo "✓ Создана ссылка на libgcc.a"
echo "✓ Исправлен pthread CMakeLists.txt"
echo "✓ Используется официальный SDK без заглушек"
echo "✓ Полный обход проблем с репозиториями Fedora"

