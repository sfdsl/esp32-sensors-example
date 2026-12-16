#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "uart_radar.h"
#include "uart_tft.h"
#include "uart_rs485_sensor.h"


#define TAG "uart"
#define USER_UART_NUM UART_NUM_2
#define UART_BUFFER_SIZE 1024
static uint8_t uart_buffer[1024];


static QueueHandle_t uart_queue;
static SensorData_t sensorData_uart;




#define UART_TTL_RESERVED  4    // 预留串口
#define UART_RS485_SENSOR  3   //  RS485传感器 
#define UART_TTL_RADAR     2    // 串口雷达
#define UART_TTL_TFT       1    // 串口TFT屏幕

#define MUX_INH  GPIO_NUM_8
#define MUX_A    GPIO_NUM_13
#define MUX_B    GPIO_NUM_14



void select_IOInit()
{
    // 配置GPIO8、GPIO13、GPIO14配置成普通输出端口
    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_DISABLE;      // 禁用中断
    io_conf.mode = GPIO_MODE_OUTPUT;             // 输入模式
    io_conf.pin_bit_mask = (1ULL << MUX_INH) | (1ULL << MUX_A) | (1ULL << MUX_B);    // 选择GPIO8、GPIO13、GPIO14
    io_conf.pull_down_en = 0;                   // 禁用下拉
    io_conf.pull_up_en = 1;                     // 启用上拉
    gpio_config(&io_conf);

    gpio_set_level(MUX_INH,  0);
    gpio_set_level(MUX_A,  1); //选择第四路串口
    gpio_set_level(MUX_B,  1);
}


/*
    * @brief 选择UART设备--ESP32S3单片机的串口2--GPIO19(TX)、GPIO20(RX)
    *        选择UART设备时，GPIO8、GPIO13、GPIO14配置成普通输出端口，
    *        GPIO8为MUX_INH，GPIO13为MUX_A，GPIO14为MUX_B。
    *        选择UART设备时，MUX_INH为0，MUX_A和MUX_B根据选择的设备编号设置。
    *        选择UART设备时，GPIO8、GPIO13、GPIO14的状态如下：
    *        - MUX_INH = 0
    *        - MUX_A = 0, MUX_B = 0: 选择TFT屏幕
    *        - MUX_A = 1, MUX_B = 1: 选择串口雷达
    * @param uart_num UART设备编号
    *        - UART_TTL_RESERVED: 预留串口
    *        - UART_RS485_SENSOR: RS485传感器串口
    *        - UART_TTL_RADAR: 串口雷达
    *        - UART_TTL_TFT: 串口TFT屏幕
    */

void select_uart_device(__uint8_t uart_num)
{
    switch (uart_num)
    {
        case UART_TTL_RESERVED:
            ESP_LOGI(TAG, "选择预留串口");
            gpio_set_level(MUX_B,  1);
            gpio_set_level(MUX_A,  1); //预留串口
            break;
        case UART_RS485_SENSOR:
            ESP_LOGI(TAG, "选择RS485传感器串口");
            gpio_set_level(MUX_B,  1);
            gpio_set_level(MUX_A,  0); //选择RS485传感器
            break;
        case UART_TTL_RADAR:
            ESP_LOGI(TAG, "选择TTL雷达串口");
            gpio_set_level(MUX_B,  0);
            gpio_set_level(MUX_A,  1); //选择串口雷达
            break;
        case UART_TTL_TFT:
            ESP_LOGI(TAG, "选择TTL-TFT屏幕串口");
            gpio_set_level(MUX_B,  0);
            gpio_set_level(MUX_A,  0); //选择TFT
            break;
        default:
            ESP_LOGW(TAG, "未知的UART设备编号: %d", uart_num);
            break;
    }
}

static void uartSend_event_task(void *pvParameters)
{
    while (1)
    {
        select_uart_device(UART_RS485_SENSOR);    //选择RS485传感器
        uartSend_SensorCmd(); //发送命令

        select_uart_device(UART_TTL_RESERVED);    //选择串口雷达
        //等待1秒接收
        vTaskDelay(3000 / portTICK_PERIOD_MS);  

        select_uart_device(UART_TTL_TFT);         //选择TFT串口屏幕
        // 发送指令到串口屏幕
        uart_send_TFTcmd(LIGHT_CMD, sensorData_uart.light_intensity, 5); // 光照
        vTaskDelay(50 / portTICK_PERIOD_MS);         // 延时0.1秒

        uart_send_floatNum(TEMP_CMD, (float)sensorData_uart.temperature/10);// 温度
        vTaskDelay(50 / portTICK_PERIOD_MS);             // 延时0.1秒

        uart_send_floatNum(HUM_CMD, (float)sensorData_uart.humidity/10);//湿度
        vTaskDelay(50 / portTICK_PERIOD_MS);            // 延时0.1秒

        uart_send_TFTcmd(PM25_CMD, sensorData_uart.pm25, 5); // PM2.5
        vTaskDelay(50 / portTICK_PERIOD_MS);               // 延时0.1秒

        uart_send_TFTcmd(SOSOR_CMD, 70, 5);                    // 电池电量    
        vTaskDelay(50 / portTICK_PERIOD_MS);               // 延时0.1秒

        uart_send_TFTcmd(WINDSPEED_CMD, sensorData_uart.windspeed, 5); // 可燃气体
        vTaskDelay(50 / portTICK_PERIOD_MS);              // 延时0.1秒

        // uart_send_cmd(PERSON_CMD, sensorData_uart.personNum, 5); // 摄像头拍的人数
        // vTaskDelay(50 / portTICK_PERIOD_MS);                    // 延时0.5秒

        uart_send_floatNum(RADAR_CMD, sensorData_uart.radar_speed); // 雷达探测速度

        vTaskDelay(50 / portTICK_PERIOD_MS);                    // 延时0.1秒
        
        //receive_flag = true;
        uart_flush_input(USER_UART_NUM);
        xQueueReset(uart_queue);
        vTaskDelay(2000 / portTICK_PERIOD_MS); // 延时2秒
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
                ESP_LOGI(TAG, "[UART DATA]: %.*s", event.size, uart_buffer);
                    // 使用ESP_LOGI宏以十六进制格式打印uart_buffer中的数据
                // ESP_LOGI(TAG, "[UART DATA]: ");
                // for (int i = 0; i < event.size; i++) {
                //     // 使用%02X格式化每个字节，确保每个十六进制值占两位，不足两位的前面补零
                //     ESP_LOGI(TAG, "%02X", (unsigned char)uart_buffer[i]);
                // }
                // ESP_LOGI(TAG, "\n");
                //receiveUart_SensorData_process(uart_buffer, event.size,&sensorData_uart);  // 实时RS485传感器数据
                receiveUart_RadarData_process(uart_buffer, event.size,&sensorData_uart.radar_speed);   // 实时处理雷达数据
               // receiveUart_TFTdata_process(uart_buffer, event.size);                       // 实时TFT数据处理 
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
    uart_set_pin(USER_UART_NUM, GPIO_NUM_19, GPIO_NUM_20, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE); // 设置引脚,tx为19,rx为20

    select_IOInit(); // 初始化模拟开关的驱动GPIO引脚
    //select_uart_device(UART_RS485_SENSOR); // 选择RS485传感器串口
    xTaskCreatePinnedToCore(uart_event_task, "uart", 4096, NULL, 3, NULL, 1);    //串口命令接收
   // xTaskCreatePinnedToCore(uartSend_event_task, "uartSend", 4096, NULL, 4, NULL, 1); //命令发送
}
