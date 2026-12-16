#include "PM25.h"


static const char *TAG = "PM25";

gpio_num_t PM25LED_PIN = GPIO_NUM_NC; // 推荐初值

void PM25LedInit(gpio_num_t gpio_num)
{
    PM25LED_PIN = gpio_num;
    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_DISABLE;           // 禁用中断
    io_conf.mode = GPIO_MODE_OUTPUT;                 // 设置为输出模式
    io_conf.pin_bit_mask = 1ULL << gpio_num;         // 只配置传入的单个引脚
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;    // 禁用下拉
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE;        // 禁用上拉
    gpio_config(&io_conf);             // 应用配置
    esp_err_t err = gpio_set_level(PM25LED_PIN, 0); // 初始化时LED灯为熄灭状态
    ESP_ERROR_CHECK(err);
}

void PM25LedOn()
{
    gpio_set_level(PM25LED_PIN, 1);  // 设置引脚高电平
}

void PM25LedOff()
{
    gpio_set_level(PM25LED_PIN, 0);  // 设置引脚低电平
}

//获取PM2.5值
// 通过读取ADC通道2的数据来计算PM2.5值
// 公式为：PM2.5 = 0.17 * AD_PM -0.1  mg/m3
// 其中AD_PM是ADC通道2的原始数据
float GetGP2Y(void)
{
    uint32_t AD_PM; 
    float pm; 
    PM25LedOff();
    // 用vTaskDelay替换delay_us，最小粒度为1ms
    vTaskDelay(pdMS_TO_TICKS(1)); // 原delay_us(280)
    AD_PM = get_adc_data(2); //通道2，GPIO3
    vTaskDelay(pdMS_TO_TICKS(1)); // 原delay_us(40)
    PM25LedOn();
    vTaskDelay(pdMS_TO_TICKS(10)); // 原delay_us(9680)
    //ESP_LOGI(TAG, "AD_PM Value: %"PRIu32, AD_PM);
    // 计算PM2.5值
    pm = 0.17*AD_PM-0.1; //转换公式
    if (pm < 0) {
        pm = 0; // 确保PM2.5值不为负
    }
    //ESP_LOGI(TAG, "PM25 Value: %.2f", pm);
    return pm;
}

//求平均值
float Get_GP2Y_Average(uint8_t times)
{
    uint32_t pm_val=0;
    uint8_t t;
    for(t=0;t<times;t++)
    {
        pm_val+=GetGP2Y();
        vTaskDelay(pdMS_TO_TICKS(5)); // 延时5ms，避免过快采样
    }
    return (float)pm_val/times;
}