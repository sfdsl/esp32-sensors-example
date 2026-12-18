#include <stddef.h>
#include <stdint.h>
#include "uart_rs485_sensor.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "uart_rs485_sensor"
#define USER_UART_NUM UART_NUM_2

static int modbus_crc_valid(const uint8_t *data, size_t len)
{
    if (len < 5)
    {
        return 0;
    }

    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len - 2; i++)
    {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++)
        {
            if (crc & 0x0001)
            {
                crc = (uint16_t)((crc >> 1) ^ 0xA001);
            }
            else
            {
                crc = (uint16_t)(crc >> 1);
            }
        }
    }

    uint16_t received_crc = (uint16_t)(data[len - 2] | ((uint16_t)data[len - 1] << 8));
    return crc == received_crc;
}

// 发送串口命令，获取温湿度光照传感器数据
void uartSend_LightHumiTempSensorCmd()
{
    // 01 03 00 00 00 08 44 0C
    uint8_t mutiple_sensorData_cmd[8] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x08, 0x44, 0x0c};                  // 地址0x01，读取8个寄存器
    uart_write_bytes(USER_UART_NUM, (const char *)mutiple_sensorData_cmd, sizeof(mutiple_sensorData_cmd)); // 发送光照温湿度数据请求
}

// 温湿度光照传感器返回的数据（readme 示例）
//  Rx:170-01 03 10 01 67 00 BD 00 00 00 00 00 00 00 00 00 00 00 6F EF B3
// 其中01是地址码，03是功能码，数据长度10，16个字节；
// 湿度：01 67 ，0x0167(十六进制)=359（十进制）=》湿度=35.9%RH
// 温度：00 BD，0x00BD(十六进制)=189（十进制）=》温度=18.9℃
// 光照值：00 6F，0x006F(十六进制)=111（十进制）=》光照值=111Lux
// 当温度低于 0℃时，温度数据以补码的形式上传。
// 如温度：FF9B H（十六进制） = -101（十进制）=> 温度 = -10.1℃

void receiveUart_LightHumiTempSensorData_process(uint8_t *data, size_t len, SensorData_t *sensor)
{
    if (len >= 21 && data[0] == 0x01 && data[1] == 0x03 && data[2] == 0x10 &&
        modbus_crc_valid(data, len))
    {
        sensor->humidity = (data[3] << 8) | data[4];
        sensor->temperature = (uint16_t)(int16_t)((data[5] << 8) | data[6]);
        sensor->light_intensity = (data[17] << 8) | data[18];

        ESP_LOGI(TAG, "Temperature: %d, Humidity: %d, Light Intensity: %d",
                 (int16_t)sensor->temperature, sensor->humidity, sensor->light_intensity);
    }
    else
    {
        ESP_LOGW(TAG, "Invalid light/humidity/temperature frame");
        ESP_LOG_BUFFER_HEX(TAG, data, len);
    }
}


// 发送串口命令，获取土壤多合一传感器数据
void uartSend_EightInOneSensorCmd()
{
    // 02 03 00 00 00 05 85 FA
    uint8_t mutiple_sensorData_cmd[8] = {0x02, 0x03, 0x00, 0x00, 0x00, 0x05, 0x85, 0xfa};                  // 地址0x02，读取5个寄存器
    uart_write_bytes(USER_UART_NUM, (const char *)mutiple_sensorData_cmd, sizeof(mutiple_sensorData_cmd)); // 发送土壤数据请求
}


// 土壤多合一传感器返回的数据（readme 示例）
// Rx:099-02 03 0A 00 62 00 9F 00 00 00 3B 00 00 8E D3
// 其中02是地址，03是功能码，数据长度0A，10个字节；
// 湿度：0062，0x0062(十六进制)=98（十进制）=》湿度=9.8%RH
// 温度：009F，0x009F(十六进制)=159（十进制）=》温度=15.9℃
// PH值：003B，0x003B(十六进制)=59（十进制）=》PH值=5.9
// 当温度低于 0℃时，温度数据以补码的形式上传。
// 如温度：FF9B H（十六进制） = -101（十进制）=> 温度 = -10.1℃

void receiveUart_EightInOneSensorData_process(uint8_t *data, size_t len, SensorData_t *sensor)
{
    if (len >= 15 && data[0] == 0x02 && data[1] == 0x03 && data[2] == 0x0A &&
        modbus_crc_valid(data, len))
    {
        sensor->soil_moisture = (data[3] << 8) | data[4];
        sensor->soil_temperature = (uint16_t)(int16_t)((data[5] << 8) | data[6]);
        sensor->soil_ph = (data[9] << 8) | data[10];

        ESP_LOGI(TAG, "Soil Moisture: %d, Soil Temperature: %d, Soil PH: %d",
                 sensor->soil_moisture, (int16_t)sensor->soil_temperature, sensor->soil_ph);
    }
    else
    {
        ESP_LOGW(TAG, "Invalid soil sensor frame");
        ESP_LOG_BUFFER_HEX(TAG, data, len);
    }
}
