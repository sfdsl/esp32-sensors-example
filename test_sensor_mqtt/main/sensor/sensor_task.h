#ifndef _SENSOR_TASK_H_
#define _SENSOR_TASK_H_
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "sensor/bh1750.h"
#include "sensor/dht11.h"
#include "sensor/PM25.h"
#include "sensor/uart2.h"
#include "sensor/adc.h"


typedef struct {
    
    float lux;
    int temp_x10;
    int humidity;
    float pm25_value;
    uint32_t bat_value;
    uint32_t mq2_value;
    bool is_radar_detected;
} Sensor_data_t;// 传感器数据结构体


void sensor_task(void *arg);

extern SemaphoreHandle_t print_mux;// 信号量，用于任务间同步
Sensor_data_t get_sensor_data(void); // 获取传感器数据

#endif