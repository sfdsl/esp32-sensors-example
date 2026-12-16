#include "uart_rs485_sensor.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "uart_rs485_sensor"
#define USER_UART_NUM UART_NUM_2

// 发送串口命令，获取传感器数据
void uartSend_SensorCmd()
{

    // 01 03 00 01 00 0D D5 CF
    // 创建一个modbus协议数组，多合一传感器的从机地址为0x01，从寄存器0x01开始读取数据，读取6个寄存器地址中的数据，
    // 分别是光照数据和噪音数据。地址01，空气质量寄存器；地址02，温度；地址03，湿度；地址04，人体红外；地址05，PM2.5传感器；地址06，大气压
    // 其中0x01为地址，0x03为功能码，从寄存器0x01开始读取数据，0x00为需要读取的寄存器长度高字节，0x06为需要读取的寄存器长度低字节，0x94为CRC高字节，0x08为CRC低字节
    uint8_t mutiple_sensorData_cmd[8] = {0x01, 0x03, 0x00, 0x01, 0x00, 0x0d, 0xd5, 0xcf};                  // 获取多个传感器数据命令
    uart_write_bytes(USER_UART_NUM, (const char *)mutiple_sensorData_cmd, sizeof(mutiple_sensorData_cmd)); // 发送光照噪声数据.
    vTaskDelay(pdMS_TO_TICKS(1000));                                                                       // 每秒发送一次数据
}

// 多合一传感器返回的数据
//  01 03 0C 00 02 00 14 00 39 00 00 00 08 27 38 55 2B
//  01是从机地址  03是功能码 ；0C：数据长度，
//  00 02  空气质量寄存器
//  00 14 温度
//  00 39 湿度
//  00 00 人体红外
//  00 08 PM2.5传感器
//  27 38 大气压
// 光照噪声传感器返回的数据
// 02 04 04 00 5B 00 36 39 41
// 00 5B 光照强度
// 00 36 噪声
void receiveUart_SensorData_process(uint8_t *data, size_t len, SensorData_t *sensor)
{
    if (data[0] == 0x01 && data[1] == 0x03 && data[2] == 0x1A)
    {

        sensor->temperature = (data[3] << 8) | data[4];
        sensor->humidity = (data[5] << 8) | data[6];
        sensor->windspeed = (data[9] << 8) | data[10];
        sensor->pm25 = (data[23] << 8) | data[24];
        sensor->light_intensity = (data[27] << 8) | data[28];
    }
    else
    {
        ESP_LOGW(TAG, "Unknown data received: %.*s", len, data);
    }

    ESP_LOGI(TAG, "Temperature: %d, Humidity: %d, Wind Speed: %d,PM2.5: %d, Light Intensity: %d",
             sensor->temperature, sensor->humidity, sensor->windspeed, sensor->pm25,
             sensor->light_intensity);
}
