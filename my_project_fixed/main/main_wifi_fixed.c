#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_http_server.h"
#include "driver/i2c.h"
#include "driver/gpio.h"
#include "bme280.h"
#include "lcd.h"
#include "tcpip_adapter.h"
#include "esp_spiffs.h"
#include "esp_http_client.h"
#include "cJSON.h"
#include "esp_ota_ops.h"
#include "sdkconfig.h"
#include <sys/param.h>

// Определения для I2C (WeMos D1 Mini Pro - правильные пины!)
#define I2C_MASTER_SCL_IO           5
#define I2C_MASTER_SDA_IO           4
#define I2C_MASTER_NUM              I2C_NUM_0
#define I2C_MASTER_TX_BUF_DISABLE   0
#define I2C_MASTER_RX_BUF_DISABLE   0
#define I2C_MASTER_FREQ_HZ          100000
#define I2C_MASTER_TIMEOUT_MS       1000

// Определения для WiFi
#define WIFI_SSID      "rt451"
#define WIFI_PASS      "YOUR_WIFI_PASSWORD"
#define MAXIMUM_RETRY  5
#define AP_SSID        "Hydra-L"
#define AP_PASS        "12345678"
#define AP_MAX_CONN    4

// Определения для OTA
#define OTA_URL        "http://188.35.161.31/firmware/hydra-l.bin"
#define OTA_TIMEOUT_MS 30000

// Определения для кнопок
#define BUTTON_1_GPIO     12
#define BUTTON_2_GPIO     13
#define DEBOUNCE_TIME_MS  50

// Глобальные переменные
static const char *TAG = "ESP8266_RTOS";
static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

static int s_retry_num = 0;

// Структуры для хранения данных
typedef struct {
    float temperature;
    float humidity;
    float pressure;
} sensor_data_t;

static sensor_data_t sensor_data = {0};

// Глобальные переменные
static char lcd_string1[17] = {0};
static char lcd_string2[17] = {0};
static char lcd_mode = '0';
static bool lcd_backlight = true;
static char device_name[32] = {0};
static char akey[32] = {0};
static char wifi_name[64] = {0};
static char wifi_pass[64] = {0};

// Глобальные переменные для сетевой информации
static char current_ip[16] = "0.0.0.0";
static char current_mac[18] = "00:00:00:00:00:00";
static int current_rssi = 0;

// Структура для усреднения показаний
#define SENSOR_AVG_COUNT 5
typedef struct {
    float values[SENSOR_AVG_COUNT];
    int index;
    int count;
} sensor_avg_t;

static sensor_avg_t temp_avg = {0};
static sensor_avg_t hum_avg = {0};
static sensor_avg_t press_avg = {0};

// Структура для хранения состояния кнопок
typedef struct {
    uint32_t last_press_time;
    bool is_pressed;
} button_state_t;

static button_state_t button1_state = {0};
static button_state_t button2_state = {0};

// Функция для обновления скользящего среднего
static float update_average(sensor_avg_t *avg, float new_value) {
    avg->values[avg->index] = new_value;
    avg->index = (avg->index + 1) % SENSOR_AVG_COUNT;
    if (avg->count < SENSOR_AVG_COUNT) avg->count++;
    
    float sum = 0;
    for (int i = 0; i < avg->count; i++) {
        sum += avg->values[i];
    }
    return sum / avg->count;
}

// Инициализация I2C
static esp_err_t i2c_master_init()
{
    ESP_LOGI(TAG, "Initializing I2C...");
    
    int i2c_master_port = I2C_MASTER_NUM;
    i2c_config_t conf = {0}; // Инициализация структуры нулями
    conf.mode = I2C_MODE_MASTER;
    conf.sda_io_num = I2C_MASTER_SDA_IO;
    conf.sda_pullup_en = GPIO_PULLUP_ENABLE;
    conf.scl_io_num = I2C_MASTER_SCL_IO;
    conf.scl_pullup_en = GPIO_PULLUP_ENABLE;
    conf.clk_stretch_tick = 300; // 300 ticks, Clock stretch is about 210us
    
    ESP_LOGI(TAG, "I2C config: SDA=%d, SCL=%d", conf.sda_io_num, conf.scl_io_num);
    
    // ВАЖНО: Сначала устанавливаем драйвер, потом конфигурируем!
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
    
    ESP_LOGI(TAG, "I2C initialized successfully");
    return ESP_OK;
}

