#ifndef _UART_RS485_SENSOR_H
#define _UART_RS485_SENSOR_H

#include "driver/gpio.h"


typedef struct{
    uint16_t temperature; // 温度
    uint16_t humidity;    // 湿度
    uint16_t windspeed;       // 风速
    uint16_t pm25;        //PM2.5
    uint16_t light_intensity; // 光照强度
    float radar_speed;  //雷达测速 
}SensorData_t;


void receiveUart_SensorData_process(uint8_t *data, size_t len,SensorData_t *sensor);
void uartSend_SensorCmd();


#endif // _UART_RS485_SENSOR_H



