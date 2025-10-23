// Простая тестовая прошивка для диагностики LCD дисплея
// Проверяет I2C адреса и отправляет простые тестовые данные

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_err.h"
#include "nvs_flash.h"
#include "driver/i2c.h"
#include "driver/gpio.h"

// Подключаем LCD
#include "lcd.h"

static const char *TAG = "LCD_SIMPLE_TEST";

// Определения для I2C (WeMos D1 Mini Pro - правильные пины)
#define I2C_MASTER_SCL_IO           5
#define I2C_MASTER_SDA_IO           4
#define I2C_MASTER_NUM              I2C_NUM_0
#define I2C_MASTER_FREQ_HZ          100000
#define I2C_MASTER_TIMEOUT_MS       1000

// Простая инициализация I2C
static esp_err_t i2c_master_init()
{
    int i2c_master_port = I2C_MASTER_NUM;
    
    ESP_LOGI(TAG, "Initializing I2C master on port %d", i2c_master_port);
    ESP_LOGI(TAG, "SDA: GPIO%d, SCL: GPIO%d", I2C_MASTER_SDA_IO, I2C_MASTER_SCL_IO);
    
    i2c_config_t conf = {0};
    conf.mode = I2C_MODE_MASTER;
    conf.sda_io_num = I2C_MASTER_SDA_IO;
    conf.sda_pullup_en = GPIO_PULLUP_ENABLE;
    conf.scl_io_num = I2C_MASTER_SCL_IO;
    conf.scl_pullup_en = GPIO_PULLUP_ENABLE;
    conf.clk_stretch_tick = 300;
    
    ESP_LOGI(TAG, "Installing I2C driver...");
    esp_err_t err = i2c_driver_install(i2c_master_port, conf.mode);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C driver install failed: %s", esp_err_to_name(err));
        return err;
    }
    
    ESP_LOGI(TAG, "Setting I2C parameters...");
    err = i2c_param_config(i2c_master_port, &conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C param config failed: %s", esp_err_to_name(err));
        return err;
    }
    
    ESP_LOGI(TAG, "I2C master initialization completed successfully");
    return ESP_OK;
}

// Функция для сканирования I2C адресов
static void i2c_scanner()
{
    ESP_LOGI(TAG, "Scanning I2C addresses...");
    
    for (uint8_t addr = 1; addr < 127; addr++) {
        i2c_cmd_handle_t cmd = i2c_cmd_link_create();
        i2c_master_start(cmd);
        i2c_master_write_byte(cmd, (addr << 1) | I2C_MASTER_WRITE, true);
        i2c_master_stop(cmd);
        
        esp_err_t ret = i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, 50 / portTICK_PERIOD_MS);
        i2c_cmd_link_delete(cmd);
        
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "Found I2C device at address 0x%02X", addr);
        }
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting LCD Simple Test Firmware");
    
    // Инициализация NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGI(TAG, "NVS partition was truncated and needs to be erased");
        ret = nvs_flash_erase();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "NVS erase failed: %s", esp_err_to_name(ret));
            return;
        }
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "NVS init failed: %s", esp_err_to_name(ret));
        return;
    }
    ESP_LOGI(TAG, "NVS initialized successfully");

    // Инициализация I2C
    ESP_LOGI(TAG, "Initializing I2C...");
    if (i2c_master_init() != ESP_OK) {
        ESP_LOGE(TAG, "I2C initialization failed");
        return;
    }
    ESP_LOGI(TAG, "I2C initialized successfully");

    // Сканируем I2C адреса
    i2c_scanner();

    // Инициализация LCD
    ESP_LOGI(TAG, "Initializing LCD...");
    if (lcd_init() != ESP_OK) {
        ESP_LOGE(TAG, "LCD initialization failed");
        return;
    }
    ESP_LOGI(TAG, "LCD initialized successfully");

    // Включаем подсветку
    lcd_backlight_on();
    vTaskDelay(pdMS_TO_TICKS(100));

    // Тестируем простые строки
    ESP_LOGI(TAG, "Testing simple strings...");
    
    while (1) {
        // Очищаем дисплей
        lcd_clear();
        vTaskDelay(pdMS_TO_TICKS(100));
        
        // Тест 1: Простые буквы
        ESP_LOGI(TAG, "Test 1: Simple letters");
        lcd_set_cursor(0, 0);
        lcd_print("HELLO");
        lcd_set_cursor(0, 1);
        lcd_print("WORLD");
        vTaskDelay(pdMS_TO_TICKS(3000));
        
        // Очищаем дисплей
        lcd_clear();
        vTaskDelay(pdMS_TO_TICKS(100));
        
        // Тест 2: Цифры
        ESP_LOGI(TAG, "Test 2: Numbers");
        lcd_set_cursor(0, 0);
        lcd_print("12345");
        lcd_set_cursor(0, 1);
        lcd_print("67890");
        vTaskDelay(pdMS_TO_TICKS(3000));
        
        // Очищаем дисплей
        lcd_clear();
        vTaskDelay(pdMS_TO_TICKS(100));
        
        // Тест 3: Одиночные символы
        ESP_LOGI(TAG, "Test 3: Single characters");
        lcd_set_cursor(0, 0);
        lcd_print("ABCD");
        lcd_set_cursor(0, 1);
        lcd_print("EFGH");
        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}

