#ifndef _UART_RS485_SENSOR_H
#define _UART_RS485_SENSOR_H

#include "driver/gpio.h"


typedef struct{
    uint16_t temperature; // 温度
    uint16_t humidity;    // 湿度
    uint16_t light_intensity; // 光照强度
    uint16_t soil_moisture;   // 土壤含水率
    uint16_t soil_temperature; // 土壤温度
    uint16_t soil_ec;         // 土壤电导率
    uint16_t soil_ph;         // 土壤PH
    uint16_t soil_nitrogen;   // 土壤氮含量
    uint16_t soil_phosphorus; // 土壤磷含量
    uint16_t soil_potassium;  // 土壤钾含量
    uint16_t fertility;       // 肥力
}SensorData_t;


void receiveUart_LightHumiTempSensorData_process(uint8_t *data, size_t len,SensorData_t *sensor);
void uartSend_LightHumiTempSensorCmd();
void receiveUart_EightInOneSensorData_process(uint8_t *data, size_t len, SensorData_t *sensor);
void uartSend_EightInOneSensorCmd();


#endif // _UART_RS485_SENSOR_H



