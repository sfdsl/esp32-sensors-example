#ifndef _MQTT_TASK_H_
#define _MQTT_TASK_H_


#include "freertos/FreeRTOS.h"

void mqtt_task(void *arg);


typedef struct {
    uint8_t    light;
    char *voice_text; // 语音指令文本
    uint8_t    cmdPriority; // 优先级
}ControlCmd_t;

ControlCmd_t get_control_cmd(void);

void clearMQTTCmd(void);

#endif // _MQTT_TASK_H_