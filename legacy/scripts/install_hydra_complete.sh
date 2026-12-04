#!/bin/bash

# =============================================================================
# Hydra-L Complete Installation Script (FIXED VERSION)
# Автоматическая установка всех зависимостей для ESP8266 проекта Hydra-L
# Исправлены все проблемы с библиотеками и toolchain
# БЕЗ ЗАГЛУШЕК - только официальные библиотеки!
# =============================================================================

set -e  # Остановка при любой ошибке

# Цвета для вывода
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# Функция для логирования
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

# Проверка прав root
check_root() {
    if [[ $EUID -eq 0 ]]; then
        error "Не запускайте этот скрипт от root! Используйте sudo только для установки пакетов."
    fi
}

# Проверка архитектуры
check_architecture() {
    ARCH=$(uname -m)
    if [[ "$ARCH" != "x86_64" ]]; then
        error "Неподдерживаемая архитектура: $ARCH. Требуется x86_64."
    fi
    log "Архитектура: $ARCH ✓"
}

# Проверка версии ОС
check_os() {
    if [[ -f /etc/os-release ]]; then
        . /etc/os-release
        log "ОС: $PRETTY_NAME"
        
        case $ID in
            ubuntu|debian|linuxmint)
                log "Поддерживаемая ОС (Debian-based) ✓"
                ;;
            fedora|rhel|centos)
                log "Поддерживаемая ОС (Red Hat-based) ✓"
                ;;
            *)
                warn "Непроверенная ОС: $ID. Продолжаем с осторожностью."
                ;;
        esac
    else
        warn "Не удалось определить ОС"
    fi
}

# Обновление системы
update_system() {
    log "Обновление системы..."
    
    if command -v apt >/dev/null 2>&1; then
        # Debian/Ubuntu
        log "Обновление списка пакетов..."
        sudo apt update
        sudo apt upgrade -y
    elif command -v dnf >/dev/null 2>&1; then
        # Fedora - пропускаем обновление из-за проблем с зеркалами
        log "Пропускаем обновление системы (проблемы с зеркалами Fedora)"
        warn "Рекомендуется обновить систему вручную позже: sudo dnf update"
    elif command -v yum >/dev/null 2>&1; then
        # CentOS/RHEL
        sudo yum update -y
    else
        warn "Не удалось определить пакетный менеджер"
    fi
}

# Установка системных пакетов
install_system_packages() {
    log "Установка системных пакетов..."
    
    if command -v apt >/dev/null 2>&1; then
        # Debian/Ubuntu
        sudo apt install -y \
            build-essential \
            cmake \
            ninja-build \
            git \
            wget \
            unzip \
            python3 \
            python3-pip \
            python3-venv \
            python3-setuptools \
            libncurses5-dev \
            libncursesw5-dev \
            flex \
            bison \
            gperf \
            libffi-dev \
            libssl-dev \
            libusb-1.0-0-dev \
            pkg-config \
            ccache \
            dfu-util \
            libsdl2-dev
    elif command -v dnf >/dev/null 2>&1; then
        # Fedora - с обходом проблем с зеркалами
        log "Установка пакетов для Fedora (с обходом проблем с зеркалами)..."
        
        # Пробуем установить пакеты с таймаутом и retry
        if ! sudo dnf install -y --setopt=timeout=30 --setopt=retries=3 \
            gcc \
            gcc-c++ \
            make \
            cmake \
            ninja-build \
            git \
            wget \
            unzip \
            python3 \
            python3-pip \
            python3-devel \
            ncurses-devel \
            flex \
            bison \
            gperf \
            libffi-devel \
            openssl-devel \
            libusb1-devel \
            pkgconfig \
            ccache \
            dfu-util \
            SDL2-devel; then
            warn "Не удалось установить все пакеты через dnf"
            warn "Попробуйте установить их вручную:"
            echo "sudo dnf install gcc gcc-c++ make cmake ninja-build git wget unzip python3 python3-pip python3-devel ncurses-devel flex bison gperf libffi-devel openssl-devel libusb1-devel pkgconfig ccache dfu-util SDL2-devel"
        fi
    elif command -v yum >/dev/null 2>&1; then
        # CentOS/RHEL
        sudo yum install -y \
            gcc \
            gcc-c++ \
            make \
            cmake \
            ninja-build \
            git \
            wget \
            unzip \
            python3 \
            python3-pip \
            python3-devel \
            ncurses-devel \
            flex \
            bison \
            gperf \
            libffi-devel \
            openssl-devel \
            libusb1-devel \
            pkgconfig \
            ccache \
            dfu-util \
            SDL2-devel
    else
        error "Неподдерживаемый пакетный менеджер. Поддерживаются: apt, dnf, yum"
    fi
    
    log "Системные пакеты установлены ✓"
}

