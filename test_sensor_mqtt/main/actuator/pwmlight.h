#ifndef _PWMLIGHT_H_
#define _PWMLIGHT_H_

#include <driver/gpio.h>


void PWM_Light_Init(gpio_num_t pwm_pin);
void PWM_Light_SetBright(int bright);


#endif

