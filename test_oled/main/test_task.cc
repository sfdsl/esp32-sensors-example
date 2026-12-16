#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "oled.h"


extern "C" void app_main(void)
{
    OLED_Init();//OLED初始化

    while(1)
    { 
       	OLED_P8x16Str(8,0,"HBSTGC");
		OLED_P8x16Str(8,2,"DCMotor");
        OLedDispString(0,4,"电流超过保护值");
		OLED_P8x16Str(8,6,"PID Control!");
    }
}
