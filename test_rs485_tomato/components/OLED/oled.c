#include "oled.h"
#include "driver/i2c_master.h"

#include "codetab.h"
#include "freertos/FreeRTOS.h"
#include "esp_log.h"

static const char *TAG = "OLED";

static i2c_master_bus_handle_t oled_i2c_bus = NULL;
static i2c_master_dev_handle_t oled_dev = NULL;

// I2C初始化
int OLED_I2C_Init(void)
{
	i2c_master_bus_config_t bus_config = {};
	bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
	bus_config.i2c_port = OLED_I2C_PORT;
	bus_config.scl_io_num = OLED_SCL_PIN;
	bus_config.sda_io_num = OLED_SDA_PIN;
	bus_config.glitch_ignore_cnt = 7;
	bus_config.flags.enable_internal_pullup = 1;

	ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &oled_i2c_bus));

	// 扫描I2C总线，自动探测OLED地址
	ESP_LOGI(TAG, "Scanning I2C bus on SCL=%d, SDA=%d...", OLED_SCL_PIN, OLED_SDA_PIN);
	uint8_t found_addr = 0;
	for (uint8_t addr = 0x08; addr < 0x78; addr++)
	{
		esp_err_t ret = i2c_master_probe(oled_i2c_bus, addr, 50);
		if (ret == ESP_OK)
		{
			ESP_LOGI(TAG, "Found I2C device at address 0x%02X", addr);
			if (addr == 0x3C || addr == 0x3D)
			{
				found_addr = addr;
			}
		}
	}
	if (found_addr == 0)
	{
		ESP_LOGE(TAG, "No OLED device found! Check wiring: SCL=%d, SDA=%d", OLED_SCL_PIN, OLED_SDA_PIN);
		return ESP_ERR_NOT_FOUND;
	}
	ESP_LOGI(TAG, "OLED detected at 0x%02X", found_addr);

	i2c_device_config_t dev_cfg = {};
	dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
	dev_cfg.device_address = found_addr;
	dev_cfg.scl_speed_hz = OLED_FREQ_HZ;

	ESP_ERROR_CHECK(i2c_master_bus_add_device(oled_i2c_bus, &dev_cfg, &oled_dev));
	ESP_LOGI(TAG, "OLED I2C initialized successfully");
	return ESP_OK;
}

// I2C写数据
static esp_err_t i2c_master_write_slave(uint8_t *data_wr, size_t size)
{
	esp_err_t ret = i2c_master_transmit(oled_dev, data_wr, size, I2C_MASTER_TIMEOUT_MS);
	if (ret != ESP_OK)
	{
		ESP_LOGE(TAG, "Write failed: %d", ret);
	}
	vTaskDelay(pdMS_TO_TICKS(2)); // 适当延时
	return ret;
}

// 写命令
void OLED_WrCmd(uint8_t Command)
{
	if (oled_dev == NULL)
	{
		return;
	}
	uint8_t buf[2] = {0x00, Command}; // 0x00表示命令
	buf[1] = Command;
	ESP_ERROR_CHECK(i2c_master_write_slave(buf, 2));
}

// 写数据
void OLED_WrDat(uint8_t Data)
{
	if (oled_dev == NULL)
	{
		return;
	}
	uint8_t buf[2] = {0x40, Data}; // 0x40表示数据
	buf[1] = Data;
	ESP_ERROR_CHECK(i2c_master_write_slave(buf, 2));
}

