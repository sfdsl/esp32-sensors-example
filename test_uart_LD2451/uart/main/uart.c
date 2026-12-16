#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_timer.h"

#define TAG "uart"

#define USER_UART_NUM UART_NUM_2
#define UART_BUFFER_SIZE 1024

static uint8_t uart_buffer[1024];

static QueueHandle_t uart_queue;
void uart_data_process(uint8_t *data, size_t len);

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
                // static int64_t last_process_time = 0;
                // int64_t now = esp_timer_get_time() / 1000; // 当前时间，单位ms
                // if (now - last_process_time >= 1000)
                // { // 距离上次处理已超过1秒
                //     ESP_LOGI(TAG, "[UART DATA]: %d", event.size);
                //     uart_read_bytes(USER_UART_NUM, uart_buffer, event.size, portMAX_DELAY);
                //     ESP_LOGI(TAG, "[UART DATA]: %.*s", event.size, uart_buffer);
                //     uart_data_process(uart_buffer, event.size); // 处理数据
                //     last_process_time = now;
                // }
                uart_read_bytes(USER_UART_NUM, uart_buffer, event.size, portMAX_DELAY);
                uart_data_process(uart_buffer, event.size); // 实时处理数据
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
            case UART_BREAK: // RX 断开事件，打印日志。
                // If break happened, you should consider increasing your buffer size
                // As an example, we directly flush the rx buffer here in order to read more data.
                uart_flush_input(USER_UART_NUM);
                xQueueReset(uart_queue);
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


//F4 F3 F2 F1 07 00 01 01 80 02 01 03 BD F8 F7 F6 F5
void uart_data_process(uint8_t *data, size_t len)
{
    //F4 F3 F2 F1 07 00 01 01 80 02 01 03 BD F8 F7 F6 F5 处理这些数据，其中
    //F4 F3 F2 F1 是数据头，07 00 是数据长度
    //F8 F7 F6 F5 是数据尾。
    //目标数量：01
    //报警信息：01
    //目标1信息：80 02 01 03 BD    ----80角度    02距离   01速度方向  03 速度值  
    // 检查数据长度是否足够
    if (len < 17) {
        //ESP_LOGW(TAG, "数据长度不足，无法解析");
        return;
    }

        // 检查数据头
    if (!(data[0] == 0xF4 && data[1] == 0xF3 && data[2] == 0xF2 && data[3] == 0xF1)) {
        ESP_LOGW(TAG, "数据头错误");
        return;
    }

     // 取目标数量
    uint8_t target_num = data[6];
    if (target_num < 1) {
        ESP_LOGI(TAG, "无目标");
        return;
    }

       // 目标1信息起始下标
    //F4 F3 F2 F1 07 00 01 01 80 02 01 03 BD F8 F7 F6 F5
    int target1_info_idx = 8;
    // 速度方向
    uint8_t speed_dir = data[target1_info_idx + 2];

    // 速度值
    uint8_t speed_val = data[target1_info_idx + 3];
    
    int speed = (speed_dir == 0x01) ? speed_val : -speed_val;

    ESP_LOGI(TAG, "目标1速度: %d", speed);

}


void app_main(void)
{
    //PWM_Light_Init(GPIO_NUM_10); // 初始化PWM灯光引脚
    uart_config_t uart_cfg = {
        .baud_rate = 115200,                   // 波特率115200
        .data_bits = UART_DATA_8_BITS,         // 8位数据位
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, // 无硬件流控制
        .parity = UART_PARITY_DISABLE,         // 无校验位
        .stop_bits = UART_STOP_BITS_1          // 1位停止位
    };
    uart_driver_install(USER_UART_NUM, 1024, 1024, 20, &uart_queue, 0); // 安装串口驱动
    uart_param_config(USER_UART_NUM, &uart_cfg);
    uart_set_pin(USER_UART_NUM, GPIO_NUM_17, GPIO_NUM_18, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE); // 设置引脚,tx为17,rx为18

    xTaskCreatePinnedToCore(uart_event_task, "uart", 4096, NULL, 3, NULL, 1);
#if 0
    while(1)
    {
        int rec = uart_read_bytes(USER_UART_NUM,uart_buffer,sizeof(uart_buffer),pdMS_TO_TICKS(100));
        if(rec)
        {
            uart_write_bytes(USER_UART_NUM,uart_buffer,rec);
        }
    }
#endif
}
