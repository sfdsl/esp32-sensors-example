#ifndef _UART_TFT_H
#define _UART_TFT_H

#define LIGHT_CMD 0x00 // 灯光数据发送指令
#define TEMP_CMD 0x04  // 温度数据发送指令
#define HUM_CMD 0x08   // 湿度数据发送指令
#define PM25_CMD 0x10  // PM2.5数据发送指令
#define SOSOR_CMD 0x14 // 太阳能电池数据发送指令
#define WINDSPEED_CMD 0x18  // 可燃气体数据发送指令
#define PERSON_CMD 0x20 // 路灯下是否有人
#define RADAR_CMD 0x24 // 雷达测速
#define PAGE_TURN 0X84 // 页面切换指令



void set_sos_flag(bool flag);
bool get_sos_flag(void);
void uart_send_TFTcmd(uint8_t cmd, uint16_t data, size_t len);
void receiveUart_TFTdata_process(uint8_t *data, size_t len);
void uart_send_floatNum(uint8_t cmd, float data);

#endif