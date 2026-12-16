#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "mqtt_client.h"
#include "simple_wifi_sta.h"
#include "sensor/sensor_task.h"
#include "esp_timer.h"
#include "esp_sntp.h"
#include <time.h>
#include "cJSON.h"
#include "mqtt_task.h"

static const char *TAG = "mqtt_task";

#define MQTT_ADDRESS "mqtt://101.35.119.239" // MQTT连接地址
#define MQTT_PORT 1883                       // MQTT连接端口号
#define MQTT_CLIENT "mqttx_d0628"            // Client ID（设备唯一，大家最好自行改一下）
#define MQTT_USERNAME "lisi"                 // MQTT用户名
#define MQTT_PASSWORD "123456"               // MQTT密码

#define MQTT_PUBLIC_TOPIC "/test/sensor"        // 测试用的,推送消息主题
#define MQTT_SUBSCRIBE_TOPIC1 "/test/lightcmd"   // 测试用的,需要订阅的主题
#define MQTT_SUBSCRIBE_TOPIC2 "/test/voicecmd"   // 测试用的,需要订阅的主题

// 定义一个事件组，用于通知main函数WIFI连接成功
#define WIFI_CONNECT_BIT BIT0
static EventGroupHandle_t s_wifi_ev = NULL;

// MQTT客户端操作句柄
static esp_mqtt_client_handle_t s_mqtt_client = NULL;

// MQTT连接标志
static bool s_is_mqtt_connected = false;

ControlCmd_t ctrlcmd={0};
ControlCmd_t get_control_cmd(void)
{
    ctrlcmd.cmdPriority = 2;         // 命令优先级为2，数字越小，命令优先级越高
    return ctrlcmd;
}

void clearMQTTCmd(void)
{
    ctrlcmd.light = 0; // 清除灯光控制命令
    if (ctrlcmd.voice_text) {
        free(ctrlcmd.voice_text); // 释放之前分配的内存
        ctrlcmd.voice_text = NULL;
    }
    ctrlcmd.cmdPriority = 0; // 重置优先级
}


void parseData(void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;
    if (event->topic && strncmp(event->topic, "/test/lightcmd", event->topic_len) == 0)
    {
        ESP_LOGI(TAG, "Received light command: %.*s", event->data_len, event->data);
        // 解析JSON
        cJSON *root = cJSON_ParseWithLength(event->data, event->data_len);
        if (root) {
            cJSON *light_item = cJSON_GetObjectItem(root, "light");
            if (cJSON_IsNumber(light_item)) {
                int light_value = light_item->valueint;
                ESP_LOGI(TAG, "light value: %d", light_value);
                // 这里可以根据light_value进行灯光控制
                ctrlcmd.light = light_value; // 更新控制命令的灯光值
            }
            cJSON_Delete(root);
        } else {
            ESP_LOGW(TAG, "Failed to parse JSON from lightcmd");
        }
    }
    else if (event->topic && strncmp(event->topic, "/test/voicecmd", event->topic_len) == 0)
    {
        ESP_LOGI(TAG, "Received voice command: %.*s", event->data_len, event->data);
        // 这里可以添加处理语音控制的逻辑
         // 解析JSON
        cJSON *root = cJSON_ParseWithLength(event->data, event->data_len);
        if (root) {
            cJSON *text_item = cJSON_GetObjectItem(root, "text");
            if (cJSON_IsString(text_item)) {
                const char *text_value = text_item->valuestring;
                ESP_LOGI(TAG, "text value: %s", text_value);
                // 这里可以根据text_value进行语音控制
                ctrlcmd.voice_text = strdup(text_value); // 更新控制命令的语音文本
            }
            cJSON_Delete(root);
        } else {
            ESP_LOGW(TAG, "Failed to parse JSON from lightcmd");
        }
    }
}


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
    esp_mqtt_event_handle_t event = event_data;
    esp_mqtt_client_handle_t client = event->client;

    xSemaphoreTake(print_mux, portMAX_DELAY);
    // your_context_t *context = event->context;
    switch ((esp_mqtt_event_id_t)event_id)
    {
    case MQTT_EVENT_CONNECTED: // 连接成功
        ESP_LOGI(TAG, "mqtt connected");
        s_is_mqtt_connected = true;
        // 连接成功后，订阅测试主题
        esp_mqtt_client_subscribe_single(s_mqtt_client, MQTT_SUBSCRIBE_TOPIC1, 1);
        esp_mqtt_client_subscribe_single(s_mqtt_client, MQTT_SUBSCRIBE_TOPIC2, 1);
        break;
    case MQTT_EVENT_DISCONNECTED: // 连接断开
        ESP_LOGI(TAG, "mqtt disconnected");
        s_is_mqtt_connected = false;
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
        printf("TOPIC=%.*s\r\n", event->topic_len, event->topic); // 收到Pub消息直接打印出来
        printf("DATA=%.*s\r\n", event->data_len, event->data);
        parseData(event); // 解析数据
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
    mqtt_cfg.broker.address.uri = MQTT_ADDRESS;
    mqtt_cfg.broker.address.port = MQTT_PORT;
    // Client ID
    mqtt_cfg.credentials.client_id = MQTT_CLIENT;
    // 用户名
    mqtt_cfg.credentials.username = MQTT_USERNAME;
    // 密码
    mqtt_cfg.credentials.authentication.password = MQTT_PASSWORD;
    xSemaphoreTake(print_mux, portMAX_DELAY);
    ESP_LOGI(TAG, "mqtt connect->clientId:%s,username:%s,password:%s", mqtt_cfg.credentials.client_id,
             mqtt_cfg.credentials.username, mqtt_cfg.credentials.authentication.password);
    xSemaphoreGive(print_mux);
    // 设置mqtt配置，返回mqtt操作句柄
    s_mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    // 注册mqtt事件回调函数s
    esp_mqtt_client_register_event(s_mqtt_client, ESP_EVENT_ANY_ID, aliot_mqtt_event_handler, s_mqtt_client);
    // 启动mqtt连接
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
    }
}

