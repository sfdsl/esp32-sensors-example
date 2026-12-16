#ifndef _UART2_H_
#define _UART2_H_

#include "driver/gpio.h"

typedef struct {
    uint16_t pwm_value;
    uint8_t led_on;
} radar_message_t;


radar_message_t  get_pwm_value(void);
bool is_radar_detected();
void uart_event_task(void *pvParameters);

void uart2_init(void);

#endif // _UART2_H_