// Обработчик событий WiFi
static void event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        ESP_LOGI(TAG, "WiFi station started");
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t* disconnected = (wifi_event_sta_disconnected_t*) event_data;
        ESP_LOGI(TAG, "WiFi disconnected: reason=%d, ssid='%s'", disconnected->reason, disconnected->ssid);
        
        // Детальная диагностика причин отключения
        switch(disconnected->reason) {
            case 201:
                ESP_LOGE(TAG, "REASON_NO_AP_FOUND: Access point not found");
                ESP_LOGE(TAG, "Possible causes: Wrong SSID, AP not in range, antenna problem");
                break;
            case 202:
                ESP_LOGE(TAG, "REASON_AUTH_FAIL: Authentication failed");
                ESP_LOGE(TAG, "Possible causes: Wrong password, unsupported auth mode");
                break;
            case 203:
                ESP_LOGE(TAG, "REASON_ASSOC_FAIL: Association failed");
                ESP_LOGE(TAG, "Possible causes: AP overloaded, channel conflict");
                break;
            case 204:
                ESP_LOGE(TAG, "REASON_HANDSHAKE_TIMEOUT: Handshake timeout");
                ESP_LOGE(TAG, "Possible causes: Weak signal, interference");
                break;
            default:
                ESP_LOGE(TAG, "Unknown disconnect reason: %d", disconnected->reason);
                break;
        }
        
        if (s_retry_num < MAXIMUM_RETRY) {
            esp_wifi_connect();
            s_retry_num++;
            ESP_LOGI(TAG, "retry to connect to the AP (attempt %d/%d)", s_retry_num, MAXIMUM_RETRY);
        } else {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
            ESP_LOGE(TAG, "Max retry attempts reached, giving up");
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "got ip:" IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        
        // Получаем сетевую информацию
        uint8_t mac[6];
        esp_wifi_get_mac(WIFI_IF_STA, mac);
        snprintf(current_mac, sizeof(current_mac), "%02x:%02x:%02x:%02x:%02x:%02x",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        
        tcpip_adapter_ip_info_t ip_info;
        if (tcpip_adapter_get_ip_info(TCPIP_ADAPTER_IF_STA, &ip_info) == ESP_OK) {
            snprintf(current_ip, sizeof(current_ip), IPSTR, IP2STR(&ip_info.ip));
        }
        
        wifi_ap_record_t ap_info;
        if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
            current_rssi = ap_info.rssi;
        }
    }
}

// Обработчик для получения данных
static esp_err_t data_handler(httpd_req_t *req)
{
    char buf[256];
    snprintf(buf, sizeof(buf),
             "{\"temperature\":%.1f,\"humidity\":%.1f,\"pressure\":%.1f,\"rssi\":%d,\"mac\":\"%s\",\"ip\":\"%s\"}",
             sensor_data.temperature, sensor_data.humidity, sensor_data.pressure,
             current_rssi, current_mac, current_ip);
    
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, buf, strlen(buf));
    return ESP_OK;
}