/*********************OLED 设置坐标************************************/
void OLED_Set_Pos(unsigned char x, unsigned char y)
{
	// 设置页地址。每页是8行。一个画面的64行被分成8个页。
	// 我们平常所说的第1页，在LCD驱动IC里是第0页
	OLED_WrCmd(0xb0 + y);
	OLED_WrCmd(((x & 0xf0) >> 4) | 0x10); // 设置列地址的高4位
	OLED_WrCmd((x & 0x0f) | 0x01);		  // 设置列地址的低4位
}
/*********************OLED全屏************************************/
void OLED_Fill(unsigned char bmp_dat)
{
	unsigned char y, x;
	for (y = 0; y < 8; y++)
	{
		OLED_WrCmd(0xb0 + y);
		OLED_WrCmd(0x01);
		OLED_WrCmd(0x10);
		for (x = 0; x < X_WIDTH; x++)
			OLED_WrDat(bmp_dat);
	}
}
/*********************OLED复位************************************/
void OLED_CLS(void)
{
	unsigned char y, x;
	for (y = 0; y < 8; y++)
	{
		OLED_WrCmd(0xb0 + y);
		OLED_WrCmd(0x01);
		OLED_WrCmd(0x10);
		for (x = 0; x < X_WIDTH; x++)
			OLED_WrDat(0);
	}
}
/*********************OLED初始化************************************/
void OLED_Init(void)
{
	vTaskDelay(pdMS_TO_TICKS(500)); // 初始化之前的延时很重要！
	esp_err_t ret = OLED_I2C_Init();
	if (ret != ESP_OK)
	{
		ESP_LOGE(TAG, "OLED I2C init failed, aborting OLED_Init");
		return;
	}

	OLED_WrCmd(0xae);		//--turn off oled panel
	OLED_WrCmd(0x00);		//---set low column address
	OLED_WrCmd(0x10);		//---set high column address
	OLED_WrCmd(0x40);		//--set start line address  Set Mapping RAM Display Start Line (0x00~0x3F)
	OLED_WrCmd(0x81);		//--set contrast control register
	OLED_WrCmd(Brightness); // Set SEG Output Current Brightness
	OLED_WrCmd(0xa1);		//--Set SEG/Column Mapping     0xa0左右反置 0xa1正常
	OLED_WrCmd(0xc8);		// Set COM/Row Scan Direction   0xc0上下反置 0xc8正常
	OLED_WrCmd(0xa6);		//--set normal display
	OLED_WrCmd(0xa8);		//--set multiplex ratio(1 to 64)
	OLED_WrCmd(0x3f);		//--1/64 duty
	OLED_WrCmd(0xd3);		//-set display offset	Shift Mapping RAM Counter (0x00~0x3F)
	OLED_WrCmd(0x00);		//-not offset
	OLED_WrCmd(0xd5);		//--set display clock divide ratio/oscillator frequency
	OLED_WrCmd(0x80);		//--set divide ratio, Set Clock as 100 Frames/Sec
	OLED_WrCmd(0xd9);		//--set pre-charge period
	OLED_WrCmd(0xf1);		// Set Pre-Charge as 15 Clocks & Discharge as 1 Clock
	OLED_WrCmd(0xda);		//--set com pins hardware configuration
	OLED_WrCmd(0x12);
	OLED_WrCmd(0xdb); //--set vcomh
	OLED_WrCmd(0x40); // Set VCOM Deselect Level
	OLED_WrCmd(0x20); //-Set Page Addressing Mode (0x00/0x01/0x02)
	OLED_WrCmd(0x02); //
	OLED_WrCmd(0x8d); //--set Charge Pump enable/disable
	OLED_WrCmd(0x14); //--set(0x10) disable
	OLED_WrCmd(0xa4); // Disable Entire Display On (0xa4/0xa5)
	OLED_WrCmd(0xa6); // Disable Inverse Display On (0xa6/a7)
	OLED_WrCmd(0xaf); //--turn on oled panel
	OLED_Fill(0x00);  // 初始清屏
	OLED_Set_Pos(0, 0);
}
/***************功能描述：显示6*8一组标准ASCII字符串	显示的坐标（x,y），y为页范围0～7****************/
// 显示的坐标（x,y），y为页范围0～7   x的范围为  0~127
// x为列，y为页
void OLED_P6x8Str(unsigned char x, unsigned char y, const char ch[])
{
	unsigned char c = 0, i = 0, j = 0;
	while (ch[j] != '\0')
	{
		c = ch[j] - 32;
		if (x > 126)
		{
			x = 0;
			y++;
		}
		OLED_Set_Pos(x, y);
		for (i = 0; i < 6; i++)
			OLED_WrDat(F6x8[c][i]);
		x += 6;
		j++;
	}
}

