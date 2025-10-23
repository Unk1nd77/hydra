#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/i2c.h"
#include "lcd.h"

static const char *TAG = "LCD_TEST";

// Определения для I2C (WeMos D1 Mini)
#define I2C_MASTER_SCL_IO           2
#define I2C_MASTER_SDA_IO           14
#define I2C_MASTER_NUM              I2C_NUM_0
#define I2C_MASTER_TX_BUF_DISABLE   0
#define I2C_MASTER_RX_BUF_DISABLE   0
#define I2C_MASTER_FREQ_HZ          100000
#define I2C_MASTER_TIMEOUT_MS       1000

static esp_err_t i2c_master_init(void)
{
    ESP_LOGI(TAG, "Initializing I2C master");
    
    i2c_config_t conf = {0};
    conf.mode = I2C_MODE_MASTER;
    conf.sda_io_num = I2C_MASTER_SDA_IO;
    conf.sda_pullup_en = GPIO_PULLUP_ENABLE;
    conf.scl_io_num = I2C_MASTER_SCL_IO;
    conf.scl_pullup_en = GPIO_PULLUP_ENABLE;
    conf.master.clk_speed = I2C_MASTER_FREQ_HZ;
    
    esp_err_t err = i2c_param_config(I2C_MASTER_NUM, &conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C param config failed: %s", esp_err_to_name(err));
        return err;
    }
    
    err = i2c_driver_install(I2C_MASTER_NUM, conf.mode, I2C_MASTER_RX_BUF_DISABLE, I2C_MASTER_TX_BUF_DISABLE, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C driver install failed: %s", esp_err_to_name(err));
        return err;
    }
    
    ESP_LOGI(TAG, "I2C master initialized successfully");
    return ESP_OK;
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting LCD test");
    
    // Инициализация I2C
    esp_err_t ret = i2c_master_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C initialization failed: %s", esp_err_to_name(ret));
        return;
    }
    
    // Инициализация LCD
    ESP_LOGI(TAG, "Initializing LCD");
    ret = lcd_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LCD initialization failed: %s", esp_err_to_name(ret));
        return;
    }
    
    ESP_LOGI(TAG, "LCD initialized successfully");
    
    // Тест 1: Очистка экрана
    ESP_LOGI(TAG, "Test 1: Clearing display");
    ret = lcd_clear();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LCD clear failed: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "LCD clear successful");
    }
    
    vTaskDelay(pdMS_TO_TICKS(1000));
    
    // Тест 2: Печать текста
    ESP_LOGI(TAG, "Test 2: Printing text");
    ret = lcd_set_cursor(0, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LCD set cursor failed: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "LCD set cursor successful");
    }
    
    ret = lcd_print("Hydra-L v2.0");
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LCD print failed: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "LCD print successful");
    }
    
    vTaskDelay(pdMS_TO_TICKS(1000));
    
    // Тест 3: Вторая строка
    ESP_LOGI(TAG, "Test 3: Second line");
    ret = lcd_set_cursor(0, 1);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LCD set cursor 2 failed: %s", esp_err_to_name(ret));
    }
    
    ret = lcd_print("Starting...");
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LCD print 2 failed: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "LCD print 2 successful");
    }
    
    vTaskDelay(pdMS_TO_TICKS(1000));
    
    // Тест 4: Обновление каждые 2 секунды
    ESP_LOGI(TAG, "Test 4: Continuous updates");
    int counter = 0;
    char buf[32];
    
    while (1) {
        counter++;
        
        ESP_LOGI(TAG, "Update %d", counter);
        
        lcd_clear();
        lcd_set_cursor(0, 0);
        snprintf(buf, sizeof(buf), "Test %d", counter);
        lcd_print(buf);
        
        lcd_set_cursor(0, 1);
        snprintf(buf, sizeof(buf), "Time: %d", counter);
        lcd_print(buf);
        
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}


