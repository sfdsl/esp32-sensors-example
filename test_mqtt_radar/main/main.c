#include <stdio.h>
#include "mqtt/mqtt_task.h"
#include "sensor/uart2.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_event.h"

static const char *TAG = "app-main";


void app_main(void)
{
    // 初始化网络协议栈
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    print_mux = xSemaphoreCreateMutex(); // 创建信号量
    uart2_init(); // 初始化UART2
    vTaskDelay(180 / portTICK_PERIOD_MS);

    // 1. 创建任务
    xTaskCreatePinnedToCore(uart_event_task, "uart", 4096, NULL, 1, NULL, 1);//雷达数据接收任务
    xTaskCreatePinnedToCore(mqtt_task, "mqtt_task", 4096, NULL, 4, NULL, 0); // MQTT任务

    if (print_mux == NULL) {
        ESP_LOGE(TAG, "Failed to create print_mux semaphore");
    }
}