// Функция отправки данных на сервер
static void send_data_to_server(void)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *system = cJSON_CreateObject();
    cJSON *bme280 = cJSON_CreateObject();
    
    cJSON_AddStringToObject(system, "Akey", akey);
    cJSON_AddStringToObject(system, "Serial", device_name);
    cJSON_AddStringToObject(system, "Version", "2024-03-20");
    cJSON_AddNumberToObject(system, "RSSI", current_rssi);
    cJSON_AddStringToObject(system, "MAC", current_mac);
    cJSON_AddStringToObject(system, "IP", current_ip);
    
    cJSON_AddNumberToObject(bme280, "temp", sensor_data.temperature);
    cJSON_AddNumberToObject(bme280, "humidity", sensor_data.humidity);
    cJSON_AddNumberToObject(bme280, "pressure", sensor_data.pressure);
    
    cJSON_AddItemToObject(root, "system", system);
    cJSON_AddItemToObject(root, "BME280", bme280);
    
    char *json_str = cJSON_Print(root);
    cJSON_Delete(root);
    
    esp_http_client_config_t config = {
        .url = "http://188.35.161.31/core/jsonadd.php",
        .method = HTTP_METHOD_POST,
        .timeout_ms = 10000,
    };
    
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client) {
        esp_http_client_set_post_field(client, json_str, strlen(json_str));
        esp_http_client_set_header(client, "Content-Type", "application/json");
        
        esp_err_t err = esp_http_client_perform(client);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "Data sent successfully");
        } else {
            ESP_LOGE(TAG, "HTTP POST request failed: %s", esp_err_to_name(err));
        }
        
        esp_http_client_cleanup(client);
    }
    
    free(json_str);
}

// Загрузка конфигурации
static esp_err_t load_config(void)
{
    FILE *f = fopen("/spiffs/config.txt", "r");
    if (f == NULL) {
        ESP_LOGW(TAG, "Config file not found, using defaults");
        strcpy(device_name, "Hydra-L-001");
        strcpy(akey, "default_key");
        strcpy(wifi_name, "rt451");
        strcpy(wifi_pass, "YOUR_WIFI_PASSWORD");
        return ESP_OK;
    }
    
    char line[128];
    
    // Читаем whoami (имя устройства)
    if (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        strncpy(device_name, line, sizeof(device_name) - 1);
        ESP_LOGI(TAG, "Device name: %s", device_name);
    }
    
    // Читаем Akey
    if (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        strncpy(akey, line, sizeof(akey) - 1);
        ESP_LOGI(TAG, "Akey: %s", akey);
    }
    
    // Читаем wifi_name
    if (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        strncpy(wifi_name, line, sizeof(wifi_name) - 1);
        ESP_LOGI(TAG, "WiFi name: %s", wifi_name);
    }
    
    // Читаем wifi_pass
    if (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        strncpy(wifi_pass, line, sizeof(wifi_pass) - 1);
        ESP_LOGI(TAG, "WiFi password: %s", wifi_pass);
    }
    
    fclose(f);
    ESP_LOGI(TAG, "Configuration loaded successfully");
    return ESP_OK;
}

// Обработчики HTTP
static esp_err_t set_mode_handler(httpd_req_t *req)
{
    char buf[10];
    int ret = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (ret <= 0) {
        return ESP_FAIL;
    }
    buf[ret] = '\0';
    
    lcd_mode = buf[0];
    
    httpd_resp_send(req, "OK", 2);
    return ESP_OK;
}

static esp_err_t set_lcd_handler(httpd_req_t *req)
{
    char buf[100];
    int ret = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (ret <= 0) {
        return ESP_FAIL;
    }
    buf[ret] = '\0';
    
    char *num = strtok(buf, "=");
    char *str = strtok(NULL, "=");
    
    if (num && str) {
        if (strcmp(num, "1") == 0) {
            strncpy(lcd_string1, str, 16);
            lcd_string1[16] = '\0';
        } else if (strcmp(num, "2") == 0) {
            strncpy(lcd_string2, str, 16);
            lcd_string2[16] = '\0';
        }
    }
    
    httpd_resp_send(req, "OK", 2);
    return ESP_OK;
}

static esp_err_t set_led_handler(httpd_req_t *req)
{
    char buf[10];
    int ret = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (ret <= 0) {
        return ESP_FAIL;
    }
    buf[ret] = '\0';
    
    if (strcmp(buf, "1") == 0) {
        lcd_backlight = true;
        lcd_backlight_on();
    } else {
        lcd_backlight = false;
        lcd_backlight_off();
    }
    
    httpd_resp_send(req, "OK", 2);
    return ESP_OK;
}

