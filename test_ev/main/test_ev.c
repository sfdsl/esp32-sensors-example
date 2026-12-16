#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_log.h"

static TaskHandle_t taskAHandle = NULL;
static TaskHandle_t taskBHandle = NULL;

// 任务A：定时发送通知给任务B
void taskA(void *pvParameters)
{
    uint32_t valueToNotify = 0;
    vTaskDelay(pdMS_TO_TICKS(1000)); // 延时1秒，确保任务B已经创建并准备好接收通知
    // 定时发送一个任务通知值
    while (1)
    {
        xTaskNotify(taskBHandle, valueToNotify, eSetValueWithoutOverwrite); // 发送通知给任务B
        vTaskDelay(pdMS_TO_TICKS(1000));                                    // 每隔1秒发送一次通知
        ESP_LOGI("TaskA", "Notification sent to TaskB");
        valueToNotify++; // 更新通知值
        if (valueToNotify > 10)
        {
            valueToNotify = 0; // 重置通知值
        }
    }
}

// 任务B：接收任务通知并打印 打印valueToNotify
void taskB(void *pvParameters)
{
    uint32_t valueToNotify = 0;
    // 使用了 %d 格式说明符，这个说明符是用于打印有符号整数(int)的。
    //  接收任务通知值并打印
    while (1)
    {
        xTaskNotifyWait(0, 0, &valueToNotify, portMAX_DELAY); // 等待任务通知
        if (valueToNotify != 0)
        {
            ESP_LOGI("TaskB", "Received notification value: %lu", valueToNotify);
        }
        else
        {
            ESP_LOGI("TaskB", "No notification received");
        }
    }
}

void app_main(void)
{

    // 创建任务A xTaskCreatePinnedToCore is used to pin the task to a specific core
    xTaskCreatePinnedToCore(taskA, "TaskA", 2048, NULL, 3, &taskAHandle, 1);
    // 创建任务B
    xTaskCreatePinnedToCore(taskB, "TaskB", 2048, NULL, 3, &taskBHandle, 1);
}