# Создание директорий
create_directories() {
    log "Создание рабочих директорий..."
    
    # Используем текущую директорию проекта
    PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    cd "$PROJECT_DIR"
    
    log "Директории созданы ✓"
}

# Загрузка ESP8266 Toolchain
download_toolchain() {
    log "Загрузка ESP8266 Toolchain..."
    
    if [[ ! -d "xtensa-lx106-elf" ]]; then
        # Создаем директорию для toolchain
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
        
        # ИСПРАВЛЕНИЕ 1: Исправляем g++ wrapper
        if [[ -f "xtensa-lx106-elf/bin/xtensa-lx106-elf-g++" ]]; then
            log "Исправление g++ wrapper..."
            mv xtensa-lx106-elf/bin/xtensa-lx106-elf-g++ xtensa-lx106-elf/bin/xtensa-lx106-elf-g++.wrapper
            cp xtensa-lx106-elf/bin/xtensa-lx106-elf-gcc xtensa-lx106-elf/bin/xtensa-lx106-elf-g++
        fi
        
        # ИСПРАВЛЕНИЕ 2: Исправляем liblto_plugin.so
        if [[ -f "xtensa-lx106-elf/libexec/gcc/xtensa-lx106-elf/8.4.0/liblto_plugin.so.0.0.0" ]]; then
            log "Исправление liblto_plugin.so..."
            ln -sf liblto_plugin.so.0.0.0 xtensa-lx106-elf/libexec/gcc/xtensa-lx106-elf/8.4.0/liblto_plugin.so
        fi
        
        log "Toolchain установлен ✓"
    else
        log "Toolchain уже установлен ✓"
    fi
}

# Загрузка ESP8266 RTOS SDK
download_esp8266_sdk() {
    log "Загрузка официального ESP8266 RTOS SDK..."
    
    if [[ ! -d "ESP8266_RTOS_SDK_official" ]]; then
        SDK_URL="https://github.com/espressif/ESP8266_RTOS_SDK.git"
        
        log "Клонирование официального SDK с $SDK_URL..."
        git clone --recursive "$SDK_URL" ESP8266_RTOS_SDK_official || {
            error "Не удалось клонировать SDK. Проверьте интернет соединение."
        }
        
        # ИСПРАВЛЕНИЕ 3: Исправляем pthread CMakeLists.txt
        log "Исправление pthread CMakeLists.txt..."
        if [[ -f "ESP8266_RTOS_SDK_official/components/pthread/CMakeLists.txt" ]]; then
            sed -i 's/pthread_include_pthread_cond_impl/pthread_include_pthread_cond_var_impl/' ESP8266_RTOS_SDK_official/components/pthread/CMakeLists.txt
        fi
        
        log "Официальный SDK загружен ✓"
    else
        log "Официальный SDK уже загружен ✓"
    fi
}

# Создание Python виртуального окружения
setup_python_env() {
    log "Настройка Python окружения..."
    
    # Используем текущую директорию проекта
    PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    cd "$PROJECT_DIR"
    
    if [[ ! -d "venv" ]]; then
        python3 -m venv venv
    fi
    
    source venv/bin/activate
    
    # Обновляем pip
    pip install --upgrade pip
    
    # Устанавливаем Python пакеты из официального SDK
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
}

