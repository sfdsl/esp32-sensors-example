#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"

#define GPIO_INPUT_IO_21    21
#define GPIO_INPUT_PIN_SEL  (1ULL << GPIO_INPUT_IO_21)
#define ESP_INTR_FLAG_DEFAULT 0

static QueueHandle_t gpio_evt_queue = NULL;

// 中断服务函数
static void IRAM_ATTR gpio_isr_handler(void* arg)
{
    uint32_t gpio_num = (uint32_t) arg;
    xQueueSendFromISR(gpio_evt_queue, &gpio_num, NULL);
}

// 任务处理函数
static void gpio_task_measureSpeed(void* arg)
{
    uint32_t io_num;
    for (;;) {
        if (xQueueReceive(gpio_evt_queue, &io_num, portMAX_DELAY)) {
            printf("GPIO[%"PRIu32"] intr, val: %d\n", io_num, gpio_get_level(io_num));
        }
    }
}

void measure_speed_init(void)
{
    // 配置GPIO21为输入，上升沿中断，开启上拉
    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_POSEDGE;      // 上升沿中断
    io_conf.mode = GPIO_MODE_INPUT;             // 输入模式
    io_conf.pin_bit_mask = GPIO_INPUT_PIN_SEL;  // 选择GPIO21
    io_conf.pull_down_en = 0;                   // 禁用下拉
    io_conf.pull_up_en = 1;                     // 启用上拉
    gpio_config(&io_conf);
    // 创建队列
    gpio_evt_queue = xQueueCreate(10, sizeof(uint32_t));
    // 创建任务
    xTaskCreate(gpio_task_measureSpeed, "gpio_task_measureSpeed", 2048, NULL, 10, NULL);
    // 安装中断服务
    gpio_install_isr_service(ESP_INTR_FLAG_DEFAULT);
    // 注册中断服务
    gpio_isr_handler_add(GPIO_INPUT_IO_21, gpio_isr_handler, (void*) GPIO_INPUT_IO_21);
}


// void app_main(void)
// {
//     measure_speed_init();
//     // 其他初始化代码...
// }