#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "mqtt_client.h"
#include "esp_timer.h"
#include "esp_sntp.h"
#include <time.h>
#include "cJSON.h"
#include "mqtt_task.h"
#include "simple_wifi_sta.h"
#include "oled_display.h"
#include "wifi_provision.h"
#include "freertos/semphr.h"
#include "esp_mac.h"


static const char *TAG = "mqtt_task";

// WiFi 连接超时：超过该时间仍未获取 IP，则自动进入配网模式
#define WIFI_CONNECT_TIMEOUT_MS (60 * 1000)

#define MQTT_URI "mqtt://42.192.211.136:1883" // MQTT连接地址
#define MQTT_CLIENT_PREFIX "esp32_"           // Client ID 前缀，运行时拼接 MAC 后缀
#define MQTT_USERNAME "dapeng_01"             // MQTT用户名
#define MQTT_PASSWORD "123456"                // MQTT密码

// 大棚采集板标识：文档要求主题为 greenhouse/<board_id>/sensor
#define GREENHOUSE_BOARD_ID "gh01"
#define GREENHOUSE_DEV_ID   "greenhouse-" GREENHOUSE_BOARD_ID

// 设备唯一标识缓冲区，形如 esp32_A1B2C3D4E5F6。
// 同时用作 MQTT Client ID 与上报数据中的 device_id。
// 必须是静态存储：mqtt 客户端会异步引用该指针，不能指向局部变量。
static char s_device_id[40];

/**
 * 生成带 MAC 后缀的设备标识，形如 esp32_A1B2C3D4E5F6
 *
 * 原先 Client ID 与 device_id 都是固定字符串：
 *   - Client ID 相同 → 多台设备互相踢掉连接，表现为周期性断开/重连
 *   - device_id 相同 → 上报数据无法区分来源设备
 * 改用 MAC 后缀后两者天然唯一。
 */
