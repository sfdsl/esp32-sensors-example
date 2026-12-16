#include "adc.h"


#if CONFIG_IDF_TARGET_ESP32
static adc_channel_t channel[2] = {ADC_CHANNEL_6, ADC_CHANNEL_7};
#else
static adc_channel_t channel[3] = {ADC_CHANNEL_0,ADC_CHANNEL_1, ADC_CHANNEL_2}; //通道0、通道1、通道2
#endif

static TaskHandle_t s_task_handle;
static const char *TAG = "adc";

    // Define a buffer to store the ADC results
    //定义一个缓冲区来存储 ADC 结果
static uint32_t adcData[3] = {0}; // 根据实际通道数调整大小

//回调函数通知任务
static bool IRAM_ATTR s_conv_done_cb(adc_continuous_handle_t handle, const adc_continuous_evt_data_t *edata, void *user_data)
{
    BaseType_t mustYield = pdFALSE;
    //Notify that ADC continuous driver has done enough number of conversions
    //通知主任务有新数据可读。
    //在中断服务函数（ISR）中“通知”某个任务，通常用于唤醒等待的任务。
    vTaskNotifyGiveFromISR(s_task_handle, &mustYield);

    return (mustYield == pdTRUE);
}

//初始化ADC连续模式
static void continuous_adc_init(adc_channel_t *channel, uint8_t channel_num, adc_continuous_handle_t *out_handle)
{
    adc_continuous_handle_t handle = NULL;

    adc_continuous_handle_cfg_t adc_config = {
        .max_store_buf_size = 1024,
        .conv_frame_size = EXAMPLE_READ_LEN,
    };
   // ESP_ERROR_CHECK(adc_continuous_new_handle(&adc_config, &handle));

    esp_err_t err;
    err = adc_continuous_new_handle(&adc_config, &handle);
    ESP_LOGI(TAG, "adc_continuous_new_handle: %d", err);
    ESP_ERROR_CHECK(err);

    adc_continuous_config_t dig_cfg = {
        .sample_freq_hz = 20 * 1000,
        .conv_mode = EXAMPLE_ADC_CONV_MODE,
        .format = EXAMPLE_ADC_OUTPUT_TYPE,
    };

    adc_digi_pattern_config_t adc_pattern[SOC_ADC_PATT_LEN_MAX] = {0};
    dig_cfg.pattern_num = channel_num;//有多少个adc通道会被用到
    //配置每一个adc通道
    for (int i = 0; i < channel_num; i++) {
        adc_pattern[i].atten = EXAMPLE_ADC_ATTEN;// 设置每个通道的衰减系数（影响输入电压范围）
        adc_pattern[i].channel = channel[i] & 0x7;// 设置通道号（低3位，确保在0~7范围内）
        adc_pattern[i].unit = EXAMPLE_ADC_UNIT; // 设置ADC单元（ADC1或ADC2）
        adc_pattern[i].bit_width = EXAMPLE_ADC_BIT_WIDTH;  // 设置采样位宽12位

        ESP_LOGI(TAG, "adc_pattern[%d].atten is :%"PRIx8, i, adc_pattern[i].atten);
        ESP_LOGI(TAG, "adc_pattern[%d].channel is :%"PRIx8, i, adc_pattern[i].channel);
        ESP_LOGI(TAG, "adc_pattern[%d].unit is :%"PRIx8, i, adc_pattern[i].unit);
    }
    dig_cfg.adc_pattern = adc_pattern;
    err = adc_continuous_config(handle, &dig_cfg);
    ESP_LOGI(TAG, "adc_continuous_config: %d", err);
    ESP_ERROR_CHECK(err);

    *out_handle = handle;
}

//获取ADC数据
//根据通道号获取对应的ADC数据
//如果通道号超出范围，返回0或错误码   
//channel取值范围为0到2（根据adcData数组大小）
uint32_t get_adc_data(uint8_t channel)
{
    if (channel < sizeof(adcData)/sizeof(adcData[0])) {
        return adcData[channel];
    } else {
        return 0; // 或者返回一个错误码
    }
}

