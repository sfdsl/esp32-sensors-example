#include "esp_log.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
/*
 * @file pwmlight.cc
 * @brief PWM灯光控制实现
 */

static gpio_num_t s_pwm_pin = GPIO_NUM_NC;
static ledc_channel_t s_ledc_channel = LEDC_CHANNEL_0;
static ledc_timer_t s_ledc_timer = LEDC_TIMER_0;


// PWM IO引脚初始化
void PWM_Light_Init(gpio_num_t pwm_pin)
{
    s_pwm_pin = pwm_pin;

    // 配置 LEDC 定时器
    ledc_timer_config_t ledc_timer = {
        .speed_mode       = LEDC_LOW_SPEED_MODE,
        .duty_resolution  = LEDC_TIMER_13_BIT, // 0~8192
        .timer_num        = s_ledc_timer,
        .freq_hz          = 500,              // 500 Hz
        .clk_cfg          = LEDC_AUTO_CLK,
        .deconfigure      = false
    };

    ESP_ERROR_CHECK(ledc_timer_config(&ledc_timer));

    // 配置 LEDC 通道
    ledc_channel_config_t ledc_channel = {
        .gpio_num       = s_pwm_pin,
        .speed_mode     = LEDC_LOW_SPEED_MODE,
        .channel        = s_ledc_channel,
        .intr_type      = LEDC_INTR_DISABLE,
        .timer_sel      = s_ledc_timer,
        .duty           = 0,
        .hpoint         = 0,
        .sleep_mode     = LEDC_SLEEP_MODE_NO_ALIVE_NO_PD,
        .flags          = { .output_invert = 0 }
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ledc_channel));
}


// 设置PWM灯光亮度
// bright: 0~8191（10位分辨率）
void PWM_Light_SetBright(int bright)
{
    if (bright < 0) bright = 0;
    if (bright > 8191) bright = 8191;
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, s_ledc_channel, bright));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, s_ledc_channel));
}