static void build_device_id(void)
{
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(s_device_id, sizeof(s_device_id),
             MQTT_CLIENT_PREFIX "%02X%02X%02X%02X%02X%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

#define MQTT_PUBLIC_TOPIC "greenhouse/" GREENHOUSE_BOARD_ID "/sensor" // 大棚环境数据发布主题
//#define MQTT_SUBSCRIBE_TOPIC1 "greenhouse/" GREENHOUSE_BOARD_ID "/command" // 预留：控制命令订阅主题

// 定义一个事件组，用于通知main函数WIFI连接成功
#define WIFI_CONNECT_BIT BIT0
static EventGroupHandle_t s_wifi_ev = NULL;

// MQTT客户端操作句柄
static esp_mqtt_client_handle_t s_mqtt_client = NULL;

SemaphoreHandle_t print_mux = NULL; // 信号量，用于任务间同步

// MQTT连接标志
static bool s_is_mqtt_connected = false;

/**
 * mqtt连接事件处理函数
 * @param event 事件参数
 * @return 无
 */
static void aliot_mqtt_event_handler(void *event_handler_arg,
                                     esp_event_base_t event_base,
                                     int32_t event_id,
                                     void *event_data)
{
    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)event_data;
    // esp_mqtt_client_handle_t client = event->client;

    xSemaphoreTake(print_mux, portMAX_DELAY);
    // your_context_t *context = event->context;
    switch ((esp_mqtt_event_id_t)event_id)
    {
    case MQTT_EVENT_CONNECTED: // 连接成功
        ESP_LOGI(TAG, "mqtt connected");
        s_is_mqtt_connected = true;
        {
            oled_state_t *disp = oled_state_get();
            xSemaphoreTake(disp->mutex, portMAX_DELAY);
            disp->mqtt_connected = true;
            snprintf(disp->boot_line4, sizeof(disp->boot_line4), "MQTT OK");
            if (disp->mode == DISP_MODE_ERROR_MQTT)
                disp->mode = DISP_MODE_DEFAULT;
            xSemaphoreGive(disp->mutex);
        }
        break;
    case MQTT_EVENT_DISCONNECTED: // 连接断开
        ESP_LOGI(TAG, "mqtt disconnected");
        s_is_mqtt_connected = false;
        {
            oled_state_t *disp = oled_state_get();
            xSemaphoreTake(disp->mutex, portMAX_DELAY);
            disp->mqtt_connected = false;
            /* 主界面状态栏会显示 M-，不覆盖传感器显示 */
            xSemaphoreGive(disp->mutex);
        }
        break;
    case MQTT_EVENT_SUBSCRIBED: // 收到订阅消息ACK
        ESP_LOGI(TAG, " mqtt subscribed ack, msg_id=%d", event->msg_id);
        break;
    case MQTT_EVENT_UNSUBSCRIBED: // 收到解订阅消息ACK
        break;
    case MQTT_EVENT_PUBLISHED: // 收到发布消息ACK
        ESP_LOGI(TAG, "mqtt publish ack, msg_id=%d", event->msg_id);
        break;
    case MQTT_EVENT_DATA:
        ESP_LOGI(TAG, "mqtt data: topic=%.*s len=%d", event->topic_len, event->topic, event->data_len);
        //parseData(event); // 解析数据
        break;
    case MQTT_EVENT_ERROR:
        ESP_LOGI(TAG, "MQTT_EVENT_ERROR");
        break;
    default:
        break;
    }
    xSemaphoreGive(print_mux);
}

/** 启动mqtt连接
 * @param 无
 * @return 无
 */
void mqtt_start(void)
{
    esp_mqtt_client_config_t mqtt_cfg = {0};
    mqtt_cfg.broker.address.uri = MQTT_URI;
    // Client ID：带 MAC 后缀，保证多台设备不冲突
    mqtt_cfg.credentials.client_id = s_device_id;
    // 用户名
    mqtt_cfg.credentials.username = MQTT_USERNAME;
    // 密码
    mqtt_cfg.credentials.authentication.password = MQTT_PASSWORD;
    xSemaphoreTake(print_mux, portMAX_DELAY);
    // 日志中不输出密码，避免串口泄露 Broker 凭据
    ESP_LOGI(TAG, "mqtt connecting: clientId=%s, username=%s",
             mqtt_cfg.credentials.client_id, mqtt_cfg.credentials.username);
    xSemaphoreGive(print_mux);
    // 设置mqtt配置，返回mqtt操作句柄
    s_mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    // 注册mqtt事件回调函数s
    esp_mqtt_client_register_event(s_mqtt_client, static_cast<esp_mqtt_event_id_t>(ESP_EVENT_ANY_ID), aliot_mqtt_event_handler, s_mqtt_client);
    // esp_mqtt_client_register_event(s_mqtt_client, ESP_EVENT_ANY_ID, aliot_mqtt_event_handler, s_mqtt_client);
    //  启动mqtt连接
    esp_mqtt_client_start(s_mqtt_client);
}

/** wifi事件通知
 * @param 无
 * @return 无
 */
void wifi_event_handler(WIFI_EV_e ev)
{
    if (ev == WIFI_CONNECTED)
    {
        xEventGroupSetBits(s_wifi_ev, WIFI_CONNECT_BIT);

        oled_state_t *disp = oled_state_get();
        xSemaphoreTake(disp->mutex, portMAX_DELAY);
        disp->wifi_connected = true;
        snprintf(disp->boot_line2, sizeof(disp->boot_line2), "WiFi Connected");
        xSemaphoreGive(disp->mutex);
    }
}

// 获取时间
void obtain_time(void)
{
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_init();

    // 等待同步
    time_t now = 0;
    struct tm timeinfo = {0};
    int retry = 0;
    const int retry_count = 10;
    while (timeinfo.tm_year < (2020 - 1900) && ++retry < retry_count)
    {
        vTaskDelay(2000 / portTICK_PERIOD_MS);
        time(&now);
        localtime_r(&now, &timeinfo);
    }

    if (timeinfo.tm_year >= (2020 - 1900)) {
        oled_state_t *disp = oled_state_get();
        xSemaphoreTake(disp->mutex, portMAX_DELAY);
        disp->ntp_synced = true;
        disp->current_time = timeinfo;
        snprintf(disp->boot_line4, sizeof(disp->boot_line4), "NTP OK");
        xSemaphoreGive(disp->mutex);
    }
}

void publish_touch_event(uint8_t channel, uint8_t song)
{
    if (!s_is_mqtt_connected || s_mqtt_client == NULL) {
        ESP_LOGW(TAG, "mqtt not ready, skip publish (channel=%d song=%u)", channel, song);
        oled_state_t *disp = oled_state_get();
        xSemaphoreTake(disp->mutex, portMAX_DELAY);
        disp->upload_result = UPLOAD_FAIL;
        xSemaphoreGive(disp->mutex);
        return;
    }

    time_t now;
    time(&now);

    char song_str[16];
    snprintf(song_str, sizeof(song_str), "%u", song);

    // 构建JSON: 按需求文档格式
    // { "device_id":"...", "timestamp":..., "events":{"song":"1"} }
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "device_id", s_device_id);
    cJSON_AddNumberToObject(root, "timestamp", (double)now);

    cJSON *events = cJSON_CreateObject();
    cJSON_AddStringToObject(events, "song", song_str);
    cJSON_AddItemToObject(root, "events", events);

    char *json_str = cJSON_PrintUnformatted(root);

    int msg_id = esp_mqtt_client_publish(s_mqtt_client, MQTT_PUBLIC_TOPIC,
                            json_str, strlen(json_str), 1, 0);

    ESP_LOGI(TAG, "publish touch: channel=%d song=%s json=%s msg_id=%d", channel, song_str, json_str, msg_id);

    // 报告上传结果到 OLED
    {
        oled_state_t *disp = oled_state_get();
        xSemaphoreTake(disp->mutex, portMAX_DELAY);
        disp->upload_result = (msg_id < 0) ? UPLOAD_FAIL : UPLOAD_OK;
        xSemaphoreGive(disp->mutex);
    }

    cJSON_free(json_str);
    cJSON_Delete(root);
}

