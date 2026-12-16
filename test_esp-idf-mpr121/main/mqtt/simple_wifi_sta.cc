#include "simple_wifi_sta.h"
#include "oled_display.h"
#include "wifi_provision.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "nvs.h"

#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"

static const char *TAG = "wifi";

// 事件通知回调函数
static wifi_event_cb wifi_cb = NULL;

/** 事件回调函数
 * @param arg   用户传递的参数
 * @param event_base    事件类别
 * @param event_id      事件ID
 * @param event_data    事件携带的数据
 * @return 无
 */
static void event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT)
    {
        switch (event_id)
        {
        case WIFI_EVENT_STA_START: // WIFI以STA模式启动后触发此事件
            // 配网模式下没有可连的 AP，不做连接尝试
            if (!wifi_provision_is_active())
                esp_wifi_connect();    // 启动WIFI连接
            break;
        case WIFI_EVENT_STA_CONNECTED: // WIFI连上路由器后，触发此事件
            ESP_LOGI(TAG, "connected to AP");
            break;
        case WIFI_EVENT_STA_DISCONNECTED: // WIFI从路由器断开连接后触发此事件
            {
                oled_state_t *disp = oled_state_get();
                xSemaphoreTake(disp->mutex, portMAX_DELAY);
                disp->wifi_connected = false;
                // 配网模式下不能覆盖配网界面
                if (disp->mode != DISP_MODE_BOOT &&
                    disp->mode != DISP_MODE_CONFIG_MODE)
                    disp->mode = DISP_MODE_ERROR_WIFI;
                xSemaphoreGive(disp->mutex);
            }
            // 配网模式下不自动重连
            if (!wifi_provision_is_active())
            {
                esp_wifi_connect();           // 继续重连
                ESP_LOGI(TAG, "connect to the AP fail,retry now");
            }
            break;
        default:
            break;
        }
    }
    if (event_base == IP_EVENT) // IP相关事件
    {
        switch (event_id)
        {
        case IP_EVENT_STA_GOT_IP: // 只有获取到路由器分配的IP，才认为是连上了路由器
            if (wifi_cb)
                wifi_cb(WIFI_CONNECTED);
            ESP_LOGI(TAG, "get ip address");
            break;
        }
    }
}

// WIFI STA初始化
esp_err_t wifi_sta_init(wifi_event_cb f)
{
    static bool s_wifi_inited = false;
    static esp_netif_t *sta_netif = NULL;
    if (s_wifi_inited)
    {
        ESP_LOGW(TAG, "wifi_sta_init already called, skipping.");
        return ESP_OK;
    }
    s_wifi_inited = true;

    ESP_ERROR_CHECK(esp_netif_init()); // 用于初始化tcpip协议栈

    // ESP_ERROR_CHECK(esp_event_loop_create_default()); // 创建一个默认系统事件调度循环，之后可以注册回调函数来处理系统的一些事件
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE)
    {
        ESP_ERROR_CHECK(err); // 只有不是已创建才报错
    }

    if (sta_netif == NULL)
    {
        sta_netif = esp_netif_create_default_wifi_sta();// 使用默认配置创建STA对象
    }
    else
    {
        ESP_LOGW(TAG, "STA netif already created, skipping.");
    }

    // 初始化WIFI
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // 注册事件
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL));

    // 读取配网时保存到 NVS 的凭据
    char ssid[WIFI_SSID_MAX_LEN] = {0};
    char password[WIFI_PASS_MAX_LEN] = {0};
    if (!wifi_cred_get(ssid, sizeof(ssid), password, sizeof(password)))
    {
        ESP_LOGW(TAG, "no wifi credentials saved, provisioning required");
        return ESP_ERR_NOT_FOUND;
    }

    // WIFI配置
    wifi_config_t wifi_config = {};
    strncpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char *)wifi_config.sta.password, password, sizeof(wifi_config.sta.password) - 1);
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    wifi_config.sta.pmf_cfg.capable = true;
    wifi_config.sta.pmf_cfg.required = false;
    ESP_LOGI(TAG, "connecting to saved ssid=%s", ssid);

    wifi_cb = f;
    // 启动WIFI
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));               // 设置工作模式为STA
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config)); // 设置wifi配置
    ESP_ERROR_CHECK(esp_wifi_start());                               // 启动WIFI

    ESP_LOGI(TAG, "wifi_init_sta finished.");
    return ESP_OK;
}

// 停止 WiFi STA：转入配网模式前调用，避免后台持续重连
void wifi_sta_stop(void)
{
    ESP_LOGI(TAG, "stopping wifi station");
    esp_wifi_disconnect();
    esp_wifi_stop();
}