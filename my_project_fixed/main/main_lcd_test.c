// Простая тестовая прошивка для LCD дисплея
// Отправляет только базовые ASCII символы

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_err.h"
#include "nvs_flash.h"

// Подключаем LCD
#include "lcd.h"

static const char *TAG = "LCD_TEST";

void app_main(void)
{
    ESP_LOGI(TAG, "Starting LCD Test Firmware");
    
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

    // Тестируем простые ASCII строки
    ESP_LOGI(TAG, "Testing simple ASCII strings...");
    
    while (1) {
        // Очищаем дисплей
        lcd_clear();
        vTaskDelay(pdMS_TO_TICKS(100));
        
        // Тест 1: Простые буквы
        ESP_LOGI(TAG, "Test 1: Simple letters");
        lcd_set_cursor(0, 0);
        lcd_print("HELLO WORLD");
        lcd_set_cursor(0, 1);
        lcd_print("LCD TEST OK");
        vTaskDelay(pdMS_TO_TICKS(3000));
        
        // Очищаем дисплей
        lcd_clear();
        vTaskDelay(pdMS_TO_TICKS(100));
        
        // Тест 2: Цифры
        ESP_LOGI(TAG, "Test 2: Numbers");
        lcd_set_cursor(0, 0);
        lcd_print("1234567890");
        lcd_set_cursor(0, 1);
        lcd_print("ABCDEFGHIJ");
        vTaskDelay(pdMS_TO_TICKS(3000));
        
        // Очищаем дисплей
        lcd_clear();
        vTaskDelay(pdMS_TO_TICKS(100));
        
        // Тест 3: Символы по одному
        ESP_LOGI(TAG, "Test 3: Single characters");
        lcd_set_cursor(0, 0);
        lcd_print("T=25C H=45%");
        lcd_set_cursor(0, 1);
        lcd_print("P=1013hPa");
        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}

