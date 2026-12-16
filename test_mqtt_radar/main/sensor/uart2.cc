#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "uart2.h"

#define TAG "uart"

#define USER_UART_NUM UART_NUM_2
#define UART_BUFFER_SIZE 20

#define UART_TTL_RADAR     2    // 串口雷达


#define MUX_INH  GPIO_NUM_8
#define MUX_A    GPIO_NUM_13
#define MUX_B    GPIO_NUM_14



static uint8_t uart_buffer[20];



static QueueHandle_t uart_queue;

void receiveUart_RadarData_process(uint8_t *data, size_t len, float *radarData);


static float speed;
float get_radar_speed()
{
    return speed; // 返回当前雷达速度
}


void select_IOInit()
{
    // 配置GPIO8、GPIO13、GPIO14配置成普通输出端口
    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_DISABLE;      // 禁用中断
    io_conf.mode = GPIO_MODE_OUTPUT;             // 输入模式
    io_conf.pin_bit_mask = (1ULL << MUX_INH) | (1ULL << MUX_A) | (1ULL << MUX_B);    // 选择GPIO8、GPIO13、GPIO14
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;  // 禁用下拉
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE;    // 禁用上拉
    gpio_config(&io_conf);

    gpio_set_level(MUX_INH,  0);
    gpio_set_level(MUX_A,  1);  //选择串口雷达
    gpio_set_level(MUX_B,  1);
}

void uart_event_task(void *pvParameters)
{
    uart_event_t event;
    // size_t buffered_size;
    //static int64_t last_process_time = 0; // 提前定义
    while (1)
    {
        // Waiting for UART event.
        if (xQueueReceive(uart_queue, (void *)&event, (TickType_t)portMAX_DELAY))
        {
            //ESP_LOGI(TAG, "uart[%d] event:", USER_UART_NUM);
            //int64_t now = 0; // 提前定义
            switch (event.type)
            {
            case UART_DATA: // 收到数据，读取数据到 uart_buffer，并回写到串口（回显）。
                // static int64_t last_process_time = 0;
                // now = esp_timer_get_time() / 1000; // 当前时间，单位ms
                // if (now - last_process_time >= 1000)
                // { // 距离上次处理已超过1秒
                //     // ESP_LOGI(TAG, "[UART DATA]: %d", event.size);
                //     uart_read_bytes(USER_UART_NUM, uart_buffer, event.size, portMAX_DELAY);
                //     // ESP_LOGI(TAG, "[UART DATA]: %.*s", event.size, uart_buffer);
                //     uart_data_process(uart_buffer, event.size); // 处理数据
                //     last_process_time = now;
                // }
                uart_read_bytes(USER_UART_NUM, uart_buffer, event.size, portMAX_DELAY);
                //ESP_LOGI(TAG, "[UART DATA]: %.*s", event.size, uart_buffer);
                receiveUart_RadarData_process(uart_buffer, event.size,&speed); // 实时处理数据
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
    //ESP_LOGI(TAG, "车速 = %.2f\r\n", *radarData);
}



// 初始化UART2--雷达传感器使用
void uart2_init(void)
{
    uart_config_t uart_cfg = {};
    uart_cfg.baud_rate = 9600;
    uart_cfg.data_bits = UART_DATA_8_BITS;
    uart_cfg.parity = UART_PARITY_DISABLE;
    uart_cfg.stop_bits = UART_STOP_BITS_1;
    uart_cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart_driver_install(USER_UART_NUM, 1024, 1024, 20, &uart_queue, 0); // 安装串口驱动
    uart_param_config(USER_UART_NUM, &uart_cfg);
    uart_set_pin(USER_UART_NUM, GPIO_NUM_19, GPIO_NUM_20, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE); // 设置引脚,tx为17,rx为18

    select_IOInit(); // 初始化模拟开关的驱动GPIO引脚，选择雷达串口
}
