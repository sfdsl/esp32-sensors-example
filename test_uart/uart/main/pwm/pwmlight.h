#ifndef _PWMLIGHT_H_
#define _PWMLIGHT_H_

#include <driver/gpio.h>



/** PWM IO引脚初始化
 * @param pwm_pin GPIO引脚
 * @return 无
*/
void PWM_Light_Init(gpio_num_t pwm_pin);

/** 设置PWM灯光亮度
 * @param bright 亮度值
 * @return 无
*/
void PWM_Light_SetBright(int bright);

#endif