void task_getADCValue(void *param)
{
    esp_err_t ret;
    esp_err_t err;
    uint32_t ret_num = 0;// Number of bytes read from the ADC continuous driver
    uint8_t result[EXAMPLE_READ_LEN] = {0};
    memset(result, 0xcc, EXAMPLE_READ_LEN);

    // Initialize the ADC continuous mode driver
    //获取当前任务句柄
    //在 FreeRTOS 中，每个任务都有一个句柄（TaskHandle_t），
    s_task_handle = xTaskGetCurrentTaskHandle();

    adc_continuous_handle_t handle = NULL;
    continuous_adc_init(channel, sizeof(channel) / sizeof(adc_channel_t), &handle);

    // Register the task handle to the ADC continuous driver
    //将当前任务句柄注册到 ADC 连续模式驱动程序中，以便
    //在 ADC 采样完成时可以通知该任务。
    adc_continuous_evt_cbs_t cbs = {
        .on_conv_done = s_conv_done_cb,
    };
    //注册事件回调函数，当 ADC 连续模式采样完成时会调用该函数
    //ESP_ERROR_CHECK(adc_continuous_register_event_callbacks(handle, &cbs, NULL));
    err = adc_continuous_register_event_callbacks(handle, &cbs, NULL);
    //ESP_LOGI(TAG, "adc_continuous_register_event_callbacks: %d", err);
    ESP_ERROR_CHECK(err);
    //ESP_ERROR_CHECK(adc_continuous_start(handle));//开始 ADC 连续模式采样
    err = adc_continuous_start(handle);
    //ESP_LOGI(TAG, "adc_continuous_start: %d", err);
    ESP_ERROR_CHECK(err);
    while (1) {
        /**
         * This is to show you the way to use the ADC continuous mode driver event callback.
         * This `ulTaskNotifyTake` will block when the data processing in the task is fast.
         * However in this example, the data processing (print) is slow, so you barely block here.
         *
         * Without using this event callback (to notify this task), you can still just call
         * `adc_continuous_read()` here in a loop, with/without a certain block timeout.
         */
        //阻塞等待通知（即等待 ADC 采样完成）。
        //在任务中等待通知（阻塞），直到收到通知或超时。
        //`portMAX_DELAY` 表示一直等到收到通知
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        char unit[] = EXAMPLE_ADC_UNIT_STR(EXAMPLE_ADC_UNIT);//获取ADC单元的字符串表示  “ADC_UNIT_1” 

        while (1) {
            ret = adc_continuous_read(handle, result, EXAMPLE_READ_LEN, &ret_num, 0);
            if (ret == ESP_OK) {
                ESP_LOGI("TASK", "ret is %x, ret_num is %"PRIu32" bytes", ret, ret_num);
                //ret_num is the number of bytes read from the ADC continuous driver          
                for (int i = 0; i < ret_num; i += SOC_ADC_DIGI_RESULT_BYTES) {
                    adc_digi_output_data_t *p = (adc_digi_output_data_t*)&result[i];
                    // Check the output format
                    uint32_t chan_num = EXAMPLE_ADC_GET_CHANNEL(p);//通道号
                    uint32_t data = EXAMPLE_ADC_GET_DATA(p);//采样数据
                    /* Check the channel number validation, the data is invalid if the channel num exceed the maximum channel */
                    if (chan_num < SOC_ADC_CHANNEL_NUM(EXAMPLE_ADC_UNIT) && data!= 0) {
                        //打印数据
                        adcData[chan_num] = data; // Store the data in the adcData array
                        //ESP_LOGI(TAG, "Unit: %s, Channel: %"PRIu32", Value: %"PRIu32, unit, chan_num, data);
                      
                    } 
                    // else {
                    //     ESP_LOGW(TAG, "Invalid data [%s_%"PRIu32"_%"PRIx32"]", unit, chan_num, data);
                    // }
                }
                /**
                 * Because printing is slow, so every time you call `ulTaskNotifyTake`, it will immediately return.
                 * To avoid a task watchdog timeout, add a delay here. When you replace the way you process the data,
                 * usually you don't need this delay (as this task will block for a while).
                 */
                vTaskDelay(pdMS_TO_TICKS(300)); // Delay for 300 ms to avoid task watchdog timeout   
            } else if (ret == ESP_ERR_TIMEOUT) {
                //We try to read `EXAMPLE_READ_LEN` until API returns timeout, which means there's no available data
                break;
            }
        }
    }

    ESP_ERROR_CHECK(adc_continuous_stop(handle));
    ESP_ERROR_CHECK(adc_continuous_deinit(handle));

    vTaskDelete(NULL);//任务函数结尾加 vTaskDelete(NULL);，防止退出后出错。
}