void publish_pat_event(bool pat_active)
{
    if (!s_is_mqtt_connected || s_mqtt_client == NULL) {
        ESP_LOGW(TAG, "mqtt not ready, skip Pat publish (%s)",
                 pat_active ? "true" : "false");
        return;
    }

    time_t now;
    time(&now);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "device_id", s_device_id);
    cJSON_AddNumberToObject(root, "timestamp", (double)now);

    cJSON *events = cJSON_CreateObject();
    cJSON_AddStringToObject(events, "Pat", pat_active ? "true" : "false");
    cJSON_AddItemToObject(root, "events", events);

    char *json_str = cJSON_PrintUnformatted(root);

    int msg_id = esp_mqtt_client_publish(s_mqtt_client, MQTT_PUBLIC_TOPIC,
                            json_str, strlen(json_str), 1, 0);

    ESP_LOGI(TAG, "publish Pat: json=%s msg_id=%d", json_str, msg_id);

    cJSON_free(json_str);
    cJSON_Delete(root);
}

static double tenths_to_double(uint16_t raw)
{
    return (double)(int16_t)raw / 10.0;
}

void publish_sensor_data(uint16_t air_temperature, uint16_t air_humidity,
                         uint16_t light_intensity, uint16_t soil_moisture,
                         uint16_t soil_temperature, uint16_t soil_ph)
{
    if (!s_is_mqtt_connected || s_mqtt_client == NULL) {
        ESP_LOGD(TAG, "mqtt not ready, skip sensor publish");
        return;
    }

    static uint32_t seq = 0;
    time_t now;
    time(&now);

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        ESP_LOGE(TAG, "failed to create sensor JSON");
        return;
    }

    cJSON_AddStringToObject(root, "dev", GREENHOUSE_DEV_ID);
    cJSON_AddNumberToObject(root, "ts", (double)now);
    cJSON_AddNumberToObject(root, "seq", (double)(++seq));
    cJSON_AddNumberToObject(root, "soil_temperature", tenths_to_double(soil_temperature));
    cJSON_AddNumberToObject(root, "soil_humidity", (double)soil_moisture / 10.0);
    cJSON_AddNumberToObject(root, "soil_ph", (double)soil_ph / 10.0);
    cJSON_AddNumberToObject(root, "air_temperature", tenths_to_double(air_temperature));
    cJSON_AddNumberToObject(root, "air_humidity", (double)air_humidity / 10.0);
    cJSON_AddNumberToObject(root, "lux", (double)light_intensity);

    char *json_str = cJSON_PrintUnformatted(root);
    if (json_str == NULL) {
        ESP_LOGE(TAG, "failed to print sensor JSON");
        cJSON_Delete(root);
        return;
    }

    int msg_id = esp_mqtt_client_publish(s_mqtt_client, MQTT_PUBLIC_TOPIC,
                                         json_str, strlen(json_str), 1, 0);
    ESP_LOGI(TAG, "publish sensor: topic=%s seq=%lu json=%s msg_id=%d",
             MQTT_PUBLIC_TOPIC, (unsigned long)seq, json_str, msg_id);

    cJSON_free(json_str);
    cJSON_Delete(root);
}

