#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "pwmlight.h"


// 按键初始化函数，GPIO39为输入，上拉
void Key_Init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << GPIO_NUM_39,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io_conf);
}


// 任务A
// 任务A每500个系统节拍运行一次
// 任务A的优先级为3
// 任务A运行在CPU0上
// 任务A的栈大小为2048字节
void taskA(void* param)
{
    ESP_LOGI("Task A", "按键初始化完成");
    int duty = 512; // 初始占空比
    PWM_Light_SetBright(duty);
    ESP_LOGI("Task A", "光照默认亮度为%d", duty);
    int last_key = 1;
    while (1)
    {
        int key_val = gpio_get_level(GPIO_NUM_39);
        if (last_key == 1 && key_val == 0) { // 检测到按下（下降沿）
            duty += 820; // 10%
            if (duty > 8192) duty = 0;
            PWM_Light_SetBright(duty);
            ESP_LOGI("Task A", "按键按下，占空比=%d", duty);
            vTaskDelay(pdMS_TO_TICKS(20)); // 简单消抖
        }
        last_key = key_val;
        vTaskDelay(pdMS_TO_TICKS(10)); // 轮询间隔
    }
}

void app_main(void)
{
    Key_Init(); // 初始化按键
    PWM_Light_Init(GPIO_NUM_10); // 初始化PWM引脚
    xTaskCreatePinnedToCore(taskA,"Task A", 2048, NULL, 3, NULL, 0);
}
