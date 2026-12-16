#ifndef _UART2_H_
#define _UART2_H_

#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

float get_radar_speed();
void uart_event_task(void *pvParameters);
void uart2_init(void);

#ifdef __cplusplus
}
#endif

#endif // _UART2_H_