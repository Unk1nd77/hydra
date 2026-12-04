#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_err.h"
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
#include <sys/param.h>

// I2C (Wemos D1 mini: SDA = D2 = GPIO4, SCL = D1 = GPIO5)
#define I2C_MASTER_SCL_IO           5
#define I2C_MASTER_SDA_IO           4
#define I2C_MASTER_NUM              I2C_NUM_0

// Wi-Fi: значения по умолчанию, если /spiffs/config.txt не найден
#define WIFI_SSID      "rt451"
#define WIFI_PASS      "YOUR_WIFI_PASSWORD"
#define MAXIMUM_RETRY  5

// Сервер для отправки показаний
#define SERVER_URL     "http://188.35.161.31/core/jsonadd.php"

// Кнопки
#define BUTTON_1_GPIO     12
#define BUTTON_2_GPIO     13
#define DEBOUNCE_TIME_MS  50

static const char *TAG = "ESP8266_RTOS";
static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

static int s_retry_num = 0;

// Блокировки:
// s_data_lock — общие данные задач (показания, строки и режим LCD, сетевая информация);
// s_i2c_lock  — шина I2C, на которой сидят и BME280, и LCD (драйвер I2C SDK сам не блокирует).
static SemaphoreHandle_t s_data_lock;
static SemaphoreHandle_t s_i2c_lock;
#define DATA_LOCK()    xSemaphoreTake(s_data_lock, portMAX_DELAY)
#define DATA_UNLOCK()  xSemaphoreGive(s_data_lock)
#define I2C_LOCK()     xSemaphoreTake(s_i2c_lock, portMAX_DELAY)
#define I2C_UNLOCK()   xSemaphoreGive(s_i2c_lock)

typedef struct {
    float temperature;
    float humidity;
    float pressure;
} sensor_data_t;

// --- Общие данные, только под s_data_lock ---
static sensor_data_t sensor_data = {0};
static char lcd_string1[17] = {0};
static char lcd_string2[17] = {0};
static char lcd_mode = '0';
static bool lcd_backlight = true;
static char current_ip[16] = "0.0.0.0";
static char current_mac[18] = "00:00:00:00:00:00";
static int current_rssi = 0;
// --- конец общих данных ---

// Настройки устройства: пишутся один раз в load_config() до запуска задач
static char device_name[32] = {0};
static char akey[32] = {0};
static char wifi_name[33] = {0};
static char wifi_pass[65] = {0};

static bool s_lcd_ok = false;

// Скользящее среднее по 5 замерам (используется только в sensor_task)
#define SENSOR_AVG_COUNT 5
typedef struct {
    float values[SENSOR_AVG_COUNT];
    int index;
    int count;
} sensor_avg_t;

static sensor_avg_t temp_avg = {0};
static sensor_avg_t hum_avg = {0};
static sensor_avg_t press_avg = {0};

typedef struct {
    volatile uint32_t last_press_time;
    volatile bool is_pressed;
} button_state_t;

static button_state_t button1_state = {0};
static button_state_t button2_state = {0};

static float update_average(sensor_avg_t *avg, float new_value)
{
    avg->values[avg->index] = new_value;
    avg->index = (avg->index + 1) % SENSOR_AVG_COUNT;
    if (avg->count < SENSOR_AVG_COUNT) avg->count++;

    float sum = 0;
    for (int i = 0; i < avg->count; i++) {
        sum += avg->values[i];
    }
    return sum / avg->count;
}

static esp_err_t i2c_master_init(void)
{
    i2c_config_t conf = {0};
    conf.mode = I2C_MODE_MASTER;
    conf.sda_io_num = I2C_MASTER_SDA_IO;
    conf.sda_pullup_en = GPIO_PULLUP_ENABLE;
    conf.scl_io_num = I2C_MASTER_SCL_IO;
    conf.scl_pullup_en = GPIO_PULLUP_ENABLE;
    conf.clk_stretch_tick = 300; // ~210 мкс

    // В ESP8266 RTOS SDK драйвер ставится до настройки параметров
    esp_err_t err = i2c_driver_install(I2C_MASTER_NUM, conf.mode);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C driver install failed: %s", esp_err_to_name(err));
        return err;
    }
    err = i2c_param_config(I2C_MASTER_NUM, &conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C param config failed: %s", esp_err_to_name(err));
    }
    return err;
}

