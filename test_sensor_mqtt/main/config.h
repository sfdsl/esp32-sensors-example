#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_

#include <driver/gpio.h>
#include "hal/adc_types.h"

#define AUDIO_INPUT_SAMPLE_RATE  16000
#define AUDIO_OUTPUT_SAMPLE_RATE 24000

// 如果使用 Duplex I2S 模式，请注释下面一行
#define AUDIO_I2S_METHOD_SIMPLEX

#ifdef AUDIO_I2S_METHOD_SIMPLEX

#define AUDIO_I2S_MIC_GPIO_WS   GPIO_NUM_4
#define AUDIO_I2S_MIC_GPIO_SCK  GPIO_NUM_5
#define AUDIO_I2S_MIC_GPIO_DIN  GPIO_NUM_6
#define AUDIO_I2S_SPK_GPIO_DOUT GPIO_NUM_7
#define AUDIO_I2S_SPK_GPIO_BCLK GPIO_NUM_15
#define AUDIO_I2S_SPK_GPIO_LRCK GPIO_NUM_16

#else

#define AUDIO_I2S_GPIO_WS GPIO_NUM_4
#define AUDIO_I2S_GPIO_BCLK GPIO_NUM_5
#define AUDIO_I2S_GPIO_DIN  GPIO_NUM_6
#define AUDIO_I2S_GPIO_DOUT GPIO_NUM_7

#endif


#define BUILTIN_LED_GPIO        GPIO_NUM_48
#define BOOT_BUTTON_GPIO        GPIO_NUM_0
#define TOUCH_BUTTON_GPIO       GPIO_NUM_47
#define VOLUME_UP_BUTTON_GPIO   GPIO_NUM_40
#define VOLUME_DOWN_BUTTON_GPIO GPIO_NUM_39

#define DISPLAY_SDA_PIN GPIO_NUM_41
#define DISPLAY_SCL_PIN GPIO_NUM_42
#define DISPLAY_WIDTH   128

// #if CONFIG_OLED_SSD1306_128X32
// #define DISPLAY_HEIGHT  32
// #elif CONFIG_OLED_SSD1306_128X64
// #define DISPLAY_HEIGHT  64
// #elif CONFIG_OLED_SH1106_128X64
// #define DISPLAY_HEIGHT  64
// #define SH1106
// #else
// #error "未选择 OLED 屏幕类型"
// #endif

#define DISPLAY_MIRROR_X true
#define DISPLAY_MIRROR_Y true


// A MCP Test: Control a lamp
#define LAMP_GPIO GPIO_NUM_18
// A MCP Test: Control a buzz
#define BUZZ_GPIO GPIO_NUM_45
// A MCP Test: Get a DHT11 sensor Data
#define DHT11_GPIO GPIO_NUM_40
// A MCP Test: Get a DHT11 sensor Data
#define PWMLIGHT_GPIO GPIO_NUM_10

// A MCP Test: Get a BH1750 sensor Data
#define BH1750_SDA_GPIO GPIO_NUM_13
#define BH1750_SCL_GPIO GPIO_NUM_14

// A MCP Test: Get a PM2.5 sensor Data
#define PM25_LED_GPIO GPIO_NUM_46
#define PM25_ADC_CHANNEL ADC_CHANNEL_2

// A MCP Test: Get a Battery sensor Data
#define BATTERY_ADC_CHANNEL ADC_CHANNEL_0

// A MCP Test: Get a MQ_2 sensor Data
#define MQ2_ADC_CHANNEL ADC_CHANNEL_1


#endif // _BOARD_CONFIG_H_
