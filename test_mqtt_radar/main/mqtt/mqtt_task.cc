#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "mqtt_client.h"
#include "simple_wifi_sta.h"
#include "sensor/uart2.h"
#include "esp_timer.h"
#include "esp_sntp.h"
#include <time.h>
#include "cJSON.h"
#include "mqtt_task.h"
#include "freertos/semphr.h"
#include "sensor/uart2.h"


static const char *TAG = "mqtt_task";

#define MQTT_ADDRESS "mqtt://101.35.119.239" // MQTT连接地址
#define MQTT_PORT 1883                       // MQTT连接端口号
#define MQTT_CLIENT "mqttx_d0800712"            // Client ID（设备唯一，大家最好自行改一下）
#define MQTT_USERNAME "lisi2"                 // MQTT用户名
#define MQTT_PASSWORD "123456"               // MQTT密码

#define MQTT_PUBLIC_TOPIC "/test/control"       // 发布消息主题，控制路灯
#define MQTT_SUBSCRIBE_TOPIC1 "/test/sensor"   // 订阅消息主题，接收传感器数据


// 定义一个事件组，用于通知main函数WIFI连接成功
#define WIFI_CONNECT_BIT BIT0
static EventGroupHandle_t s_wifi_ev = NULL;

// MQTT客户端操作句柄
static esp_mqtt_client_handle_t s_mqtt_client = NULL;

 SemaphoreHandle_t print_mux=NULL; // 信号量，用于任务间同步

// MQTT连接标志
static bool s_is_mqtt_connected = false;

ControlCmd_t ctrlcmd = {0};

ControlCmd_t get_control_cmd(void)
{
    ctrlcmd.lamp_level = 10; // 灯光亮度10%
    ctrlcmd.led_level = 0;  // LED屏幕亮度0%
    ctrlcmd.help_flag = 1;  // 设置求救标志位
    ctrlcmd.program_num = 0; // 清除节目编号控制命令
    float radar = get_radar_speed();
    radar =radar<0?(-radar):radar;
    ctrlcmd.radar =(uint16_t)radar; // 获取雷达速度
    return ctrlcmd;
}

void clearMQTTCmd(void)
{
    ctrlcmd.lamp_level = 0; // 清除灯光控制命令
    ctrlcmd.led_level = 0;  // 清除LED显示屏控制命令
    ctrlcmd.help_flag = 0;  // 清除求救标志位
    ctrlcmd.program_num = 0; // 清除节目编号控制命令
    ctrlcmd.radar = 0;       // 清除雷达速度
}

Sensor_data_t sensordata = {0};
Sensor_data_t  getSensorData(void)
{
    return sensordata;
}

