#ifndef _PM25_H_
#define _PM25_H_

#include <string.h>
#include <stdio.h>
#include "driver/gpio.h"
#include "adc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"


// 初始化PM2.5 LED控制引脚为输出模式
void PM25LedInit(gpio_num_t gpio_num);

float Get_GP2Y_Average(uint8_t times);

#endif //