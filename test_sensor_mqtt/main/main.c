#include <stdio.h>
#include "mqtt/mqtt_task.h"
#include "config.h"
#include "sensor_task.h"
#include "actuator_task.h"
#include "actuator/pwmlight.h"
static const char *TAG = "app-main";


void app_main(void)
{
    print_mux = xSemaphoreCreateMutex(); // 创建信号量   二值信号量
    BH1750_Init(BH1750_SDA_GPIO, BH1750_SCL_GPIO);
    DHT11_Init(DHT11_GPIO); // 初始化DHT11传感器
    PWM_Light_Init(GPIO_NUM_10); // 初始化PWM引脚
    PM25LedInit(PM25_LED_GPIO); // 初始化PM2.5 LED控制引脚
    uart2_init(); // 初始化UART2
    vTaskDelay(180 / portTICK_PERIOD_MS); // 修改为portTICK_PERIOD_MS

    // 1. 创建任务
    xTaskCreatePinnedToCore(PWMLight_task, "PWMLight_task", 4096, NULL, 5, NULL, 1);//PWM灯光控制任务
    xTaskCreatePinnedToCore(uart_event_task, "uart", 4096, NULL, 1, NULL, 1);//雷达数据接收任务
    xTaskCreatePinnedToCore(task_getADCValue, "task_getADCValue", 4096, NULL, 2, NULL, 0);// ADC任务  ok
    xTaskCreatePinnedToCore(sensor_task, "sensor_task", 4096, NULL, 3, NULL, 0);// 传感器任务  
    xTaskCreatePinnedToCore(mqtt_task, "mqtt_task", 4096, NULL, 4, NULL, 0); // MQTT任务

    if (print_mux == NULL) {
        ESP_LOGE(TAG, "Failed to create print_mux semaphore");
    }

}