// 获取时间
void obtain_time(void)
{
    sntp_setoperatingmode(SNTP_OPMODE_POLL);
    sntp_setservername(0, "pool.ntp.org");
    sntp_init();

    // 等待同步
    time_t now = 0;
    struct tm timeinfo = { 0 };
    int retry = 0;
    const int retry_count = 10;
    while (timeinfo.tm_year < (2020 - 1900) && ++retry < retry_count) {
        vTaskDelay(2000 / portTICK_PERIOD_MS);
        time(&now);
        localtime_r(&now, &timeinfo);
    }
}

void mqtt_task(void *arg)
{
    int count = 0;
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        // NVS出现错误，执行擦除
        ESP_ERROR_CHECK(nvs_flash_erase());
        // 重新尝试初始化
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    s_wifi_ev = xEventGroupCreate();
    EventBits_t ev = 0;

    // 初始化WIFI，传入回调函数，用于通知连接成功事件
    wifi_sta_init(wifi_event_handler);

    // 一直监听WIFI连接事件，直到WiFi连接成功后，才启动MQTT连接
    ev = xEventGroupWaitBits(s_wifi_ev, WIFI_CONNECT_BIT, pdTRUE, pdFALSE, portMAX_DELAY);
    if (ev & WIFI_CONNECT_BIT)
    {
        obtain_time();// 获取时间
        mqtt_start();
    }
    static char mqtt_pub_buff[256];
    while (1)
    {
        // 延时2秒发布一条消息到/test/topic1主题
        if (s_is_mqtt_connected)
        {
            time_t now;
            time(&now);
            Sensor_data_t sensorData = get_sensor_data(); // 获取传感器数据
            snprintf(mqtt_pub_buff, 256,
                     "{"
                     "\"data\":{"
                     "\"time\":%llu,"
                     "\"sn\":\"%d\","
                     "\"msgId\":\"%d\","
                     "\"value\":{"
                     "\"lux\":%.2f,"
                     "\"temp\":%d,"
                     "\"humidity\":%d,"
                     "\"pm25\":%.2f,"
                     "\"bat\":%" PRIu32 ","
                     "\"mq2\":%" PRIu32 ","
                     "\"radar\":%s"
                     "}"
                     "}"
                     "}",
                     now, // time，单位微秒，可根据需要/1000或/1000000
                     1,                                        // sn，示例为1，可替换为实际sn
                     count,                                    // msgId，示例用count
                     sensorData.lux,
                     sensorData.temp_x10,
                     sensorData.humidity,
                     sensorData.pm25_value,
                     sensorData.bat_value,
                     sensorData.mq2_value,
                     sensorData.is_radar_detected ? "false" : "true" // 注意你的数据示例radar为false
            );

            esp_mqtt_client_publish(s_mqtt_client, MQTT_PUBLIC_TOPIC,
                                    mqtt_pub_buff, strlen(mqtt_pub_buff), 1, 0);
            count++;
        }

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
    return;
}