/*******************功能描述：显示8*16一组标准ASCII字符串	 显示的坐标（x,y），y为页范围0～7****************/
// 显示的坐标（x,y），y为页范围0～7   x的范围为  0~127
// x为列，y为页
void OLED_P8x16Str(unsigned char x, unsigned char y, const char ch[])
{
	unsigned char c = 0, i = 0, j = 0;
	while (ch[j] != '\0')
	{
		c = ch[j] - 32;
		if (x > 120)
		{
			x = 0;
			y++;
		}
		OLED_Set_Pos(x, y);
		for (i = 0; i < 8; i++)
			OLED_WrDat(F8X16[c * 16 + i]);
		OLED_Set_Pos(x, y + 1);
		for (i = 0; i < 8; i++)
			OLED_WrDat(F8X16[c * 16 + i + 8]);
		x += 8;
		j++;
	}
}

/*
功能描述：显示8*16大小的数字，数字长度4位。
显示的坐标（x,y），x为页范围：0～7   y为列范围为：0~127
*/
void OLED_P8x16_ShowNums(unsigned char x, unsigned char y, unsigned int value)
{
	char buff[5] = {0};
	// 单个数字加上0x30 ，使其变成字符
	buff[0] = value / 1000 + 0x30;			  // 千
	buff[1] = value % 1000 / 100 + 0x30;	  // 百
	buff[2] = value % 1000 % 100 / 10 + 0x30; // 十
	buff[3] = value % 1000 % 100 % 10 + 0x30; // 个
	buff[4] = '\0';
	OLED_P8x16Str(y, x, buff);
}

/*****************功能描述：显示16*16点阵  显示的坐标（x,y），y为页范围0～7****************************/
// 显示单个汉字
// 显示的坐标（x,y），y为页范围0～7   x的范围为  0~127
// x为列，y为页
void OLED_P16x16Ch(unsigned char x, unsigned char y, unsigned int N)
{
	unsigned char wm = 0;
	unsigned int adder = 32 * N;
	OLED_Set_Pos(x, y);
	for (wm = 0; wm < 16; wm++)
	{
		OLED_WrDat(Chinese_code_16x16[adder]);
		adder += 1;
	}
	OLED_Set_Pos(x, y + 1);
	for (wm = 0; wm < 16; wm++)
	{
		OLED_WrDat(Chinese_code_16x16[adder]);
		adder += 1;
	}
}

// 写入一组16x16点阵的汉字字符串（取模的点阵数据数组中需含有此字）
// 括号里的参数：(页，列，汉字字符串）
// page的范围为：0~7   column的范围为0~127
// 注意：源文件为UTF-8编码，每个汉字占3字节
void DisplayString_16x16(unsigned char page, unsigned char column, const char *text)
{
	unsigned char i, j, k;
	unsigned int address;
	j = 0;
	while (text[j] != '\0')
	{
		i = 0;
		address = 1;
		// UTF-8: 每个汉字3字节，Chinese_text_16x16中汉字依次排列，步进3
		while (Chinese_text_16x16[i] > 0x7e)
		{
			if (Chinese_text_16x16[i] == text[j])
			{
				if (Chinese_text_16x16[i + 1] == text[j + 1])
				{
					if (Chinese_text_16x16[i + 2] == text[j + 2])
					{
						address = (i / 3) * 32; // 每个汉字3字节索引，每字模32字节
						break;
					}
				}
			}
			i += 3;
		}

		if (column > 112)
		{
			column = 0;
			page += 2;
		}

		if (address != 1) // 显示汉字
		{
			for (k = 0; k < 2; k++)
			{
				OLED_Set_Pos(column, page + k);
				for (i = 0; i < 16; i++)
				{
					OLED_WrDat(Chinese_code_16x16[address]);
					address++;
				}
			}
			j += 3; // UTF-8汉字占3字节
		}
		else // 显示空白字符
		{
			for (k = 0; k < 2; k++)
			{
				OLED_Set_Pos(column, page + k);
				for (i = 0; i < 16; i++)
				{
					OLED_WrDat(0x00);
				}
			}
			j += 3; // UTF-8汉字占3字节，未找到也跳3字节
		}

		column += 16;
	}
}

