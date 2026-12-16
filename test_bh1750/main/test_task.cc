#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "bh1750.h"


SemaphoreHandle_t print_mux = NULL;

static const char *TAG = "i2c-test";

// 任务函数
static void i2c_test_task(void *arg)
{
    int cnt = 0;
    float lux;

    BH1750_Init(GPIO_NUM_13,GPIO_NUM_14);
    vTaskDelay(180 / portTICK_PERIOD_MS); // 修改为portTICK_PERIOD_MS

    while (1)
    {
        ESP_LOGI(TAG, "test cnt: %d", cnt++);
        lux = bh1750_read_light();
        // 任务可以等待是否取得信号量，再去继续执行后续操作，保证资源的正确访问，当使用完信号量后，需要释放信号量。
        xSemaphoreTake(print_mux, portMAX_DELAY); // 获取信号量
        printf("sensor val: %.02f [Lux]\n", lux);
        xSemaphoreGive(print_mux);             // 释放信号量
        vTaskDelay(1000 / portTICK_PERIOD_MS); // 修改为portTICK_PERIOD_MS
    }
    vSemaphoreDelete(print_mux); // 删除信号量
    vTaskDelete(NULL);
}

extern "C" void app_main(void)
{
    print_mux = xSemaphoreCreateMutex(); // 创建二值信号量
    if (print_mux == NULL)
    {
        ESP_LOGE(TAG, "Failed to create mutex!");
        return;
    }
    //I2C_Init(I2C_MASTER_SCL_IO, I2C_MASTER_SDA_IO); // 初始化I2C总线
    xTaskCreate(i2c_test_task, "i2c_test_task", 1024 * 2, NULL, 10, NULL);
}