void mqtt_task(void *arg)
{
    // 生成设备唯一标识（同时用作 MQTT Client ID 与上报的 device_id）
    build_device_id();
    ESP_LOGI(TAG, "device id: %s", s_device_id);

    // int count = 0;
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        // NVS出现错误，执行擦除
        ESP_ERROR_CHECK(nvs_flash_erase());
        // 重新尝试初始化
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    // 初始化信号量
    if (print_mux == NULL) {
        print_mux = xSemaphoreCreateMutex();
        if (print_mux == NULL) {
            ESP_LOGE(TAG, "Failed to create print_mux semaphore");
            // FreeRTOS 任务不允许直接 return，必须显式删除自己
            vTaskDelete(NULL);
            return;
        }
    }

    // 创建 WiFi 连接事件组
    s_wifi_ev = xEventGroupCreate();
    if (s_wifi_ev == NULL) {
        ESP_LOGE(TAG, "Failed to create wifi event group");
        vTaskDelete(NULL);
        return;
    }

    // 初始化 WiFi 并尝试连接。
    // 注意：wifi_sta_init() 会先完成 netif / 事件循环 / WiFi 驱动的初始化，
    // 之后才读取 NVS 凭据。因此即使因为没有凭据而返回错误，底层栈也已就绪，
    // 后续启动配网 AP 才不会因 ESP_ERR_INVALID_STATE 触发 abort。
    ESP_LOGI(TAG, "initializing WiFi...");
    bool ready = (wifi_sta_init(wifi_event_handler) == ESP_OK);

    if (ready)
    {
        // 等待 WiFi 获取 IP，超时后转入配网模式
        EventBits_t bits = xEventGroupWaitBits(s_wifi_ev, WIFI_CONNECT_BIT,
                                               pdFALSE, pdTRUE,
                                               pdMS_TO_TICKS(WIFI_CONNECT_TIMEOUT_MS));
        if (!(bits & WIFI_CONNECT_BIT))
        {
            ESP_LOGW(TAG, "WiFi connect timeout (%d s), entering provisioning mode",
                     WIFI_CONNECT_TIMEOUT_MS / 1000);
            wifi_sta_stop();
            ready = false;
        }
    }
    else
    {
        ESP_LOGW(TAG, "no WiFi credentials found");
    }

    if (!ready)
    {
        // 进入配网模式：开启热点等待手机配置，保存后设备自动重启
        ESP_LOGW(TAG, "entering provisioning mode");
        wifi_provision_start();
        // 后续由配网服务(HTTP 服务任务)接管，本任务不再需要。
        // FreeRTOS 任务不允许直接 return，必须显式删除自己。
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "WiFi connected, starting MQTT...");

    obtain_time(); // 获取时间
    mqtt_start();
    while (1)
    {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return;
}
