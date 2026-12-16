#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "pwm/pwmlight.h"
#include "esp_timer.h"

#define TAG "uart"

#define USER_UART_NUM UART_NUM_1
#define UART_BUFFER_SIZE 1024

static uint8_t uart_buffer[1024];

static QueueHandle_t uart_queue;
void uart_data_process(uint8_t *data, size_t len);

bool sos_flag = false; // SOS标志位

// 设置SOS标志位
//  如果需要在其他文件中使用这个函数，请确保包含了此头文件
void set_sos_flag(bool flag)
{
    sos_flag = flag;
}

// 获取SOS标志位
bool get_sos_flag(void)
{
    return sos_flag;
}

static void uart_event_task(void *pvParameters)
{
    uart_event_t event;
    size_t buffered_size;
    while (1)
    {
        // Waiting for UART event.
        if (xQueueReceive(uart_queue, (void *)&event, (TickType_t)portMAX_DELAY))
        {
            // ESP_LOGI(TAG, "uart[%d] event:", USER_UART_NUM);
            switch (event.type)
            {
            case UART_DATA: // 收到数据，读取数据到 uart_buffer，并回写到串口（回显）。
                static int64_t last_process_time = 0;
                int64_t now = esp_timer_get_time() / 1000; // 当前时间，单位ms
                if (now - last_process_time >= 1000)
                { // 距离上次处理已超过1秒
                    ESP_LOGI(TAG, "[UART DATA]: %d", event.size);
                    uart_read_bytes(USER_UART_NUM, uart_buffer, event.size, portMAX_DELAY);
                    ESP_LOGI(TAG, "[UART DATA]: %.*s", event.size, uart_buffer);
                    uart_data_process(uart_buffer, event.size); // 处理数据
                    last_process_time = now;
                }
                break;
            // Event of HW FIFO overflow detected
            case UART_FIFO_OVF: // 硬件 FIFO 溢出，清空输入缓冲区并重置队列。
                ESP_LOGI(TAG, "hw fifo overflow");
                uart_flush_input(USER_UART_NUM);
                xQueueReset(uart_queue);
                break;
            // Event of UART ring buffer full
            case UART_BUFFER_FULL: // 环形缓冲区满，清空输入缓冲区并重置队列。
                ESP_LOGI(TAG, "ring buffer full");
                // If buffer full happened, you should consider increasing your buffer size
                // As an example, we directly flush the rx buffer here in order to read more data.
                uart_flush_input(USER_UART_NUM);
                xQueueReset(uart_queue);
                break;
            // Event of UART RX break detected
            case UART_BREAK: // 分别处理 RX 断开
                ESP_LOGI(TAG, "uart rx break");
                break;
            // Event of UART parity check error
            case UART_PARITY_ERR: //
                ESP_LOGI(TAG, "uart parity error");
                break;
            // Event of UART frame error
            case UART_FRAME_ERR:
                ESP_LOGI(TAG, "uart frame error");
                break;
            default:
                ESP_LOGI(TAG, "uart event type: %d", event.type);
                break;
            }
        }
    }
    vTaskDelete(NULL);
}

void uart_data_process(uint8_t *data, size_t len)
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

#define LIGHT_CMD 0x00 // 灯光数据发送指令
#define TEMP_CMD 0x04  // 温度数据发送指令
#define HUM_CMD 0x08   // 湿度数据发送指令
#define PM25_CMD 0x10  // PM2.5数据发送指令
#define SOSOR_CMD 0x14 // 太阳能电池数据发送指令
#define FIRE_CMD 0x18  // 可燃气体数据发送指令
#define RADAR_CMD 0x20 // 雷达数据发送指令

#define PAGE_TURN 0X84 // 页面切换指令

// 发送指令
void uart_send_cmd(uint8_t cmd, uint8_t data, size_t len)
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
        buffer[6] = 0x00;
        buffer[7] = data; // 数据内容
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
    uart_write_bytes(USER_UART_NUM, (const char *)buffer, len + 2); // 发送数据
}


// 实现memmem功能
static void *my_memmem(const void *haystack, size_t haystacklen, const void *needle, size_t needlelen)
{
    if (needlelen == 0 || haystacklen < needlelen)
        return NULL;
    const uint8_t *h = (const uint8_t *)haystack;
    for (size_t i = 0; i <= haystacklen - needlelen; i++)
    {
        if (memcmp(h + i, needle, needlelen) == 0)
        {
            return (void *)(h + i);
        }
    }
    return NULL;
}

// 初始化UART1--TFT串口屏幕使用
void uart1_init(void)
{
    uart_config_t uart_cfg = {};
    uart_cfg.baud_rate = 115200;
    uart_cfg.data_bits = UART_DATA_8_BITS;
    uart_cfg.parity = UART_PARITY_DISABLE;
    uart_cfg.stop_bits = UART_STOP_BITS_1;
    uart_cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart_driver_install(USER_UART_NUM, 1024, 1024, 20, &uart_queue, 0); // 安装串口驱动
    uart_param_config(USER_UART_NUM, &uart_cfg);
    uart_set_pin(USER_UART_NUM, GPIO_NUM_19, GPIO_NUM_20, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE); // 设置引脚,tx为19,rx为20
}

void app_main(void)
{
    uart1_init(); // 初始化UART1
    xTaskCreatePinnedToCore(uart_event_task, "uart", 4096, NULL, 3, NULL, 1);
}
