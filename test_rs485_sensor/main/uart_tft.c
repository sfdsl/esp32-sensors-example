#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "uart_tft.h"

#define TAG "uart_tft"
#define USER_UART_NUM UART_NUM_2
#define UART_BUFFER_SIZE 20

// 设置SOS标志位
// 如果需要在其他文件中使用这个函数，请确保包含了此头文件
static bool sos_flag = false;

void set_sos_flag(bool flag)
{
    sos_flag = flag;
}

// 获取SOS标志位
bool get_sos_flag(void)
{
    return sos_flag;
}


/*
函数功能:浮点数到十六进制转换，自定义的数据转换
例如：44.51 转换成  0x1163
参数：输入一个浮点型数据floatNum，然后将其转换成16进制的数据，
            并且存储到byteArry字节数组中
返回值：无
*/
void FloatTypeToBytes(float floatNum, unsigned char *byteArry)
{
    uint32_t NumTemp = 0;
    NumTemp = (uint32_t)(floatNum * 100);
    byteArry[0] = (uint8_t)(NumTemp >> 24);
    byteArry[1] = (uint8_t)(NumTemp >> 16);
    byteArry[2] = (uint8_t)(NumTemp >> 8);
    byteArry[3] = (uint8_t)NumTemp;
}


void uart_send_floatNum(uint8_t cmd, float data)
{
    uint8_t buffer[10]; //5A A5 07 82 10 04 00 00 13 11
    buffer[0] = 0x5a; // 帧头
    buffer[1] = 0xa5;
    buffer[2] = 0x07;  // 数据长度
    buffer[3] = 0x82; // 写命令 
    buffer[4] = 0x10; 
    buffer[5] = cmd; 
    FloatTypeToBytes(data, &buffer[6]);
    uart_write_bytes(USER_UART_NUM, (const char *)buffer, sizeof(buffer));
}


// 发送指令
void uart_send_TFTcmd(uint8_t cmd, uint16_t data, size_t len)
{
    // 发送指令到串口屏幕
    // cmd: 指令字节
    // data: 数据字节
    uint8_t buffer[UART_BUFFER_SIZE];
    buffer[0] = 0x5a; // 帧头
    buffer[1] = 0xa5;
    buffer[2] = len;  // 数据长度
    buffer[3] = 0x82; // 写命令

    // 5A A5 07 82 0084 5A01 000d
    // 5A A5 05 82 10 20 00 00
    if (cmd != PAGE_TURN) // 如果不是页面切换指令
    {
        buffer[4] = 0x10; // 写命令
        buffer[5] = cmd;  // 写命令
        buffer[6] = data >> 8;
        buffer[7] = data & 0X00FF; // 数据内容
    }
    else
    {
        buffer[4] = 0x00; // 写命令
        buffer[5] = 0x84; // 写命令
        buffer[6] = 0x5a;
        buffer[7] = 0x01; // 数据内容
        buffer[8] = 0x00; // 数据内容
        buffer[9] = data; // 数据内容
    }
    uart_write_bytes(USER_UART_NUM, (const char *)buffer, len + 3); // 发送数据
}


// 处理接收到的数据
void receiveUart_TFTdata_process(uint8_t *data, size_t len)
{
    // 处理接收到的数据
    // 这里可以添加自定义的处理逻辑
    // ESP_LOGI(TAG, "Processing data: %.*s", len, data);
    // 5A A5 06 83 10 24 01 00 01 接收到求救信号
    if (len >= 9 && data[0] == 0x5A && data[1] == 0xA5 && data[2] == 0x06 && data[3] == 0x83 && data[4] == 0x10 && data[5] == 0x24)
    {
        ESP_LOGW(TAG, "Received SOS signal");
        // 在这里可以添加处理求救信号的逻辑
        set_sos_flag(true); // 设置SOS标志位
    }
}