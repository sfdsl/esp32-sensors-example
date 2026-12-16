#include "uart_rs485_sensor.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"


#define TAG "uart_rs485_sensor"
#define USER_UART_NUM UART_NUM_2


//发送串口命令，获取传感器数据
void uartSend_SensorCmd()
{
    //创建一个modbus协议数组，光照噪声传感器的从机地址为0x02，从寄存器0x64开始读取数据，读取2个寄存器地址中的数据，分别是光照数据和噪音数据。
    //其中0x02为地址，0x04为功能码，从寄存器0x64开始读取数据，0x00为需要读取的寄存器长度高字节，0x02为需要读取的寄存器长度低字节，0x30为CRC高字节，0x27为CRC低字节
    uint8_t light_noise_cmd[8] = {0x02,0x04,0x00,0x64,0x00,0x02,0x30,0x27};//获取光照噪声命令
    //01 03 00 01 00 06 94 08
    //创建一个modbus协议数组，多合一传感器的从机地址为0x01，从寄存器0x01开始读取数据，读取6个寄存器地址中的数据，
    //分别是光照数据和噪音数据。地址01，空气质量寄存器；地址02，温度；地址03，湿度；地址04，人体红外；地址05，PM2.5传感器；地址06，大气压
    //其中0x01为地址，0x03为功能码，从寄存器0x01开始读取数据，0x00为需要读取的寄存器长度高字节，0x06为需要读取的寄存器长度低字节，0x94为CRC高字节，0x08为CRC低字节
    uint8_t mutiple_sensorData_cmd[8] = {0x01,0x03,0x00,0x01,0x00,0x06,0x94,0x08};   //获取多个传感器数据命令
    uart_write_bytes(USER_UART_NUM, (const char *)light_noise_cmd, sizeof(light_noise_cmd));//发送光照噪声数据.
    vTaskDelay(pdMS_TO_TICKS(1000)); // 每秒发送一次数据
    uart_write_bytes(USER_UART_NUM, (const char *)mutiple_sensorData_cmd, sizeof(mutiple_sensorData_cmd)); //发送多个传感器数据
    vTaskDelay(pdMS_TO_TICKS(1000)); // 每秒发送一次数据
}

//多合一传感器返回的数据
// 01 03 0C 00 02 00 14 00 39 00 00 00 08 27 38 55 2B
// 01是从机地址  03是功能码 ；0C：数据长度，
// 00 02  空气质量寄存器
// 00 14 温度
// 00 39 湿度
// 00 00 人体红外
// 00 08 PM2.5传感器
// 27 38 大气压
//光照噪声传感器返回的数据
//02 04 04 00 5B 00 36 39 41 
//00 5B 光照强度  
//00 36 噪声
void receiveUart_SensorData_process(uint8_t *data, size_t len,SensorData_t *sensor)
{
    if(data[0] == 0x01 && data[1] == 0x03 && data[2] == 0x0C)
    {
        sensor->air_quality = (data[3]<<8) | data[4];
        sensor->temperature =(data[5]<<8) | data[6];
        sensor->humidity = (data[7]<<8) | data[8];
        sensor->human_infrared =(data[9]<<8) | data[10];
        sensor->pm25 = (data[11]<<8) | data[12];
        sensor->atmospheric_pressure = (data[13]<<8) | data[14];
    }
    else if(data[0] == 0x02 && data[1] == 0x04 && data[2] == 0x04)
    {
        sensor->light_intensity = (data[3]<<8) | data[4];
        sensor->noise_level = (data[5]<<8) | data[6];
    }
    else
    {
        ESP_LOGW(TAG, "Unknown data received: %.*s", len, data);
    }

    ESP_LOGI(TAG, "Air Quality: %d, Temperature: %d, Humidity: %d, Human Infrared: %d, PM2.5: %d, Atmospheric Pressure: %d, Light Intensity: %d, Noise Level: %d",
             sensor->air_quality, sensor->temperature, sensor->humidity, sensor->human_infrared,
             sensor->pm25, sensor->atmospheric_pressure, sensor->light_intensity, sensor->noise_level);
}