// Запуск веб-сервера
static httpd_handle_t start_webserver(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 8;

    if (httpd_start(&server, &config) == ESP_OK) {
        httpd_uri_t data = {
            .uri       = "/getData",
            .method    = HTTP_GET,
            .handler   = data_handler,
            .user_ctx  = NULL
        };
        
        httpd_uri_t set_mode = {
            .uri       = "/setMode",
            .method    = HTTP_POST,
            .handler   = set_mode_handler,
            .user_ctx  = NULL
        };
        
        httpd_uri_t set_lcd = {
            .uri       = "/setLCD",
            .method    = HTTP_POST,
            .handler   = set_lcd_handler,
            .user_ctx  = NULL
        };
        
        httpd_uri_t set_led = {
            .uri       = "/setLED",
            .method    = HTTP_POST,
            .handler   = set_led_handler,
            .user_ctx  = NULL
        };
        
        httpd_register_uri_handler(server, &data);
        httpd_register_uri_handler(server, &set_mode);
        httpd_register_uri_handler(server, &set_lcd);
        httpd_register_uri_handler(server, &set_led);
        
        return server;
    }

    ESP_LOGE(TAG, "Error starting server!");
    return NULL;
}

// Задача чтения сенсоров
static void sensor_task(void *pvParameters)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(5000);
    
    while (1) {
        float temp, hum, press;
        esp_err_t ret = bme280_read(&temp, &hum, &press);
        if (ret == ESP_OK) {
            sensor_data.temperature = update_average(&temp_avg, temp);
            sensor_data.humidity = update_average(&hum_avg, hum);
            sensor_data.pressure = update_average(&press_avg, press);
            
            ESP_LOGI(TAG, "T=%.1f°C, H=%.1f%%, P=%.1fhPa", 
                     sensor_data.temperature, sensor_data.humidity, sensor_data.pressure);
        } else {
            ESP_LOGW(TAG, "BME280 read failed: %s", esp_err_to_name(ret));
            // Устанавливаем значения по умолчанию
            sensor_data.temperature = 0.0;
            sensor_data.humidity = 0.0;
            sensor_data.pressure = 0.0;
        }
        
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

// Задача обновления LCD
static void lcd_task(void *pvParameters)
{
    char buf[32];
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(2000);
    
    ESP_LOGI(TAG, "LCD task started");
    
    // Принудительная инициализация LCD в задаче
    ESP_LOGI(TAG, "LCD task: attempting LCD initialization");
    esp_err_t lcd_ret = lcd_init();
    if (lcd_ret != ESP_OK) {
        ESP_LOGE(TAG, "LCD task: LCD initialization failed: %s", esp_err_to_name(lcd_ret));
    } else {
        ESP_LOGI(TAG, "LCD task: LCD initialized successfully");
    }
    
    while (1) {
        ESP_LOGI(TAG, "LCD task: updating display, mode=%c", lcd_mode);
        
        switch(lcd_mode) {
            case '0':
                ESP_LOGI(TAG, "LCD: Displaying sensor data");
                lcd_clear();
                lcd_set_cursor(0, 0);
                snprintf(buf, sizeof(buf), "T=%.1fC H=%.1f%%", sensor_data.temperature, sensor_data.humidity);
                ESP_LOGI(TAG, "LCD: Printing line 1: %s", buf);
                lcd_print(buf);
                lcd_set_cursor(0, 1);
                snprintf(buf, sizeof(buf), "P=%.1fhPa %d", sensor_data.pressure, current_rssi);
                ESP_LOGI(TAG, "LCD: Printing line 2: %s", buf);
                lcd_print(buf);
                break;
            case '1':
                ESP_LOGI(TAG, "LCD: Displaying custom strings");
                lcd_clear();
                lcd_set_cursor(0, 0);
                ESP_LOGI(TAG, "LCD: Printing line 1: %s", lcd_string1);
                lcd_print(lcd_string1);
                lcd_set_cursor(0, 1);
                ESP_LOGI(TAG, "LCD: Printing line 2: %s", lcd_string2);
                lcd_print(lcd_string2);
                break;
            case '2':
                ESP_LOGI(TAG, "LCD: Displaying IP address");
                lcd_clear();
                lcd_set_cursor(0, 0);
                snprintf(buf, sizeof(buf), "Mode:STA   %d", current_rssi);
                ESP_LOGI(TAG, "LCD: Printing line 1: %s", buf);
                lcd_print(buf);
                lcd_set_cursor(0, 1);
                ESP_LOGI(TAG, "LCD: Printing line 2: %s", current_ip);
                lcd_print(current_ip);
                break;
            default:
                ESP_LOGI(TAG, "LCD: Unknown mode %c, displaying default", lcd_mode);
                lcd_clear();
                lcd_set_cursor(0, 0);
                snprintf(buf, sizeof(buf), "%s #%02d", device_name, 8);
                ESP_LOGI(TAG, "LCD: Printing line 1: %s", buf);
                lcd_print(buf);
                lcd_set_cursor(0, 1);
                snprintf(buf, sizeof(buf), "RSSI: %d dBm", current_rssi);
                ESP_LOGI(TAG, "LCD: Printing line 2: %s", buf);
                lcd_print(buf);
                break;
        }
        
        ESP_LOGI(TAG, "LCD task: display update completed");
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

// Задача отправки данных на сервер
static void server_task(void *pvParameters)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(60000);
    
    while (1) {
        if (xEventGroupGetBits(s_wifi_event_group) & WIFI_CONNECTED_BIT) {
            send_data_to_server();
        }
        
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

// Обработчик прерывания для кнопок
static void IRAM_ATTR button_isr_handler(void* arg)
{
    button_state_t* button = (button_state_t*) arg;
    uint32_t current_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
    
    if (current_time - button->last_press_time > DEBOUNCE_TIME_MS) {
        button->is_pressed = true;
        button->last_press_time = current_time;
    }
}

// Задача обработки кнопок
static void button_task(void *pvParameters)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << BUTTON_1_GPIO) | (1ULL << BUTTON_2_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE
    };
    gpio_config(&io_conf);
    
    gpio_install_isr_service(0);
    gpio_isr_handler_add(BUTTON_1_GPIO, button_isr_handler, &button1_state);
    gpio_isr_handler_add(BUTTON_2_GPIO, button_isr_handler, &button2_state);
    
    while (1) {
        if (button1_state.is_pressed) {
            lcd_mode = (lcd_mode == '2') ? '0' : (lcd_mode + 1);
            button1_state.is_pressed = false;
            ESP_LOGI(TAG, "Button 1 pressed, LCD mode: %c", lcd_mode);
        }
        
        if (button2_state.is_pressed) {
            lcd_backlight = !lcd_backlight;
            if (lcd_backlight) {
                lcd_backlight_on();
            } else {
                lcd_backlight_off();
            }
            button2_state.is_pressed = false;
            ESP_LOGI(TAG, "Button 2 pressed, backlight: %s", lcd_backlight ? "ON" : "OFF");
        }
        
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

// ============================================================================
// ИСПРАВЛЕННАЯ функция инициализации WiFi
// ============================================================================
static esp_err_t wifi_init_sta(void)
{
    ESP_LOGI(TAG, "=== WiFi Initialization (FIXED VERSION) ===");
    
    // Создание event group для синхронизации
    s_wifi_event_group = xEventGroupCreate();
    if (s_wifi_event_group == NULL) {
        ESP_LOGE(TAG, "Failed to create event group");
        return ESP_FAIL;
    }

    // Инициализация TCP/IP адаптера
    ESP_LOGI(TAG, "Initializing TCP/IP adapter...");
    tcpip_adapter_init();
    
    // Создание цикла обработки событий
    ESP_LOGI(TAG, "Creating default event loop...");
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    // Инициализация WiFi с конфигурацией по умолчанию
    ESP_LOGI(TAG, "Initializing WiFi driver...");
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // Регистрация обработчиков событий
    ESP_LOGI(TAG, "Registering event handlers...");
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL));

    // Подготовка конфигурации WiFi
    ESP_LOGI(TAG, "Preparing WiFi configuration...");
    wifi_config_t wifi_config = {0};  // Инициализация нулями
    
    // ИСПРАВЛЕНИЕ: Используем WIFI_AUTH_OPEN вместо WIFI_AUTH_WPA2_PSK
    // Это позволит подключаться к сетям с любым типом аутентификации
    wifi_config.sta.threshold.authmode = WIFI_AUTH_OPEN;
    wifi_config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;  // Сканировать все каналы
    wifi_config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;  // Подключаться к AP с лучшим сигналом
    
    // Копируем SSID и пароль
    strncpy((char*)wifi_config.sta.ssid, wifi_name, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char*)wifi_config.sta.password, wifi_pass, sizeof(wifi_config.sta.password) - 1);
    
    ESP_LOGI(TAG, "WiFi config:");
    ESP_LOGI(TAG, "  SSID: '%s'", wifi_config.sta.ssid);
    ESP_LOGI(TAG, "  Password: '%s'", wifi_config.sta.password);
    ESP_LOGI(TAG, "  Auth mode: OPEN (will accept any)");
    ESP_LOGI(TAG, "  Scan method: ALL_CHANNEL");
    ESP_LOGI(TAG, "  Sort method: BY_SIGNAL");

    // Установка режима работы WiFi
    ESP_LOGI(TAG, "Setting WiFi mode to STA (Station)...");
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    
    // Применение конфигурации
    ESP_LOGI(TAG, "Applying WiFi configuration...");
    ESP_ERROR_CHECK(esp_wifi_set_config(ESP_IF_WIFI_STA, &wifi_config));
    
    // Отключение режима энергосбережения для стабильной работы
    ESP_LOGI(TAG, "Disabling power save mode...");
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    
    // Установка поддерживаемых протоколов WiFi
    ESP_LOGI(TAG, "Setting WiFi protocols (11b/g/n)...");
    ESP_ERROR_CHECK(esp_wifi_set_protocol(WIFI_IF_STA, 
        WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N));
    
    // ОПЦИОНАЛЬНО: Сканирование доступных сетей перед подключением
    ESP_LOGI(TAG, "Starting WiFi scan to find available networks...");
    wifi_scan_config_t scan_config = {
        .ssid = NULL,           // Сканировать все сети
        .bssid = NULL,          // Не фильтровать по BSSID
        .channel = 0,           // Сканировать все каналы
        .show_hidden = true,    // Показывать скрытые сети
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,  // Активное сканирование
        .scan_time.active.min = 100,   // Минимальное время сканирования на канале (мс)
        .scan_time.active.max = 300,   // Максимальное время сканирования на канале (мс)
    };
    
    // Запуск WiFi перед сканированием
    ESP_LOGI(TAG, "Starting WiFi...");
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "WiFi started successfully");
    
    // Небольшая задержка для инициализации драйвера
    vTaskDelay(pdMS_TO_TICKS(500));
    
    // Запуск сканирования (блокирующий режим)
    ESP_LOGI(TAG, "Scanning for WiFi networks...");
    esp_err_t scan_ret = esp_wifi_scan_start(&scan_config, true);
    if (scan_ret != ESP_OK) {
        ESP_LOGW(TAG, "WiFi scan failed: %s", esp_err_to_name(scan_ret));
        ESP_LOGW(TAG, "Will try to connect anyway...");
    } else {
        // Получение результатов сканирования
        uint16_t ap_count = 0;
        esp_wifi_scan_get_ap_num(&ap_count);
        ESP_LOGI(TAG, "Found %d access points", ap_count);
        
        if (ap_count > 0) {
            // Выделяем память для результатов
            wifi_ap_record_t *ap_list = (wifi_ap_record_t *)malloc(sizeof(wifi_ap_record_t) * ap_count);
            if (ap_list != NULL) {
                // Получаем список найденных точек доступа
                ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&ap_count, ap_list));
                
                bool target_found = false;
                ESP_LOGI(TAG, "=== WiFi Scan Results ===");
                for (int i = 0; i < ap_count; i++) {
                    ESP_LOGI(TAG, "AP %d: SSID='%s', RSSI=%d, Channel=%d, Auth=%d",
                             i, ap_list[i].ssid, ap_list[i].rssi, 
                             ap_list[i].primary, ap_list[i].authmode);
                    
                    // Проверяем, есть ли наша целевая сеть
                    if (strcmp((char*)ap_list[i].ssid, wifi_name) == 0) {
                        target_found = true;
                        ESP_LOGI(TAG, ">>> Target AP '%s' found! RSSI=%d, Channel=%d", 
                                 wifi_name, ap_list[i].rssi, ap_list[i].primary);
                        current_rssi = ap_list[i].rssi;  // Сохраняем RSSI
                    }
                }
                ESP_LOGI(TAG, "========================");
                
                if (!target_found) {
                    ESP_LOGW(TAG, "WARNING: Target AP '%s' not found in scan results!", wifi_name);
                    ESP_LOGW(TAG, "Will still try to connect (AP might be hidden or temporarily unavailable)");
                }
                
                free(ap_list);
            } else {
                ESP_LOGW(TAG, "Failed to allocate memory for scan results");
            }
        } else {
            ESP_LOGW(TAG, "No access points found in scan!");
            ESP_LOGW(TAG, "Possible issues: antenna not connected, WiFi hardware problem, or no APs in range");
        }
    }
    
    // Попытка подключения
    ESP_LOGI(TAG, "Attempting to connect to WiFi network '%s'...", wifi_name);
    esp_err_t connect_ret = esp_wifi_connect();
    if (connect_ret != ESP_OK) {
        ESP_LOGE(TAG, "WiFi connect failed: %s", esp_err_to_name(connect_ret));
        return connect_ret;
    }
    
    ESP_LOGI(TAG, "WiFi connection initiated");
    ESP_LOGI(TAG, "=== WiFi Initialization Complete ===");
    
    return ESP_OK;
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting Hydra-L firmware");
    ESP_LOGI(TAG, "App main started successfully");
    
    // Инициализация NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGI(TAG, "NVS partition was truncated and needs to be erased");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    ESP_LOGI(TAG, "NVS initialized successfully");

    // Инициализация I2C
    ret = i2c_master_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C initialization failed: %s", esp_err_to_name(ret));
        ESP_LOGW(TAG, "Continuing without I2C...");
    } else {
        ESP_LOGI(TAG, "I2C initialized successfully");
    }

    // Инициализация LCD
    ESP_LOGI(TAG, "Starting LCD initialization...");
    ret = lcd_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "LCD initialization failed: %s", esp_err_to_name(ret));
        ESP_LOGW(TAG, "Continuing without LCD...");
    } else {
        ESP_LOGI(TAG, "LCD initialized successfully");
        
        lcd_clear();
        lcd_set_cursor(0, 0);
        lcd_print("Hydra-L v2.0");
        lcd_set_cursor(0, 1);
        lcd_print("Starting...");
        
        vTaskDelay(pdMS_TO_TICKS(2000));
    }

    // Инициализация BME280
    ESP_LOGI(TAG, "Starting BME280 initialization...");
    ret = bme280_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "BME280 initialization failed: %s", esp_err_to_name(ret));
        ESP_LOGW(TAG, "Continuing without BME280...");
    } else {
        ESP_LOGI(TAG, "BME280 initialized successfully");
    }

    // Инициализация SPIFFS
    esp_vfs_spiffs_conf_t conf = {
        .base_path = "/spiffs",
        .partition_label = NULL,
        .max_files = 5,
        .format_if_mount_failed = true
    };
    esp_err_t spiffs_ret = esp_vfs_spiffs_register(&conf);
    if (spiffs_ret != ESP_OK) {
        ESP_LOGW(TAG, "SPIFFS initialization failed: %s", esp_err_to_name(spiffs_ret));
    } else {
        ESP_LOGI(TAG, "SPIFFS initialized successfully");
    }

    // Загрузка конфигурации
    load_config();
    
    // Отображение информации о WiFi на LCD
    if (ret == ESP_OK) {
        lcd_clear();
        lcd_set_cursor(0, 0);
        lcd_print(device_name);
        lcd_set_cursor(0, 1);
        char buf[17];
        snprintf(buf, sizeof(buf), "SSID: %s", wifi_name);
        lcd_print(buf);
        vTaskDelay(pdMS_TO_TICKS(3000));
    }

    // Инициализация WiFi (ИСПРАВЛЕННАЯ ВЕРСИЯ!)
    ESP_LOGI(TAG, "Initializing WiFi...");
    ret = wifi_init_sta();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "WiFi initialization failed: %s", esp_err_to_name(ret));
        ESP_LOGW(TAG, "Continuing without WiFi...");
    } else {
        ESP_LOGI(TAG, "WiFi initialization completed");
    }
    
    // Ожидание подключения к WiFi с таймаутом
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Waiting for WiFi connection...");
        
        // Отображение статуса на LCD
        lcd_clear();
        lcd_set_cursor(0, 0);
        lcd_print("WiFi connecting");
        lcd_set_cursor(0, 1);
        lcd_print("Please wait...");
        
        EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group, 
                                             WIFI_CONNECTED_BIT | WIFI_FAIL_BIT, 
                                             false, false, pdMS_TO_TICKS(30000));
        
        if (bits & WIFI_CONNECTED_BIT) {
            ESP_LOGI(TAG, "WiFi connected successfully!");
            ESP_LOGI(TAG, "IP: %s, MAC: %s, RSSI: %d", current_ip, current_mac, current_rssi);
            
            // Отображение успешного подключения на LCD
            lcd_clear();
            lcd_set_cursor(0, 0);
            lcd_print("Mode: STA");
            lcd_set_cursor(0, 1);
            lcd_print(current_ip);
            vTaskDelay(pdMS_TO_TICKS(3000));
            
            lcd_mode = '0';  // Переключаем на режим отображения данных
        } else if (bits & WIFI_FAIL_BIT) {
            ESP_LOGW(TAG, "WiFi connection failed!");
            
            lcd_clear();
            lcd_set_cursor(0, 0);
            lcd_print("WiFi FAILED");
            lcd_set_cursor(0, 1);
            lcd_print("Check settings");
            vTaskDelay(pdMS_TO_TICKS(3000));
        } else {
            ESP_LOGW(TAG, "WiFi connection timeout!");
            
            lcd_clear();
            lcd_set_cursor(0, 0);
            lcd_print("WiFi TIMEOUT");
            lcd_set_cursor(0, 1);
            lcd_print("Check AP range");
            vTaskDelay(pdMS_TO_TICKS(3000));
        }
    }

    // Создание задач
    xTaskCreate(sensor_task, "sensor_task", 4096, NULL, 5, NULL);
    xTaskCreate(lcd_task, "lcd_task", 2048, NULL, 4, NULL);
    xTaskCreate(server_task, "server_task", 4096, NULL, 3, NULL);
    xTaskCreate(button_task, "button_task", 2048, NULL, 2, NULL);

    // Запуск веб-сервера
    httpd_handle_t server = start_webserver();
    if (server) {
        ESP_LOGI(TAG, "Web server started successfully");
    } else {
        ESP_LOGW(TAG, "Web server failed to start");
    }

    ESP_LOGI(TAG, "Hydra-L firmware started successfully");
}

