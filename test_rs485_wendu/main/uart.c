#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "uart_rs485_sensor.h"


#define TAG "uart"
#define USER_UART_NUM UART_NUM_2
#define UART_BUFFER_SIZE 1024
static uint8_t uart_buffer[1024];


static QueueHandle_t uart_queue;
static SensorData_t sensorData_uart;

static void uartSend_event_task(void *pvParameters)
{
    while (1)
    {
        uartSend_EightInOneSensorCmd();
        vTaskDelay(pdMS_TO_TICKS(1500)); // 等待八合一传感器响应
        uartSend_LightHumiTempSensorCmd();
        vTaskDelay(pdMS_TO_TICKS(1500)); // 等待温湿度传感器响应
    }
    vTaskDelete(NULL);
}


static void uart_event_task(void *pvParameters)
{
    uart_event_t event;

    while (1)
    {
        // Waiting for UART event.
        if (xQueueReceive(uart_queue, (void *)&event, (TickType_t)portMAX_DELAY))
        {
            ESP_LOGI(TAG, "uart[%d] event:", USER_UART_NUM);
            switch (event.type)
            {
            case UART_DATA: // 收到数据，读取数据到 uart_buffer，并回写到串口0（回显）。
                uart_read_bytes(USER_UART_NUM, uart_buffer, event.size, portMAX_DELAY);
                // ESP_LOGI(TAG, "[UART DATA]: %.*s", event.size, uart_buffer);
                //  //   使用ESP_LOGI宏以十六进制格式打印uart_buffer中的数据
                // ESP_LOGI(TAG, "[UART DATA]: ");
                // for (int i = 0; i < event.size; i++) {
                //     // 使用%02X格式化每个字节，确保每个十六进制值占两位，不足两位的前面补零
                //     ESP_LOGI(TAG, "%02X", (unsigned char)uart_buffer[i]);
                // }
                // ESP_LOGI(TAG, "\n");
                if (uart_buffer[0] == 0x02) {
                    receiveUart_EightInOneSensorData_process(uart_buffer, event.size, &sensorData_uart);
                } else if (uart_buffer[0] == 0x03) {
                    receiveUart_LightHumiTempSensorData_process(uart_buffer, event.size, &sensorData_uart);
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

void app_main(void)
{
    //PWM_Light_Init(GPIO_NUM_10); // 初始化PWM灯光引脚
    uart_config_t uart_cfg = {
        .baud_rate = 9600,                   // 波特率9600
        .data_bits = UART_DATA_8_BITS,         // 8位数据位
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, // 无硬件流控制
        .parity = UART_PARITY_DISABLE,         // 无校验位
        .stop_bits = UART_STOP_BITS_1          // 1位停止位
    };
    uart_driver_install(USER_UART_NUM, 1024, 1024, 20, &uart_queue, 0); // 安装串口驱动
    uart_param_config(USER_UART_NUM, &uart_cfg);
    uart_set_pin(USER_UART_NUM, GPIO_NUM_13, GPIO_NUM_14, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE); // 设置引脚,tx为13,rx为14

    //select_uart_device(UART_RS485_SENSOR); // 选择RS485传感器串口
    xTaskCreatePinnedToCore(uart_event_task, "uart", 4096, NULL, 3, NULL, 1);    //串口命令接收
    xTaskCreatePinnedToCore(uartSend_event_task, "uartSend", 4096, NULL, 4, NULL, 1); //命令发送
}
