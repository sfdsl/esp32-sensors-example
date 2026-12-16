#include "uart_rs485_sensor.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "uart_rs485_sensor"
#define USER_UART_NUM UART_NUM_2

// 发送串口命令，获取传感器数据
void uartSend_LightHumiTempSensorCmd()
{
    // 03 03 00 00 00 08 45 EE
    uint8_t mutiple_sensorData_cmd[8] = {0x03, 0x03, 0x00, 0x00, 0x00, 0x08, 0x45, 0xee};                  // 获取多个传感器数据命令
    uart_write_bytes(USER_UART_NUM, (const char *)mutiple_sensorData_cmd, sizeof(mutiple_sensorData_cmd)); // 发送光照噪声数据.
}

// 温湿度光照传感器返回的数据
//  Rx:001-03 03 10 02 E0 01 01 00 00 00 00 00 00 00 00 00 00 01 E3 BE 91
// 其中03是地址码，03是功能码，数据长度10，16个字节；
// 湿度：02 E0 ，0x02E0(十六进制)=736（十进制）=》湿度=73.6%RH
// 温度： 01 01，0x101（十六进制）=257（十进制）=》温度=25.7℃
// 当温度低于 0℃时，温度数据以补码的形式上传。
// 如温度：FF9B H（十六进制） = -101（十进制）=> 温度 = -10.1℃

void receiveUart_LightHumiTempSensorData_process(uint8_t *data, size_t len, SensorData_t *sensor)
{
    if (data[0] == 0x03 && data[1] == 0x03 && data[2] == 0x10)
    {
        sensor->humidity = (data[3] << 8) | data[4];
        sensor->temperature = (data[5] << 8) | data[6];
        sensor->light_intensity = (data[17] << 8) | data[18];
    }
    else
    {
        ESP_LOGW(TAG, "Unknown data received: %.*s", len, data);
    }

    ESP_LOGI(TAG, "Temperature: %d, Humidity: %d, Light Intensity: %d",
             sensor->temperature, sensor->humidity, sensor->light_intensity);
}


// 发送串口命令，获取八合一土壤传感器数据
void uartSend_EightInOneSensorCmd()
{
    // 02 03 00 00 00 0D 84 3C
    uint8_t mutiple_sensorData_cmd[8] = {0x02, 0x03, 0x00, 0x00, 0x00, 0x0D, 0x84, 0x3C};                  // 获取多个传感器数据命令
    uart_write_bytes(USER_UART_NUM, (const char *)mutiple_sensorData_cmd, sizeof(mutiple_sensorData_cmd)); // 发送光照噪声数据.
}


// 八合一土壤传感器返回的数据
//Rx:065-02 03 1A 02 4D 01 4A 00 6A 00 42 00 04 00 07 00 11 00 3A 00 35 07 08 00 00 00 05 00 16 70 8C
//其中02是地址码，03是功能码，数据长度1A，26个字节；
//土壤含水率：02 4D ，0x024D(十六进制)=589（十进制）=》土壤含水率=58.9%
//土壤温度：  01 4A，0x014A（十六进制）=330（十进制）=》土壤温度=33.0℃
//土壤电导率：00 6A，0x006A（十六进制）=106（十进制）=》土壤EC=106us/cm
//土壤PH：00 42，0x0042（十六进制）=66（十进制）=》土壤PH=6.6
//土壤氮含量暂存值：00 04，0x0004（十六进制）=4（十进制）=》土壤氮含量暂存值=4mg/L
//土壤磷含量暂存值：00 07，0x0007（十六进制）=7（十进制）=》土壤磷含量暂存值=7mg/L
//土壤钾含量暂存值：00 11，0x0011（十六进制）=17（十进制）=》土壤钾含量暂存值=17mg/L
//00 3A 
//00 35
//07 08
//00 00
//00 05
//肥力：00 16，0x0016（十六进制）=22（十进制）=》肥力=22mg/L

void receiveUart_EightInOneSensorData_process(uint8_t *data, size_t len, SensorData_t *sensor)
{ 

    if(data[0]==0x02 && data[1]==0x03 && data[2]==0x1A)
    {
        sensor->soil_moisture = (data[3] << 8) | data[4];   
        sensor->soil_temperature = (data[5] << 8) | data[6];
        sensor->soil_ec = (data[7] << 8) | data[8];
        sensor->soil_ph = (data[9] << 8) | data[10];
        sensor->soil_nitrogen = (data[11] << 8) | data[12];
        sensor->soil_phosphorus = (data[13] << 8) | data[14];
        sensor->soil_potassium = (data[15] << 8) | data[16];
        sensor->fertility = (data[27] << 8) | data[28];
    }else
    {
        ESP_LOGW(TAG, "Unknown data received: %.*s", len, data);
    }

    ESP_LOGI(TAG, "Soil Moisture: %d, Soil Temperature: %d, Soil EC: %d, Soil PH: %d, Soil Nitrogen: %d, Soil Phosphorus: %d, Soil Potassium: %d, Fertility: %d",
             sensor->soil_moisture, sensor->soil_temperature, sensor->soil_ec, sensor->soil_ph, sensor->soil_nitrogen, sensor->soil_phosphorus, sensor->soil_potassium, sensor->fertility);
}
