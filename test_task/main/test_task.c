#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

// 任务A
// 任务A每500个系统节拍运行一次
// 任务A的优先级为3
// 任务A运行在CPU0上
// 任务A的栈大小为2048字节
void taskA(void* param)
{
    while (1)
    {
        ESP_LOGI("Task A", "Running");
        vTaskDelay(pdMS_TO_TICKS(500));//500个系统节拍
    }
}

void app_main(void)
{
    xTaskCreatePinnedToCore(taskA,"Task A", 2048, NULL, 3, NULL, 0);
}
