// Минимальная тестовая прошивка для LCD дисплея
// Отправляет только один символ для проверки

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_err.h"
#include "nvs_flash.h"
#include "driver/i2c.h"
#include "driver/gpio.h"

static const char *TAG = "LCD_MINIMAL";

// Определения для I2C (WeMos D1 Mini Pro)
#define I2C_MASTER_SCL_IO           5
#define I2C_MASTER_SDA_IO           4
#define I2C_MASTER_NUM              I2C_NUM_0
#define I2C_MASTER_FREQ_HZ          100000
#define I2C_MASTER_TIMEOUT_MS       1000

// Адрес I2C для LCD 1602
#define LCD_ADDR 0x27
#define LCD_BACKLIGHT 0x08
#define LCD_ENABLE 0x04
#define LCD_COMMAND 0x00
#define LCD_DATA 0x01

// Простая инициализация I2C
static esp_err_t i2c_master_init()
{
    int i2c_master_port = I2C_MASTER_NUM;
    
    ESP_LOGI(TAG, "Initializing I2C master on port %d", i2c_master_port);
    
    i2c_config_t conf = {0};
    conf.mode = I2C_MODE_MASTER;
    conf.sda_io_num = I2C_MASTER_SDA_IO;
    conf.sda_pullup_en = GPIO_PULLUP_ENABLE;
    conf.scl_io_num = I2C_MASTER_SCL_IO;
    conf.scl_pullup_en = GPIO_PULLUP_ENABLE;
    conf.clk_stretch_tick = 300;
    
    esp_err_t err = i2c_driver_install(i2c_master_port, conf.mode);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C driver install failed: %s", esp_err_to_name(err));
        return err;
    }
    
    err = i2c_param_config(i2c_master_port, &conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C param config failed: %s", esp_err_to_name(err));
        return err;
    }
    
    ESP_LOGI(TAG, "I2C master initialization completed successfully");
    return ESP_OK;
}

// Простая отправка команды на LCD
static esp_err_t lcd_write_nibble(uint8_t nibble, uint8_t rs)
{
    uint8_t data = nibble | LCD_BACKLIGHT | rs;
    
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (LCD_ADDR << 1) | I2C_MASTER_WRITE, true);
    i2c_master_write_byte(cmd, data | LCD_ENABLE, true);
    i2c_master_write_byte(cmd, data & ~LCD_ENABLE, true);
    i2c_master_stop(cmd);
    
    esp_err_t ret = i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
    i2c_cmd_link_delete(cmd);
    
    return ret;
}

// Простая отправка байта на LCD
static esp_err_t lcd_write_byte(uint8_t byte, uint8_t rs)
{
    esp_err_t ret = lcd_write_nibble(byte >> 4, rs);
    if (ret != ESP_OK) return ret;
    
    ret = lcd_write_nibble(byte & 0x0F, rs);
    if (ret != ESP_OK) return ret;
    
    vTaskDelay(pdMS_TO_TICKS(1));
    return ESP_OK;
}

// Простая инициализация LCD
static esp_err_t lcd_init()
{
    ESP_LOGI(TAG, "Initializing LCD...");
    
    vTaskDelay(pdMS_TO_TICKS(50));
    
    // Инициализация LCD в 4-битном режиме
    lcd_write_nibble(0x03, LCD_COMMAND);
    vTaskDelay(pdMS_TO_TICKS(5));
    
    lcd_write_nibble(0x03, LCD_COMMAND);
    vTaskDelay(pdMS_TO_TICKS(1));
    
    lcd_write_nibble(0x03, LCD_COMMAND);
    vTaskDelay(pdMS_TO_TICKS(1));
    
    lcd_write_nibble(0x02, LCD_COMMAND);
    vTaskDelay(pdMS_TO_TICKS(1));
    
    // Настройка LCD
    lcd_write_byte(0x28, LCD_COMMAND); // 4-bit, 2-line, 5x8 font
    lcd_write_byte(0x0C, LCD_COMMAND); // Display on, cursor off
    lcd_write_byte(0x06, LCD_COMMAND); // Entry mode
    lcd_write_byte(0x01, LCD_COMMAND); // Clear display
    
    vTaskDelay(pdMS_TO_TICKS(2));
    
    ESP_LOGI(TAG, "LCD initialization completed");
    return ESP_OK;
}

// Простая отправка символа на LCD
static esp_err_t lcd_print_char(char c)
{
    ESP_LOGI(TAG, "Sending char: 0x%02X ('%c')", c, c);
    return lcd_write_byte(c, LCD_DATA);
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting LCD Minimal Test Firmware");
    
    // Инициализация NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NOT_FOUND) {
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
    if (i2c_master_init() != ESP_OK) {
        ESP_LOGE(TAG, "I2C initialization failed");
        return;
    }
    ESP_LOGI(TAG, "I2C initialized successfully");

    // Инициализация LCD
    if (lcd_init() != ESP_OK) {
        ESP_LOGE(TAG, "LCD initialization failed");
        return;
    }
    ESP_LOGI(TAG, "LCD initialized successfully");

    // Тестируем отправку одного символа
    ESP_LOGI(TAG, "Testing single character...");
    
    while (1) {
        // Отправляем символ 'A'
        lcd_print_char('A');
        vTaskDelay(pdMS_TO_TICKS(1000));
        
        // Отправляем символ 'B'
        lcd_print_char('B');
        vTaskDelay(pdMS_TO_TICKS(1000));
        
        // Отправляем символ 'C'
        lcd_print_char('C');
        vTaskDelay(pdMS_TO_TICKS(1000));
        
        // Отправляем символ 'D'
        lcd_print_char('D');
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

