#include "sensor_task.h"

SemaphoreHandle_t print_mux = NULL;// 信号量，用于任务间同步


Sensor_data_t sensor_data = {0};


//传感器任务
/*
温度、湿度、光照、PM2.5、MQ2、电池电压、LD2540雷达

传感器数据采集任务
*/
void sensor_task(void *arg)
{
    int cnt = 0;
    while (1)
    {
        ESP_LOGI("sensor_task", "test cnt: %d", cnt++);
        sensor_data.lux = bh1750_read_light();
        sensor_data.pm25_value= Get_GP2Y_Average(5);// 获取PM2.5传感器数据
        sensor_data.bat_value=get_adc_data(0); // 获取电池电压
        sensor_data.mq2_value=get_adc_data(1); // 获取MQ2传感器数据

        // 任务可以等待是否取得信号量，再去继续执行后续操作，保证资源的正确访问，当使用完信号量后，需要释放信号量。
        xSemaphoreTake(print_mux, portMAX_DELAY); // 获取信号量
        sensor_data.is_radar_detected = is_radar_detected(); // 检测雷达状态

        ESP_LOGI("sensor_task", "sensor val: %.2f\n", sensor_data.lux);
        // 读取DHT11传感器数据
         if (DHT11_StartGet(&sensor_data.temp_x10, &sensor_data.humidity))
        {
              ESP_LOGI("sensor_task", "温度: %d.%d, 湿度: %d", sensor_data.temp_x10 / 10, sensor_data.temp_x10 % 10, sensor_data.humidity);
        }
        ESP_LOGI("sensor_task", "pm2.5传感器值 val: %.2f\n", sensor_data.pm25_value);
        ESP_LOGI("sensor_task", "bat电池电压: %"PRIu32, sensor_data.bat_value);
        ESP_LOGI("sensor_task", "MQ2传感器值: %"PRIu32, sensor_data.mq2_value);
        ESP_LOGI("sensor_task", "雷达状态: %s", sensor_data.is_radar_detected ? "检测到物体" : "未检测到物体");

        xSemaphoreGive(print_mux);             // 释放信号量
        vTaskDelay(pdMS_TO_TICKS(500));       // 修改为portTICK_PERIOD_MS
    }
    //vSemaphoreDelete(print_mux); // 删除信号量
    vTaskDelete(NULL);
}

Sensor_data_t get_sensor_data(void)
{ 
    return sensor_data;// 获取传感器数据
}


