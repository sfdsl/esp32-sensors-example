#ifndef _UART_RS485_SENSOR_H
#define _UART_RS485_SENSOR_H

#include "driver/gpio.h"


typedef struct{
    uint16_t air_quality; // 空气质量    
    uint16_t temperature; // 温度
    uint16_t humidity; // 湿度
    uint16_t human_infrared; // 人体红外
    uint16_t pm25;
    uint16_t atmospheric_pressure; // 大气压
    uint16_t light_intensity; // 光照强度
    uint16_t noise_level; // 噪声级别
    float radar_speed;  //雷达测速 
}SensorData_t;


void receiveUart_SensorData_process(uint8_t *data, size_t len,SensorData_t *sensor);
void uartSend_SensorCmd();


#endif // _UART_RS485_SENSOR_H



