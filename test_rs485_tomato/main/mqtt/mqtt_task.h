#ifndef _MQTT_TASK_H_
#define _MQTT_TASK_H_


#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

//单片机接收的传感器数据结构体
typedef struct {
    uint16_t lux;            // 光照强度
    uint16_t temp;           // 温度
    uint16_t humidity;       // 湿度
    uint16_t pm25_value;     // PM2.5值
    uint16_t wind_speed;     // 风速
    uint8_t personNum;       //人数
    uint8_t lamp_level;      // 灯光亮度
    uint8_t led_level;       // LED显示屏亮度
    uint8_t program_num;     // 节目编号
    bool fall_flag;          //跌倒标志位
    bool help_flag;          //求救标志位
} Sensor_data_t;            // 传感器数据结构体


//单片机发布的控制命令结构体
typedef struct {
    bool       help_flag;     // 求救标志位  
    uint8_t    lamp_level;    // 灯光亮度
    uint8_t    led_level;     // LED显示屏亮度
    uint8_t    program_num;   // 节目编号
    uint16_t   radar;        // 雷达速度，单位是km/h，扩大了10倍
}ControlCmd_t;


ControlCmd_t get_control_cmd(void);
extern SemaphoreHandle_t print_mux; // 信号量，用于任务间同步
void clearMQTTCmd(void);

void mqtt_task(void *arg);
void publish_touch_event(uint8_t channel, uint8_t song);
void publish_pat_event(bool pat_active);
void publish_sensor_data(uint16_t air_temperature, uint16_t air_humidity,
                         uint16_t light_intensity, uint16_t soil_moisture,
                         uint16_t soil_temperature, uint16_t soil_ph);

#ifdef __cplusplus
}
#endif


#endif // _MQTT_TASK_H_