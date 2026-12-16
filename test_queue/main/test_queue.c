#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include <string.h>

QueueHandle_t queue_handle=NULL;

// Define a structure to hold data for the queue
typedef struct {
    int value;   
} queue_data_t;

//TaskA 从队列里面接收数据，并打印
void taskA(void *pvParameters)
{    
    queue_data_t data;
    while (1) {
        if (xQueueReceive(queue_handle, &data, 100) == pdTRUE) {
            ESP_LOGI("TaskA", "Received data: %d", data.value);
        } else {
            ESP_LOGE("TaskA", "Failed to receive data");
        }
    }
}

//TaskB 往队列里面发送数据
void taskB(void *pvParameters)
{
    queue_data_t data;
    memset(&data, 0, sizeof(queue_data_t)); // Initialize data structure
  
    //每隔1秒向队列发送数据
    while (1)
    {
        xQueueSend(queue_handle, &data, 100);
        vTaskDelay(pdMS_TO_TICKS(1000)); // Delay for 1 second
        data.value++; // Increment the value to send different data
    }
    
    for (int i = 0; i < 10; i++) {
        data.value = i;
        if (xQueueSend(queue_handle, &data, 100) == pdTRUE) {
            ESP_LOGI("TaskB", "Sent data: %d", data.value);
        } else {
            ESP_LOGE("TaskB", "Failed to send data");
        }
        vTaskDelay(pdMS_TO_TICKS(500)); // Delay for 500 ms
    }
    vTaskDelete(NULL); // Delete this task after sending data
}


void app_main(void)
{
    queue_handle = xQueueCreate(10, sizeof(queue_data_t));
    xTaskCreatePinnedToCore(taskA, "TaskA", 2048, NULL, 1, NULL, 0);
    xTaskCreatePinnedToCore(taskB, "TaskB", 2048, NULL, 1, NULL, 1);

    if (queue_handle == NULL) {
        ESP_LOGE("app_main", "Failed to create queue");
    } else {
        ESP_LOGI("app_main", "Queue created successfully");
    }
}
