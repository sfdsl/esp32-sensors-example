#ifndef _UART_RADAR_H
#define _UART_RADAR_H


#include "driver/gpio.h"
#include "esp_log.h"

int16_t radar_readSpeedValue(void);
void receiveUart_RadarData_process(uint8_t *data, size_t len,float *radarData);

#endif