// Вывод двух строк на LCD под блокировкой шины
static void lcd_show(const char *line1, const char *line2)
{
    if (!s_lcd_ok) return;
    I2C_LOCK();
    lcd_clear();
    lcd_set_cursor(0, 0);
    lcd_print(line1);
    lcd_set_cursor(0, 1);
    lcd_print(line2);
    I2C_UNLOCK();
}

static void lcd_set_backlight(bool on)
{
    if (!s_lcd_ok) return;
    I2C_LOCK();
    if (on) {
        lcd_backlight_on();
    } else {
        lcd_backlight_off();
    }
    I2C_UNLOCK();
}

static void event_handler(void* arg, esp_event_base_t event_base,
                          int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        // Подключение запускает wifi_init_sta() после диагностического сканирования,
        // чтобы сканирование не шло одновременно с попыткой подключения.
        ESP_LOGI(TAG, "WiFi station started");
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t* disconnected = (wifi_event_sta_disconnected_t*) event_data;
        ESP_LOGW(TAG, "WiFi disconnected: reason=%d", disconnected->reason);
        if (disconnected->reason == WIFI_REASON_NO_AP_FOUND) {
            ESP_LOGW(TAG, "NO_AP_FOUND: network '%s' not heard by the radio", wifi_name);
        }

        DATA_LOCK();
        strcpy(current_ip, "0.0.0.0");
        DATA_UNLOCK();
        xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);

        if (s_retry_num < MAXIMUM_RETRY) {
            s_retry_num++;
            ESP_LOGI(TAG, "Retry to connect (%d/%d)", s_retry_num, MAXIMUM_RETRY);
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
            ESP_LOGE(TAG, "Max retry attempts reached, giving up");
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "got ip:" IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;

        uint8_t mac[6];
        esp_wifi_get_mac(WIFI_IF_STA, mac);
        wifi_ap_record_t ap_info;
        bool have_ap = (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK);

        DATA_LOCK();
        snprintf(current_mac, sizeof(current_mac), "%02x:%02x:%02x:%02x:%02x:%02x",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        snprintf(current_ip, sizeof(current_ip), IPSTR, IP2STR(&event->ip_info.ip));
        if (have_ap) {
            current_rssi = ap_info.rssi;
        }
        DATA_UNLOCK();

        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

static esp_err_t data_handler(httpd_req_t *req)
{
    char buf[256];
    DATA_LOCK();
    snprintf(buf, sizeof(buf),
             "{\"temperature\":%.1f,\"humidity\":%.1f,\"pressure\":%.1f,\"rssi\":%d,\"mac\":\"%s\",\"ip\":\"%s\"}",
             sensor_data.temperature, sensor_data.humidity, sensor_data.pressure,
             current_rssi, current_mac, current_ip);
    DATA_UNLOCK();

    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, buf, strlen(buf));
    return ESP_OK;
}

static void send_data_to_server(void)
{
    sensor_data_t data;
    char ip[16], mac[18];
    int rssi;

    DATA_LOCK();
    data = sensor_data;
    strcpy(ip, current_ip);
    strcpy(mac, current_mac);
    rssi = current_rssi;
    DATA_UNLOCK();

    cJSON *root = cJSON_CreateObject();
    cJSON *system = cJSON_CreateObject();
    cJSON *bme280 = cJSON_CreateObject();

    cJSON_AddStringToObject(system, "Akey", akey);
    cJSON_AddStringToObject(system, "Serial", device_name);
    cJSON_AddStringToObject(system, "Version", "2024-03-20");
    cJSON_AddNumberToObject(system, "RSSI", rssi);
    cJSON_AddStringToObject(system, "MAC", mac);
    cJSON_AddStringToObject(system, "IP", ip);

    cJSON_AddNumberToObject(bme280, "temp", data.temperature);
    cJSON_AddNumberToObject(bme280, "humidity", data.humidity);
    cJSON_AddNumberToObject(bme280, "pressure", data.pressure);

    cJSON_AddItemToObject(root, "system", system);
    cJSON_AddItemToObject(root, "BME280", bme280);

    char *json_str = cJSON_Print(root);
    cJSON_Delete(root);
    if (json_str == NULL) {
        ESP_LOGE(TAG, "Not enough memory for JSON");
        return;
    }

    esp_http_client_config_t config = {
        .url = SERVER_URL,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 10000,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client) {
        esp_http_client_set_post_field(client, json_str, strlen(json_str));
        esp_http_client_set_header(client, "Content-Type", "application/json");

        esp_err_t err = esp_http_client_perform(client);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "Data sent, HTTP status %d", esp_http_client_get_status_code(client));
        } else {
            ESP_LOGE(TAG, "HTTP POST request failed: %s", esp_err_to_name(err));
        }
        esp_http_client_cleanup(client);
    }

    free(json_str);
}