void parseData(void *event_data)
{
    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)event_data;
    //xSemaphoreTake(print_mux, portMAX_DELAY);
    if (event->topic && strncmp(event->topic, "/test/sensor", event->topic_len) == 0)
    {

        ESP_LOGI(TAG, "Received sensor data: %.*s", event->data_len, event->data);
        // 解析JSON
        cJSON *root = cJSON_ParseWithLength(event->data, event->data_len);
        if (root)
        {
            cJSON *data_item = cJSON_GetObjectItem(root, "data");
            if (data_item && cJSON_IsObject(data_item))
            {
                cJSON *value_item = cJSON_GetObjectItem(data_item, "value");
                if (value_item && cJSON_IsObject(value_item))
                {
                    // 解析各个传感器数据字段
                    cJSON *lux_item = cJSON_GetObjectItem(value_item, "lux");
                    if (cJSON_IsNumber(lux_item))
                    {
                        sensordata.lux = (float)lux_item->valuedouble;
                        //ESP_LOGI(TAG, "lux value: %.2f", sensordata.lux);
                    }

                    cJSON *temp_item = cJSON_GetObjectItem(value_item, "temp");
                    if (cJSON_IsNumber(temp_item))
                    {
                        sensordata.temp= temp_item->valueint;
                        //ESP_LOGI(TAG, "temp value: %d", sensordata.temp_x10);
                    }

                    cJSON *humidity_item = cJSON_GetObjectItem(value_item, "humidity");
                    if (cJSON_IsNumber(humidity_item))
                    {
                        sensordata.humidity = humidity_item->valueint;
                       // ESP_LOGI(TAG, "humidity value: %d", sensordata.humidity);
                    }

                    cJSON *pm25_item = cJSON_GetObjectItem(value_item, "pm25");
                    if (cJSON_IsNumber(pm25_item))
                    {
                        sensordata.pm25_value = (float)pm25_item->valuedouble;
                        //ESP_LOGI(TAG, "pm25 value: %.2f", sensordata.pm25_value);
                    }

                    cJSON *wind_item = cJSON_GetObjectItem(value_item, "wind");
                    if (cJSON_IsNumber(wind_item))
                    {
                        sensordata.wind_speed = (float)wind_item->valuedouble;
                       // ESP_LOGI(TAG, "wind value: %.2f", (float)wind_item->valuedouble);
                    }

                    cJSON *person_item = cJSON_GetObjectItem(value_item, "person");
                    if (cJSON_IsNumber(person_item))
                    {
                        sensordata.personNum = person_item->valueint;
                        //ESP_LOGI(TAG, "person value: %d", person_item->valueint);
                    }

                    cJSON *lamp_item = cJSON_GetObjectItem(value_item, "lamp");
                    if (cJSON_IsNumber(lamp_item))
                    {
                        sensordata.lamp_level = lamp_item->valueint;
                        //ESP_LOGI(TAG, "lamp value: %d", lamp_item->valueint);
                    }

                    cJSON *led_item = cJSON_GetObjectItem(value_item, "led");
                    if (cJSON_IsNumber(led_item))
                    {
                        sensordata.led_level= led_item->valueint;
                        //ESP_LOGI(TAG, "led value: %d", led_item->valueint);
                    }

                    cJSON *show_item = cJSON_GetObjectItem(value_item, "show");
                    if (cJSON_IsNumber(show_item))
                    {
                        sensordata.program_num = show_item->valueint;
                       // ESP_LOGI(TAG, "show value: %d", show_item->valueint);
                    }

                    cJSON *fall_item = cJSON_GetObjectItem(value_item, "fall");
                    if (cJSON_IsBool(fall_item))
                    {
                        sensordata.fall_flag = cJSON_IsTrue(fall_item);
                        //ESP_LOGI(TAG, "fall value: %s", cJSON_IsTrue(fall_item) ? "true" : "false");
                    }

                    cJSON *sos_item = cJSON_GetObjectItem(value_item, "sos");
                    if (cJSON_IsBool(sos_item))
                    {
                        sensordata.help_flag = cJSON_IsTrue(sos_item) ? 1 : 0;
                        //ESP_LOGI(TAG, "sos value: %s", cJSON_IsTrue(sos_item) ? "true" : "false");
                    }
                }
            }
            cJSON_Delete(root);
        }
        else
        {
            ESP_LOGW(TAG, "Failed to parse JSON from sensor data");
        }
    }
   
    //xSemaphoreGive(print_mux);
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
    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)event_data;
    //esp_mqtt_client_handle_t client = event->client;

    xSemaphoreTake(print_mux, portMAX_DELAY);
    // your_context_t *context = event->context;
    switch ((esp_mqtt_event_id_t)event_id)
    {
    case MQTT_EVENT_CONNECTED: // 连接成功
        ESP_LOGI(TAG, "mqtt connected");
        s_is_mqtt_connected = true;
        // 连接成功后，订阅测试主题
        esp_mqtt_client_subscribe_single(s_mqtt_client, MQTT_SUBSCRIBE_TOPIC1, 1);
        //esp_mqtt_client_subscribe_single(s_mqtt_client, MQTT_SUBSCRIBE_TOPIC2, 1);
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
    case MQTT_EVENT_PUBLISHED:   // 收到发布消息ACK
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
}

void publish_message(ControlCmd_t cmd, int count)
{
    time_t now;
    time(&now);

    // 使用cJSON构建JSON对象
    cJSON *root = cJSON_CreateObject();
    cJSON *data = cJSON_CreateObject();
    cJSON *value = cJSON_CreateObject();

    cJSON_AddNumberToObject(data, "time", (unsigned long long)now);
    cJSON_AddStringToObject(data, "sn", "1");
    char msgIdStr[16];
    snprintf(msgIdStr, sizeof(msgIdStr), "%d", count);
    cJSON_AddStringToObject(data, "msgId", msgIdStr);

    // 根据ControlCmd_t中的命令数据添加字段
    cJSON_AddBoolToObject(value, "sos", cmd.help_flag ? cJSON_True : cJSON_False);
    cJSON_AddNumberToObject(value, "lamp", cmd.lamp_level);
    cJSON_AddNumberToObject(value, "led", cmd.led_level);
    cJSON_AddNumberToObject(value, "show", cmd.program_num);
    cJSON_AddNumberToObject(value, "radar", cmd.radar);

    cJSON_AddItemToObject(data, "value", value);
    cJSON_AddItemToObject(root, "data", data);

    char *json_str = cJSON_PrintUnformatted(root);

    esp_mqtt_client_publish(s_mqtt_client, MQTT_PUBLIC_TOPIC,
                            json_str, strlen(json_str), 1, 0);

    cJSON_free(json_str);
    cJSON_Delete(root);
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

    // 初始化事件组
    if (s_wifi_ev == NULL) {
        s_wifi_ev = xEventGroupCreate();
    }

      // 启动WiFi，并注册事件回调
    wifi_sta_init(wifi_event_handler);
        // 等待WiFi连接成功
    xEventGroupWaitBits(s_wifi_ev, WIFI_CONNECT_BIT, pdFALSE, pdTRUE, portMAX_DELAY);


    obtain_time(); // 获取时间
    mqtt_start();
    while (1)
    {
        // 延时5秒发布一条消息到/test/topic1主题
        if (s_is_mqtt_connected)
        {
            ControlCmd_t cmd = get_control_cmd(); // 获取控制命令
            publish_message(cmd, count);           // 发布消息到MQTT主题
        }
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
    return;
}
