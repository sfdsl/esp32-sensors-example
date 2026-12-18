#ifndef _OLED_H
#define _OLED_H

#include "driver/i2c_master.h"


// I2C 配置参数
#define OLED_I2C_PORT        I2C_NUM_1
#define OLED_I2C_ADDRESS     0x78  
#define OLED_SCL_PIN         42      // 根据实际连接修改
#define OLED_SDA_PIN         41      // 根据实际连接修改
#define OLED_FREQ_HZ         100000  // I2C频率
#define I2C_MASTER_TIMEOUT_MS       100


#define high 1
#define low 0

#define	Brightness	0xCF 
#define X_WIDTH 	128
#define Y_WIDTH 	64

#ifdef __cplusplus
extern "C" {
#endif

void Write_IIC_Byte(unsigned char IIC_Byte);// -- 通过I2C总线写一个byte的数据
void OLED_WrDat(unsigned char dat);// -- 向OLED屏写数据
void OLED_WrCmd(unsigned char cmd);// -- 向OLED屏写命令
void OLED_Set_Pos(unsigned char x, unsigned char y);// -- 设置显示坐标
void OLED_Fill(unsigned char bmp_dat);// -- 全屏显示(显示BMP图片时才会用到此功能)
void OLED_CLS(void);// -- 复位/清屏
void OLED_Init(void);// -- OLED屏初始化程序，此函数应在操作屏幕之前最先调用
void OLED_P6x8Str(unsigned char x,unsigned char y,const char ch[]);// -- 6x8点整，用于显示ASCII码的最小阵列，不太清晰
void OLED_P8x16Str(unsigned char x,unsigned char y,const char ch[]);// -- 8x16点整，用于显示ASCII码，非常清晰
void OLED_P16x16Ch(unsigned char x,unsigned char y,unsigned int N);// -- 16x16点整，用于显示汉字的最小阵列，可设置各种字体、加粗、倾斜、下划线等
void Draw_BMP(unsigned char x0,unsigned char y0,unsigned char x1,unsigned char y1,unsigned char BMP[]);// -- 将128x64像素的BMP位图在取字软件中算出字表，然后复制到codetab中，此函数调用即可
void OLED_P8x16_ShowNums(unsigned char x,unsigned  char y,unsigned int value);
//在OLED显示屏上显示数据，显示字母、数字或者汉字
void OLedDispString(unsigned char column,unsigned char page,const char *text);

//32*64  显示数字  取模的时候选择数字为64*64
void OLED_P32xP64(unsigned char x,unsigned char y,unsigned int c);

//64*64  显示数字  取模的时候选择数字为128*64
void OLED_P64xP64(unsigned char x,unsigned char y,unsigned int c);

//16*32  显示数字  取模的时候选择数字为32*32
void OLED_P16xP32(unsigned char x,unsigned char y,unsigned int c);

#ifdef __cplusplus
}
#endif

#define HZ_jiao  1
#define HZ_su   2
#define HZ_du   3

#define HZ_jia  4
#define HZ_su   2
#define HZ_wen   5

#define HZ_zi  6
#define HZ_tai  7

#define HZ_dian   10
#define HZ_ji  11
#define HZ_kong  12
#define HZ_zhi  13





#endif


