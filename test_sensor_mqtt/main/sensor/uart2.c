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
static uint16_t pwm_value=0;
static uint8_t led_on = -1; // -1: 未初始化, 0: 关, 1: 开


typedef struct {
    uint16_t pwm_value;
    uint8_t led_on;
} radar_message_t;


radar_message_t  get_pwm_value(void)
{
    radar_message_t pwm_v;
    pwm_v.pwm_value = pwm_value;
    pwm_v.led_on = led_on;
    return pwm_v;
}


bool is_radar_detected()
{    
    return led_on==1?true:false; // 判断雷达是否检测到人
}


void uart_data_process(uint8_t *data, size_t len);

void uart_event_task(void *pvParameters)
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
                    //ESP_LOGI(TAG, "[UART DATA]: %d", event.size);
                    uart_read_bytes(USER_UART_NUM, uart_buffer, event.size, portMAX_DELAY);
                    //ESP_LOGI(TAG, "[UART DATA]: %.*s", event.size, uart_buffer);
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

void uart_data_process(uint8_t *data, size_t len)
{

    // 在data数组中进行搜索，如果data数组中，含有ON字符，那么就开灯；
    // 在data数组中进行搜索，如果data数组中，含有OFF字符，那么就关灯；
    // 在data数组中进行搜索，如果data数组中，含有Range字符，后面的数字值越小，灯光亮度越大
    if (len < 2)
        return; // 数据长度太短，直接返回

    //    // 处理"ON"
    //     if (my_memmem(data, len, "ON", 2))
    //     {
    //         if (led_on != 1) {
    //             PWM_Light_SetBright(3000); // 开灯，最大亮度
    //             ESP_LOGW(TAG, "Light ON");
    //             led_on = 1;
    //         }
    //         return;
    //     }

    // 处理"OFF"
    if (my_memmem(data, len, "OFF", 3))
    {
        if (led_on != 0)
        {

            pwm_value=3000; // 关灯，最小亮度
            //PWM_Light_SetBright(0); // 关灯，最小亮度
            ESP_LOGW(TAG, "Light OFF");
            led_on = 0;
        }
        return;
    }

    // 处理"Range"
    uint8_t *range_ptr = my_memmem(data, len, "Range", 5);
    if (range_ptr)
    {
        range_ptr += 5;
        while ((range_ptr - data) < len && (*range_ptr == ' '))
            range_ptr++;
        int bright = 0;
        int n = 0; // 用于sscanf读取数字时的偏移量
        // 为安全起见，拷贝到临时buffer并加\0
        char temp[16] = {0};
        size_t copy_len = len - (range_ptr - data);
        if (copy_len > sizeof(temp) - 1)
            copy_len = sizeof(temp) - 1;
        memcpy(temp, range_ptr, copy_len);
        sscanf(temp, "%d%n", &bright, &n);// 读取亮度值

        // 假设Range后数字为0~255，0最亮，255最暗
        pwm_value = 8191 - (bright * 8191 / 255);
        if (pwm_value < 0)
            pwm_value = 0;
        if (pwm_value > 8191)
            pwm_value = 8191;

        // PWM_Light_SetBright(pwm_value);
        // ESP_LOGI(TAG, "Set Light Brightness: %d", pwm_value);
        led_on = (pwm_value > 0) ? 1 : 0;
        return;
    }
}



// 初始化UART2--雷达传感器使用
void uart2_init(void)
{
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
}



