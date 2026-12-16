#include "adc.h"

static const char *TAG = "app_main";


void app_main(void)
{
    // 2. 创建任务
    xTaskCreatePinnedToCore(task_getADCValue, "task_getADCValue", 4096, NULL, 3, NULL, 0);

}
