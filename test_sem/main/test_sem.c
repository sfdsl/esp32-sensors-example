#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "dht11.h"
#include "driver/gpio.h"

SemaphoreHandle_t dht11_mutexsem = NULL; // 定义一个互斥信号量

// TaskA 用于释放信号量
void taskA(void *arg)
{
    int temp_x10;
    int humidity;
    while (1)
    {
        xSemaphoreTake(dht11_mutexsem, portMAX_DELAY); // 等待信号量
        ESP_LOGI("TaskA", "信号量已获取");

        vTaskDelay(pdMS_TO_TICKS(500));
        if (DHT11_StartGet(&temp_x10, &humidity))
        {
            ESP_LOGI("TaskA", "温度: %d.%d, 湿度: %d", temp_x10 / 10, temp_x10 % 10, humidity);
        }
        xSemaphoreGive(dht11_mutexsem); // 释放信号量
        ESP_LOGI("TaskA", "信号量已释放");
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

// TaskB 用于获取信号量
void taskB(void *arg)
{
    int temp_x10;
    int humidity;
    while (1)
    {
        xSemaphoreTake(dht11_mutexsem, portMAX_DELAY); // 等待信号量
        ESP_LOGI("TaskB", "信号量已获取");

        vTaskDelay(pdMS_TO_TICKS(500));
        if (DHT11_StartGet(&temp_x10, &humidity))
        {
              ESP_LOGI("TaskA", "温度: %d.%d, 湿度: %d", temp_x10 / 10, temp_x10 % 10, humidity);
        }
        xSemaphoreGive(dht11_mutexsem); // 释放信号量
        ESP_LOGI("TaskB", "信号量已释放");
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void app_main(void)
{
    // 创建互斥信号量
    dht11_mutexsem = xSemaphoreCreateMutex();
    DHT11_Init(GPIO_NUM_40); // 初始化DHT11传感器

    // 创建任务A和任务B
    xTaskCreate(taskA, "TaskA", 2048, NULL, 3, NULL);
    xTaskCreate(taskB, "TaskB", 2048, NULL, 3, NULL);

    ESP_LOGI("app_main", "任务创建成功");
}