// 显示16x16点阵的汉字或者ASCII码8x16点阵的字符混合字符串
// 括号里的参数：(页，列，字符串）
// page的范围为：0~7   column的范围为0~127
// 注意：源文件为UTF-8编码，每个汉字占3字节
void DisplayString_8x16_16x16(unsigned char page, unsigned char column, const char *text)
{
	char temp[4]; // UTF-8汉字3字节 + '\0'
	int i = 0;    // 用int避免unsigned char溢出

	while (text[i] != '\0')
	{
		if ((unsigned char)text[i] >= 0xE0) // UTF-8汉字首字节: 0xE0~0xEF
		{
			temp[0] = text[i];
			temp[1] = text[i + 1];
			temp[2] = text[i + 2];
			temp[3] = '\0';
			DisplayString_16x16(page, column, temp);
			column += 16;
			i += 3;
		}
		else
		{
			temp[0] = text[i];
			temp[1] = '\0';
			OLED_P8x16Str(column, page, temp);
			column += 8;
			i++;
		}

		// 换行判断
		if (column > 112)
		{
			column = 0;
			page += 2;
		}
	}
}
// 在OLED显示屏上显示数据，显示字母、数字或者汉字  16*16   8*16
// page的范围为：0~4   column的范围为0~127
void OLedDispString(unsigned char column, unsigned char page, const char *text)
{
	DisplayString_8x16_16x16(page, column, text);
}

// 16*32  显示16*32大小的数字  取模的时候选择数字为32*32
// 显示的坐标（x,y），y为页范围0～7
// 显示的坐标（x,y），y为页范围0～7   x的范围为  0~127
void OLED_P16xP32(unsigned char x, unsigned char y, unsigned int c)
{
	unsigned int i = 0;

	OLED_Set_Pos(x, y);
	for (i = 0; i < 16; i++)
	{
		OLED_WrDat(F16X32[c * 64 + i]);
	}

	OLED_Set_Pos(x, y + 1);

	for (i = 0; i < 16; i++)
	{
		OLED_WrDat(F16X32[c * 64 + i + 16]);
	}

	OLED_Set_Pos(x, y + 2);

	for (i = 0; i < 16; i++)
	{
		OLED_WrDat(F16X32[c * 64 + i + 32]);
	}
	OLED_Set_Pos(x, y + 3);

	for (i = 0; i < 16; i++)
	{
		OLED_WrDat(F16X32[c * 64 + i + 48]);
	}
}

// 32*64  显示32*32大小的数字  取模的时候选择数字为64*64
// 显示的坐标（x,y），y为页范围0～7  x的范围为  0~127
void OLED_P32xP64(unsigned char x, unsigned char y, unsigned int c)
{
	unsigned int i = 0, j = 0;

	for (j = 0; j < 8; j++)
	{
		OLED_Set_Pos(x, j);
		for (i = 0; i < 32; i++)
			OLED_WrDat(F32X64[c * 256 + i + j * 32]);
	}
}

// 64*64  显示64*64大小的数字  取模的时候选择数字为128*64
// 显示的坐标（x,y），y为页范围0～7   x的范围为  0~127
void OLED_P64xP64(unsigned char x, unsigned char y, unsigned int c)
{
	unsigned int i = 0, j = 0;

	for (j = 0; j < 8; j++)
	{
		OLED_Set_Pos(x, j);
		for (i = 0; i < 64; i++)
			OLED_WrDat(F64X64[c * 256 * 2 + i + j * 64]);
	}
}

/***********功能描述：显示显示BMP图片128×64起始点坐标(x,y),x的范围0～127，y为页的范围0～7*****************/
void Draw_BMP(unsigned char x0, unsigned char y0, unsigned char x1, unsigned char y1, unsigned char BMP[])
{
	unsigned int j = 0;
	unsigned char x, y;

	if (y1 % 8 == 0)
		y = y1 / 8;
	else
		y = y1 / 8 + 1;
	for (y = y0; y < y1; y++)
	{
		OLED_Set_Pos(x0, y);
		for (x = x0; x < x1; x++)
		{
			OLED_WrDat(BMP[j++]);
		}
	}
}
