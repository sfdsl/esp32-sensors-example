#include "uart_radar.h"
#include "esp_log.h"

#define TAG "RADAR"

//接收雷达返回的数据的串口，解析出速度值
//读取串口，解析返回值，通过UART2将处理结果函数返回
void receiveUart_RadarData_process(uint8_t *data, size_t len, float *radarData)
{
    //返回的数据格式: "V+001.8",其中001.8是速度，单位km/h，需要提取该数值
    //+表示来向目标，-表示背向目标
    //int16_t result = 0;  V+001.7
    if (data[0] != 'V')
        return;
    if ((data[1] == '-') || (data[1] == '+')) //Vxxx.x,不带方向为无目标
    {
        *radarData = atof( (const char *)(&data[2]) ); //转换为速度，单位km/h
        if (data[1] == '-') //背向目标方向
            *radarData = -*(radarData);
    }  
    ESP_LOGI(TAG, "车速 = %.2f\r\n", *radarData);
}