static void read_config_line(FILE *f, char *dst, size_t size)
{
    char line[128];
    if (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        strncpy(dst, line, size - 1);
        dst[size - 1] = '\0';
    }
}

// Настройки из /spiffs/config.txt: имя устройства, Akey, сеть Wi-Fi, пароль (по строке).
// Пароль и Akey в журнал не выводятся.
static void load_config(void)
{
    strcpy(device_name, "Hydra-L-001");
    strcpy(akey, "YOUR_AKEY");
    strcpy(wifi_name, WIFI_SSID);
    strcpy(wifi_pass, WIFI_PASS);

    FILE *f = fopen("/spiffs/config.txt", "r");
    if (f == NULL) {
        ESP_LOGW(TAG, "Config file not found, using defaults from main.c");
        return;
    }
    read_config_line(f, device_name, sizeof(device_name));
    read_config_line(f, akey, sizeof(akey));
    read_config_line(f, wifi_name, sizeof(wifi_name));
    read_config_line(f, wifi_pass, sizeof(wifi_pass));
    fclose(f);

    ESP_LOGI(TAG, "Config loaded: device '%s', WiFi '%s'", device_name, wifi_name);
}

static esp_err_t set_mode_handler(httpd_req_t *req)
{
    char buf[10];
    int ret = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (ret <= 0) {
        return ESP_FAIL;
    }
    buf[ret] = '\0';

    if (buf[0] < '0' || buf[0] > '2') {
        const char *msg = "mode must be 0, 1 or 2";
        httpd_resp_set_status(req, HTTPD_400);
        httpd_resp_send(req, msg, strlen(msg));
        return ESP_OK;
    }
    DATA_LOCK();
    lcd_mode = buf[0];
    DATA_UNLOCK();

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
    char *str = strtok(NULL, "");

    if (num && str) {
        DATA_LOCK();
        if (strcmp(num, "1") == 0) {
            strncpy(lcd_string1, str, 16);
            lcd_string1[16] = '\0';
        } else if (strcmp(num, "2") == 0) {
            strncpy(lcd_string2, str, 16);
            lcd_string2[16] = '\0';
        }
        DATA_UNLOCK();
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

    bool on = (strcmp(buf, "1") == 0);
    DATA_LOCK();
    lcd_backlight = on;
    DATA_UNLOCK();
    lcd_set_backlight(on);

    httpd_resp_send(req, "OK", 2);
    return ESP_OK;
}

static httpd_handle_t start_webserver(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 8;

    if (httpd_start(&server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Error starting server!");
        return NULL;
    }

    httpd_uri_t data = { .uri = "/getData", .method = HTTP_GET,  .handler = data_handler,     .user_ctx = NULL };
    httpd_uri_t mode = { .uri = "/setMode", .method = HTTP_POST, .handler = set_mode_handler, .user_ctx = NULL };
    httpd_uri_t lcd  = { .uri = "/setLCD",  .method = HTTP_POST, .handler = set_lcd_handler,  .user_ctx = NULL };
    httpd_uri_t led  = { .uri = "/setLED",  .method = HTTP_POST, .handler = set_led_handler,  .user_ctx = NULL };

    httpd_register_uri_handler(server, &data);
    httpd_register_uri_handler(server, &mode);
    httpd_register_uri_handler(server, &lcd);
    httpd_register_uri_handler(server, &led);
    return server;
}

static void sensor_task(void *pvParameters)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(5000);

    while (1) {
        float temp, hum, press;
        I2C_LOCK();
        esp_err_t ret = bme280_read(&temp, &hum, &press);
        I2C_UNLOCK();

        if (ret == ESP_OK) {
            sensor_data_t avg = {
                .temperature = update_average(&temp_avg, temp),
                .humidity = update_average(&hum_avg, hum),
                .pressure = update_average(&press_avg, press),
            };
            DATA_LOCK();
            sensor_data = avg;
            DATA_UNLOCK();
            ESP_LOGI(TAG, "T=%.1fC, H=%.1f%%, P=%.1fhPa", avg.temperature, avg.humidity, avg.pressure);
        } else {
            ESP_LOGW(TAG, "BME280 read failed: %s", esp_err_to_name(ret));
            DATA_LOCK();
            memset(&sensor_data, 0, sizeof(sensor_data));
            DATA_UNLOCK();
        }

        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

// LCD инициализируется один раз в app_main; задача только обновляет экран
static void lcd_task(void *pvParameters)
{
    char line1[33], line2[33];
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(2000);

    while (1) {
        DATA_LOCK();
        switch (lcd_mode) {
            case '0':
                snprintf(line1, sizeof(line1), "T=%.1fC H=%.1f%%", sensor_data.temperature, sensor_data.humidity);
                snprintf(line2, sizeof(line2), "P=%.1fhPa", sensor_data.pressure);
                break;
            case '1':
                strcpy(line1, lcd_string1);
                strcpy(line2, lcd_string2);
                break;
            case '2':
                strcpy(line1, "IP Address:");
                strcpy(line2, current_ip);
                break;
            default:
                strcpy(line1, "Hydra-L v2.0");
                strcpy(line2, "Starting...");
                break;
        }
        DATA_UNLOCK();

        lcd_show(line1, line2);
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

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

static void IRAM_ATTR button_isr_handler(void* arg)
{
    button_state_t* button = (button_state_t*) arg;
    uint32_t current_time = xTaskGetTickCountFromISR() * portTICK_PERIOD_MS;

    if (current_time - button->last_press_time > DEBOUNCE_TIME_MS) {
        button->is_pressed = true;
        button->last_press_time = current_time;
    }
}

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
            button1_state.is_pressed = false;
            DATA_LOCK();
            lcd_mode = (lcd_mode == '2') ? '0' : (lcd_mode + 1);
            char mode = lcd_mode;
            DATA_UNLOCK();
            ESP_LOGI(TAG, "Button 1: LCD mode %c", mode);
        }

        if (button2_state.is_pressed) {
            button2_state.is_pressed = false;
            DATA_LOCK();
            lcd_backlight = !lcd_backlight;
            bool on = lcd_backlight;
            DATA_UNLOCK();
            lcd_set_backlight(on);
            ESP_LOGI(TAG, "Button 2: backlight %s", on ? "ON" : "OFF");
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

// Диагностическое сканирование: печатает, какие сети слышит радио.
// 0 сетей при работающей рядом сети означает, что радио не принимает вообще
// (частота кварца, калибровка), а не ошибку подключения.
static void wifi_scan_report(void)
{
    wifi_scan_config_t scan_config = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = true,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
    };
    scan_config.scan_time.active.min = 120;
    scan_config.scan_time.active.max = 500;

    esp_err_t err = esp_wifi_scan_start(&scan_config, true);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "WiFi scan failed: %s", esp_err_to_name(err));
        return;
    }

    uint16_t ap_count = 0;
    esp_wifi_scan_get_ap_num(&ap_count);
    ESP_LOGI(TAG, "Scan: %d access points (crystal setting: %d MHz)", ap_count, CONFIG_ESP8266_XTAL_FREQ);
    if (ap_count == 0) {
        ESP_LOGE(TAG, "Radio hears no networks: check crystal frequency in sdkconfig and erase flash");
        return;
    }

    uint16_t n = MIN(ap_count, 20);
    wifi_ap_record_t *ap_list = malloc(sizeof(wifi_ap_record_t) * n);
    if (ap_list == NULL) {
        return;
    }
    esp_wifi_scan_get_ap_records(&n, ap_list);
    for (int i = 0; i < n; i++) {
        ESP_LOGI(TAG, "  [%d] '%s' RSSI=%d ch=%d%s", i, ap_list[i].ssid, ap_list[i].rssi, ap_list[i].primary,
                 strcmp((char*)ap_list[i].ssid, wifi_name) == 0 ? "  <- target" : "");
    }
    free(ap_list);
}

static esp_err_t wifi_init_sta(void)
{
    tcpip_adapter_init();
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL));

    // Порядок как в примере SDK: режим и настройки сети задаются до esp_wifi_start()
    wifi_config_t wifi_config = { 0 };
    strncpy((char*)wifi_config.sta.ssid, wifi_name, sizeof(wifi_config.sta.ssid));
    strncpy((char*)wifi_config.sta.password, wifi_pass, sizeof(wifi_config.sta.password));
    wifi_config.sta.threshold.authmode = WIFI_AUTH_OPEN; // принимать любую защиту точки доступа

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(ESP_IF_WIFI_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "WiFi started, network '%s'", wifi_name);

    // Сначала сканирование, потом подключение — чтобы они не мешали друг другу
    wifi_scan_report();

    ESP_ERROR_CHECK(esp_wifi_connect());
    return ESP_OK;
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting Hydra-L firmware");

    s_data_lock = xSemaphoreCreateMutex();
    s_i2c_lock = xSemaphoreCreateMutex();
    s_wifi_event_group = xEventGroupCreate();
    configASSERT(s_data_lock && s_i2c_lock && s_wifi_event_group);

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGI(TAG, "NVS partition was truncated and needs to be erased");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ret = i2c_master_init();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Continuing without I2C (no LCD, no BME280)");
    }

    // LCD: одна инициализация
    if (ret == ESP_OK && lcd_init() == ESP_OK) {
        s_lcd_ok = true;
        lcd_show("Hydra-L v2.0", "Starting...");
    } else {
        ESP_LOGE(TAG, "LCD initialization failed, continuing without LCD");
    }

    if (bme280_init() != ESP_OK) {
        ESP_LOGE(TAG, "BME280 initialization failed, continuing without sensor");
    }

    esp_vfs_spiffs_conf_t conf = {
        .base_path = "/spiffs",
        .partition_label = NULL,
        .max_files = 5,
        .format_if_mount_failed = true
    };
    esp_err_t spiffs_ret = esp_vfs_spiffs_register(&conf);
    if (spiffs_ret != ESP_OK) {
        ESP_LOGW(TAG, "SPIFFS initialization failed: %s", esp_err_to_name(spiffs_ret));
    }

    load_config();

    ESP_LOGI(TAG, "Initializing WiFi...");
    wifi_init_sta();

    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                                           WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                           pdFALSE, pdFALSE, pdMS_TO_TICKS(30000));
    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "WiFi connected");
    } else {
        ESP_LOGW(TAG, "WiFi not connected, continuing without network");
    }

    xTaskCreate(sensor_task, "sensor_task", 4096, NULL, 5, NULL);
    xTaskCreate(lcd_task, "lcd_task", 3072, NULL, 4, NULL);
    xTaskCreate(server_task, "server_task", 4096, NULL, 3, NULL);
    xTaskCreate(button_task, "button_task", 2048, NULL, 2, NULL);

    if (start_webserver() == NULL) {
        ESP_LOGW(TAG, "Web server failed to start, continuing without web interface");
    }

    ESP_LOGI(TAG, "Hydra-L firmware started");
}
