/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/rmt_tx.h"
#include "led_ws2812.h"
#include "dht11.h"
#include "bh1750.h"
#include "driver/i2c.h"
#include "esp_err.h"

#define WS2812_GPIO_NUM GPIO_NUM_48  // GPIO管脚 ws2812控制引脚
#define WS2812_LED_NUM 1

/** HSV转RGB ，暂无用到
 * @param h:色调(0-360) s饱和度(0-100) v亮度(0-100)
 * @param rgb
 * @return 无
 */
void led_strip_hsv2rgb(uint32_t h, uint32_t s, uint32_t v, uint32_t *r, uint32_t *g, uint32_t *b)
{
    h %= 360; // h -> [0,360]
    uint32_t rgb_max = v * 2.55f;
    uint32_t rgb_min = rgb_max * (100 - s) / 100.0f;

    uint32_t i = h / 60;
    uint32_t diff = h % 60;

    // RGB adjustment amount by hue
    uint32_t rgb_adj = (rgb_max - rgb_min) * diff / 60;

    switch (i)
    {
    case 0:
        *r = rgb_max;
        *g = rgb_min + rgb_adj;
        *b = rgb_min;
        break;
    case 1:
        *r = rgb_max - rgb_adj;
        *g = rgb_max;
        *b = rgb_min;
        break;
    case 2:
        *r = rgb_min;
        *g = rgb_max;
        *b = rgb_min + rgb_adj;
        break;
    case 3:
        *r = rgb_min;
        *g = rgb_max - rgb_adj;
        *b = rgb_max;
        break;
    case 4:
        *r = rgb_min + rgb_adj;
        *g = rgb_min;
        *b = rgb_max;
        break;
    default:
        *r = rgb_max;
        *g = rgb_min;
        *b = rgb_max - rgb_adj;
        break;
    }
}
/*
任务A出现了栈溢出(stack overflow)错误。原因是：
任务A中使用了浮点运算和较多的局部变量
led_strip_hsv2rgb() 函数中的浮点运算会占用较多栈空间
循环中的日志打印也会占用栈空间
*/
// 任务A：控制WS2812 LED灯带
void taskA(void *arg)
{
    uint16_t index = 0;
    // 初始化WS2812
    ws2812_strip_handle_t ws2812_handle = NULL;
    ws2812_init(WS2812_GPIO_NUM, WS2812_LED_NUM, &ws2812_handle);
    while (1)
    {
        uint32_t r, g, b;
        vTaskDelay(pdMS_TO_TICKS(500));
        for (index = 0; index < 100; index++)
        {
            led_strip_hsv2rgb(0, 100, index, &r, &g, &b);
            // ESP_LOGI("LED", "RGB: %ld %ld %ld", r, g, b);
            ws2812_write(ws2812_handle, 0, r, g, b);
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
}

// 任务B：读取DHT11传感器数据
void taskB(void *arg)
{
    int temp_x10 = 0, humidity = 0;

    while (1)
    {
        ESP_LOGI("TaskB", "Running Task B");
        if (DHT11_StartGet(&temp_x10, &humidity))
        {
            ESP_LOGI("DHT11", "Temperature: %d.%d C, Humidity: %d%%", temp_x10 / 10, temp_x10 % 10, humidity);
        }
        else
        {
            ESP_LOGE("DHT11", "Failed to read data from DHT11 sensor");
        }
        vTaskDelay(pdMS_TO_TICKS(2000)); // 每2秒读取一次
    }
}

void taskC(void *arg)
{
    uint8_t data[2];
    int ret = ESP_OK;
    const char *TAG = "i2c-bh1750";
    ESP_ERROR_CHECK(i2c_master_init());
    ESP_LOGI("i2c-bh1750", "I2C initialized successfully\n");
    /*2. POWER ON*/
    ret = bh1750_send(BH1750_POWER_ON);
    if (ret != 0)
        ESP_LOGI(TAG, "ret = %X\n", ret);

    ESP_LOGI(TAG, "start test\n");
    ESP_LOGI(TAG, "cmd: reset\n");
    bh1750_send(BH1750_RESET);

    int test = 1;
    while (1)
    {
     
        // ESP_LOGI(TAG, "test %d\n",test);
        bh1750_read_light(data);

        ESP_LOGI(TAG, "%s\t%d \t0x[%02x%02x] [%d]", __FUNCTION__, test, data[0], data[1], data[0] * 0x100 + data[1]);

        test++;
        vTaskDelay(pdMS_TO_TICKS(500)); // 每0.1秒读取一次
    }
    ESP_ERROR_CHECK(i2c_driver_delete(I2C_MASTER_NUM));
    ESP_LOGI(TAG, "I2C unitialized successfully");
}


void app_main(void)
{
    DHT11_Init(GPIO_NUM_4);

    // 创建任务A
    xTaskCreate(taskA, "taskA", 8192, NULL, 5, NULL);
    // 创建任务B
    xTaskCreate(taskB, "taskB", 2048, NULL, 5, NULL);
    // 创建任务C
    xTaskCreate(taskC, "taskC", 2048, NULL, 5, NULL);

    ESP_LOGI("app_main", "任务创建成功");
}