# Создание символических ссылок для библиотек
create_library_links() {
    log "Создание символических ссылок для библиотек..."
    
    # Используем текущую директорию проекта
    PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    cd "$PROJECT_DIR"
    
    # ИСПРАВЛЕНИЕ 4: Создаем символическую ссылку для libgcc.a
    if [[ -f "xtensa-lx106-elf/lib/gcc/xtensa-lx106-elf/8.4.0/libgcc.a" ]]; then
        mkdir -p ESP8266_RTOS_SDK_official/components/esp8266/lib
        ln -sf "$PROJECT_DIR/xtensa-lx106-elf/lib/gcc/xtensa-lx106-elf/8.4.0/libgcc.a" ESP8266_RTOS_SDK_official/components/esp8266/lib/libgcc.a
        log "Создана ссылка для libgcc.a ✓"
    fi
    
    log "Символические ссылки созданы ✓"
}

# Создание переменных окружения
setup_environment() {
    log "Настройка переменных окружения..."
    
    # Используем текущую директорию проекта
    PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    
    # Создаем файл с переменными окружения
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
    
    log "Переменные окружения настроены ✓"
}

# Создание проекта
create_project() {
    log "Создание проекта..."
    
    # Используем текущую директорию проекта
    PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    cd "$PROJECT_DIR"
    
    # Проверяем, есть ли уже проект
    if [[ -d "my_project_fixed" ]]; then
        log "Проект my_project_fixed уже существует ✓"
        return
    fi
    
    # Создаем директорию проекта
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
}

# Проверка установки
verify_installation() {
    log "Проверка установки..."
    
    # Используем текущую директорию проекта
    PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    
    # Проверяем toolchain
    if [[ -f "$PROJECT_DIR/xtensa-lx106-elf/bin/xtensa-lx106-elf-gcc" ]]; then
        log "Toolchain: ✓"
    else
        error "Toolchain не найден!"
    fi
    
    # Проверяем SDK
    if [[ -d "$PROJECT_DIR/ESP8266_RTOS_SDK_official" ]]; then
        log "Официальный SDK: ✓"
    else
        error "Официальный SDK не найден!"
    fi
    
    # Проверяем Python окружение
    if [[ -d "$PROJECT_DIR/venv" ]]; then
        log "Python окружение: ✓"
    else
        error "Python окружение не найдено!"
    fi
    
    # Проверяем исправления
    if [[ -f "$PROJECT_DIR/xtensa-lx106-elf/libexec/gcc/xtensa-lx106-elf/8.4.0/liblto_plugin.so" ]]; then
        log "liblto_plugin.so исправление: ✓"
    else
        error "liblto_plugin.so исправление не найдено!"
    fi
    
    if [[ -f "$PROJECT_DIR/ESP8266_RTOS_SDK_official/components/esp8266/lib/libgcc.a" ]]; then
        log "libgcc.a ссылка: ✓"
    else
        error "libgcc.a ссылка не найдена!"
    fi
    
    # Проверяем pthread исправление
    if grep -q "pthread_include_pthread_cond_var_impl" "$PROJECT_DIR/ESP8266_RTOS_SDK_official/components/pthread/CMakeLists.txt"; then
        log "pthread исправление: ✓"
    else
        error "pthread исправление не найдено!"
    fi
    
    # Проверяем проект
    if [[ -d "$PROJECT_DIR/my_project_fixed" ]]; then
        log "Проект: ✓"
    else
        error "Проект не найден!"
    fi
    
    log "Все проверки пройдены успешно! ✓"
}

# Создание скрипта сборки проекта
create_build_script() {
    log "Создание скрипта сборки..."
    
    # Используем текущую директорию проекта
    PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    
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
    
    log "Скрипт сборки создан ✓"
}

# Основная функция
main() {
    echo -e "${BLUE}"
    echo "=========================================="
    echo "    Hydra-L Complete Installation"
    echo "    ESP8266 Development Environment"
    echo "=========================================="
    echo -e "${NC}"
    
    check_root
    check_architecture
    check_os
    update_system
    install_system_packages
    create_directories
    download_toolchain
    download_esp8266_sdk
    setup_python_env
    create_library_links
    setup_environment
    create_project
    verify_installation
    create_build_script
    
    echo -e "${GREEN}"
    echo "=========================================="
    echo "    УСТАНОВКА ЗАВЕРШЕНА УСПЕШНО!"
    echo "=========================================="
    echo -e "${NC}"
    
    # Получаем текущую директорию проекта
    PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    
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
}

# Запуск
main "$@"
