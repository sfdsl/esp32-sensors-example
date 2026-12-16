//这个文件，是MP3-TF-16P模块的驱动文件
//用于控制串口MP3播放器
//
#include <stdint.h>
#include "mp3.h"
#include "driver/uart.h"
#include "driver/gpio.h"

#define USER_UART_NUM UART_NUM_1

static uint8_t uart_buffer[20];
static QueueHandle_t uart_queue;



/* 通讯格式: $S VER Len CMD Feedback para1 para2 checksum $0
 *  $S       : 起始位 0x7E
 *  VER      : 版本信息(默认0xFF)
 *  Len      : len后字节数(校验和不计算在内)
 *  CMD      : 命令字,表示具体操作
 *  Feedback : 命令反馈,1=反馈,0=不反馈
 *  para1    : 参数1,查询的数据高字节
 *  para2    : 参数2,查询的数据低字节
 *  checksum : 校验和[占两个字节],累加和校验[不计起始位]
 *  $0       : 结束位 0xEF
 */

static uint16_t mp3_calc_checksum(uint8_t len, uint8_t cmd,
                                   uint8_t feedback, uint8_t para1, uint8_t para2)
{
	return  0-(MP3_VERSION + len + cmd + feedback + para1 + para2);
}

void mp3_send_cmd(uint8_t cmd)
{
	uint8_t buf[10];
	uint8_t len = 6; /* VER + Len + CMD + Feedback + para1 + para2 */
	uint8_t feedback = MP3_FEEDBACK_NONE;
	uint8_t para1 = 0x00;
	uint8_t para2 = 0x00;
    uint16_t cksum =0;

	buf[0] = MP3_START_BYTE;
	buf[1] = MP3_VERSION;
	buf[2] = len;
	buf[3] = cmd;
	buf[4] = feedback;
	buf[5] = para1;
	buf[6] = para2;
	cksum= mp3_calc_checksum(len, cmd, feedback, para1, para2);
	buf[7] = (cksum >> 8) & 0xFF;
	buf[8] = cksum & 0xFF;
	buf[9] = MP3_END_BYTE;

	/* 通过UART1发送 buf, 长度10字节 */
     uart_write_bytes(USER_UART_NUM, (const char *)buf, len + 4); // 发送数据
}

void mp3_send_cmd_with_param(uint8_t cmd, uint8_t feedback, uint16_t param)
{
	uint8_t buf[10];
    	uint16_t cksum=0 ;
	uint8_t len = 6;

	buf[0] = MP3_START_BYTE;
	buf[1] = MP3_VERSION;
	buf[2] = len;
	buf[3] = cmd;
	buf[4] = feedback;
	buf[5] = (param >> 8) & 0xFF; /* 参数高字节 */
	buf[6] = param & 0xFF;        /* 参数低字节 */
	cksum = mp3_calc_checksum(len, cmd, feedback, buf[5], buf[6]);
	buf[7] = (cksum >> 8) & 0xFF;
	buf[8] = cksum & 0xFF;
	buf[9] = MP3_END_BYTE;

	/* 通过UART1发送 buf, 长度10字节 */
    uart_write_bytes(USER_UART_NUM, (const char *)buf, len + 4); // 发送数据
}



// void uart_event_task(void *pvParameters)
// {
//     uart_event_t event;
//     size_t buffered_size;
//     static int64_t last_process_time = 0; // 提前定义
//     while (1)
//     {
//         // Waiting for UART event.
//         if (xQueueReceive(uart_queue, (void *)&event, (TickType_t)portMAX_DELAY))
//         {
//             //ESP_LOGI(TAG, "uart[%d] event:", USER_UART_NUM);
//             int64_t now = 0; // 提前定义
//             switch (event.type)
//             {
//             case UART_DATA: // 收到数据，读取数据到 uart_buffer，并回写到串口（回显）。
//                 now = esp_timer_get_time() / 1000; // 当前时间，单位ms
//                 if (now - last_process_time >= 1000)
//                 { // 距离上次处理已超过1秒
//                     // ESP_LOGI(TAG, "[UART DATA]: %d", event.size);
//                     uart_read_bytes(USER_UART_NUM, uart_buffer, event.size, portMAX_DELAY);
//                     // ESP_LOGI(TAG, "[UART DATA]: %.*s", event.size, uart_buffer);
//                     // receiveUart_RadarData_process(uart_buffer, event.size,&speed); // 实时处理数据
//                     last_process_time = now;
//                 }
//                 break;
//             // Event of HW FIFO overflow detected
//             case UART_FIFO_OVF: // 硬件 FIFO 溢出，清空输入缓冲区并重置队列。
//                 ESP_LOGI(TAG, "hw fifo overflow");
//                 uart_flush_input(USER_UART_NUM);
//                 xQueueReset(uart_queue);
//                 break;
//             // Event of UART ring buffer full
//             case UART_BUFFER_FULL: // 环形缓冲区满，清空输入缓冲区并重置队列。
//                 ESP_LOGI(TAG, "ring buffer full");
//                 // If buffer full happened, you should consider increasing your buffer size
//                 // As an example, we directly flush the rx buffer here in order to read more data.
//                 uart_flush_input(USER_UART_NUM);
//                 xQueueReset(uart_queue);
//                 break;
//             // Event of UART RX break detected
//             case UART_BREAK: // 分别处理 RX 断开
//                 ESP_LOGI(TAG, "uart rx break");
//                 break;
//             // Event of UART parity check error
//             case UART_PARITY_ERR: //
//                 ESP_LOGI(TAG, "uart parity error");
//                 break;
//             // Event of UART frame error
//             case UART_FRAME_ERR:
//                 ESP_LOGI(TAG, "uart frame error");
//                 break;
//             default:
//                 ESP_LOGI(TAG, "uart event type: %d", event.type);
//                 break;
//             }
//         }
//     }
//     vTaskDelete(NULL);
// }

// 初始化UART1--MP3模块
void uart1_init(void)
{
    uart_config_t uart_cfg = {};
    uart_cfg.baud_rate = 9600;
    uart_cfg.data_bits = UART_DATA_8_BITS;
    uart_cfg.parity = UART_PARITY_DISABLE;
    uart_cfg.stop_bits = UART_STOP_BITS_1;
    uart_cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart_driver_install(USER_UART_NUM, 1024, 1024, 20, &uart_queue, 0); // 安装串口驱动
    uart_param_config(USER_UART_NUM, &uart_cfg);
    uart_set_pin(USER_UART_NUM, GPIO_NUM_12, GPIO_NUM_11, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE); // 设置引脚,tx为12,rx为11
}