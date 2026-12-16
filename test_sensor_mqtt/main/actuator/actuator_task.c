#include "actuator_task.h"
#include "mqtt/mqtt_task.h"
#include "actuator/pwmlight.h"
#include "sensor/sensor_task.h"
#include "esp_log.h"

//控制PWM灯光亮度
/*
    控制逻辑
    关于调光的操作，
    语音控制----优先级最高
    前端控制----优先级中等
    人数识别控制----优先级第三
    外界光强控制延迟10秒检测----优先级第四
    雷达监测智能测量单个物体的具体，可以检测无人。（作为辅助判断人体检测）
    比如说：摄像头检测到无人，可以先查询雷达是否无人。如果超速，语音调试
    优先执行优先级高的操作，低优先级的操作不执行
*/
void  PWMLight_task(void *arg)
{
    while (1)
    {
        // // 语音控制优先级最高
        // if (is_voice_cmd_active()) {
        //     // 执行语音控制调光
        //     // set_pwm_light(voice_cmd_value);
        //     ESP_LOGI(TAG, "调光方式：语音控制");
        //     return;
        // }

        // 前端控制优先级中等
        ControlCmd_t cmd= get_control_cmd(); // 获取控制命令
        if (cmd.cmdPriority==2) {
            // 执行前端控制调光
            uint8_t percent = cmd.light; // 获取前端控制的灯光值
            if (percent > 100)
                percent = 100;
            int pwm_value = percent * 8191 / 100; // 13位分辨率
            PWM_Light_SetBright(pwm_value);
            // xSemaphoreTake(print_mux, portMAX_DELAY); // 获取信号量
            // ESP_LOGW("PWMLight_task", "前端控制当前灯光亮度: %d%% (pwm=%d)", percent, pwm_value);
            // xSemaphoreGive(print_mux); // 释放信号量
            goto TASK_DELAY;
            continue; // 让任务继续循环，不要return
        }


        // // 人数识别控制
        // if (is_people_detected()) {
        //     // set_pwm_light(people_detect_value);
        //     ESP_LOGI(TAG, "调光方式：人数识别控制");
        //     return;
        // }

        // // 外界光强控制（延迟10秒检测）
        // if (is_light_condition_triggered()) {
        //     // set_pwm_light(light_sensor_value);
        //     ESP_LOGI(TAG, "调光方式：外界光强控制");
        //     return;
        // }

        // // 辅助判断：雷达检测
        // if (!is_people_detected() && !is_radar_detected()) {
        //     // set_pwm_light(0); // 无人，关闭灯光
        //     ESP_LOGI(TAG, "调光方式：雷达辅助无人检测");
        //     return;
        // }
    TASK_DELAY:
        vTaskDelay(pdMS_TO_TICKS(100)); // 每次循环都要延时   
    }
     vTaskDelete(NULL);//任务函数结尾加 vTaskDelete(NULL);，防止退出后出错。
}
/*

 
*/