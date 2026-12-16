#include "adc.h"
#include <math.h>
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#if CONFIG_IDF_TARGET_ESP32
static adc_channel_t channel[2] = {ADC_CHANNEL_6, ADC_CHANNEL_7};
#else
static adc_channel_t channel[3] = {ADC_CHANNEL_0, ADC_CHANNEL_1}; // 通道0、通道1、通道2
#endif

static TaskHandle_t s_task_handle;
static const char *TAG = "adc";

// Define a buffer to store the ADC results
// 定义一个缓冲区来存储 ADC 结果
static uint32_t adcData[2] = {0}; // 根据实际通道数调整大小

// 回调函数通知任务
static bool IRAM_ATTR s_conv_done_cb(adc_continuous_handle_t handle, const adc_continuous_evt_data_t *edata, void *user_data)
{
    BaseType_t mustYield = pdFALSE;
    // Notify that ADC continuous driver has done enough number of conversions
    // 通知主任务有新数据可读。
    // 在中断服务函数（ISR）中“通知”某个任务，通常用于唤醒等待的任务。
    vTaskNotifyGiveFromISR(s_task_handle, &mustYield);

    return (mustYield == pdTRUE);
}

// 初始化ADC连续模式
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
    dig_cfg.pattern_num = channel_num; // 有多少个adc通道会被用到
    // 配置每一个adc通道
    for (int i = 0; i < channel_num; i++)
    {
        adc_pattern[i].atten = EXAMPLE_ADC_ATTEN;         // 设置每个通道的衰减系数（影响输入电压范围）
        adc_pattern[i].channel = channel[i] & 0x7;        // 设置通道号（低3位，确保在0~7范围内）
        adc_pattern[i].unit = EXAMPLE_ADC_UNIT;           // 设置ADC单元（ADC1或ADC2）
        adc_pattern[i].bit_width = EXAMPLE_ADC_BIT_WIDTH; // 设置采样位宽12位

        ESP_LOGI(TAG, "adc_pattern[%d].atten is :%" PRIx8, i, adc_pattern[i].atten);
        ESP_LOGI(TAG, "adc_pattern[%d].channel is :%" PRIx8, i, adc_pattern[i].channel);
        ESP_LOGI(TAG, "adc_pattern[%d].unit is :%" PRIx8, i, adc_pattern[i].unit);
    }
    dig_cfg.adc_pattern = adc_pattern;
    err = adc_continuous_config(handle, &dig_cfg);
    ESP_LOGI(TAG, "adc_continuous_config: %d", err);
    ESP_ERROR_CHECK(err);

    *out_handle = handle;
}

// 获取ADC数据
// 根据通道号获取对应的ADC数据
// 如果通道号超出范围，返回0或错误码
// channel取值范围为0到1（根据adcData数组大小）
uint32_t get_adc_data(uint8_t channel)
{
    if (channel < sizeof(adcData) / sizeof(adcData[0]))
    {
        return adcData[channel];
    }
    else
    {
        return 0; // 或者返回一个错误码
    }
}

float get_speed()
{
    uint32_t adc_value = get_adc_data(1); // 获取指定通道的ADC值
    float speed=0.00586*adc_value;
    return speed;
}


#define ADC_FILTER_BUF_SIZE 10

// 每个通道一个缓冲区
static uint32_t adc_filter_buf[3][ADC_FILTER_BUF_SIZE] = {0};
static uint8_t adc_filter_idx[3] = {0};

// 添加新采样并返回去极值平均值
uint32_t filter_adc_value(uint8_t channel, uint32_t new_value)
{
    if (channel >= 3) return new_value;

    // 存入环形缓冲区
    adc_filter_buf[channel][adc_filter_idx[channel]] = new_value;
    adc_filter_idx[channel] = (adc_filter_idx[channel] + 1) % ADC_FILTER_BUF_SIZE;

    // 拷贝到临时数组排序
    uint32_t temp[ADC_FILTER_BUF_SIZE];
    memcpy(temp, adc_filter_buf[channel], sizeof(temp));

    // 简单冒泡排序
    for (int i = 0; i < ADC_FILTER_BUF_SIZE - 1; ++i) {
        for (int j = 0; j < ADC_FILTER_BUF_SIZE - 1 - i; ++j) {
            if (temp[j] > temp[j + 1]) {
                uint32_t t = temp[j]; temp[j] = temp[j + 1]; temp[j + 1] = t;
            }
        }
    }

    // 去掉最大最小值后求平均
    uint32_t sum = 0;
    for (int i = 1; i < ADC_FILTER_BUF_SIZE - 1; ++i) {
        sum += temp[i];
    }
    return sum / (ADC_FILTER_BUF_SIZE - 2);
}

// 获取电池电压
float get_bat_value(uint8_t channel)
{
    // sensor_data.bat_value = get_adc_data(0)*0.001+0.3;    // 获取电池电压  Num*0.00812
    uint32_t adc_value = get_adc_data(channel); // 获取指定通道的ADC值
    float voltage = adc_value * 0.01009+0.3;        // 将ADC值转换为电压
    return voltage;                             // 返回电池电压
}


void task_getADCValue(void *param)
{
    esp_err_t ret;
    uint32_t ret_num = 0;
    uint8_t result[EXAMPLE_READ_LEN] = {0};
    memset(result, 0xcc, EXAMPLE_READ_LEN);

    // 获取当前任务句柄
    s_task_handle = xTaskGetCurrentTaskHandle();

    // 1. 初始化 ADC 连续模式驱动
    adc_continuous_handle_t handle = NULL;
    continuous_adc_init(channel, sizeof(channel) / sizeof(channel[0]), &handle);

    // 2. 初始化 ADC 校准（新API）
    adc_cali_handle_t adc_cali_handle = NULL;
    adc_cali_curve_fitting_config_t cali_config = {
        .unit_id = EXAMPLE_ADC_UNIT,
        .atten = EXAMPLE_ADC_ATTEN,
        .bitwidth = EXAMPLE_ADC_BIT_WIDTH,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_config, &adc_cali_handle) != ESP_OK)
    {
        ESP_LOGW(TAG, "ADC calibration not supported or failed");
        adc_cali_handle = NULL;
    }

    // 3. 注册 ADC 事件回调
    adc_continuous_evt_cbs_t cbs = {
        .on_conv_done = s_conv_done_cb,
    };
    ESP_ERROR_CHECK(adc_continuous_register_event_callbacks(handle, &cbs, NULL));

    // 4. 启动 ADC 连续采样
    ESP_ERROR_CHECK(adc_continuous_start(handle));

    while (1)
    {
        // 等待 ADC 采样完成的通知
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        while (1)
        {
            ret = adc_continuous_read(handle, result, EXAMPLE_READ_LEN, &ret_num, 0);
            if (ret == ESP_OK)
            {
                for (int i = 0; i < ret_num; i += SOC_ADC_DIGI_RESULT_BYTES)
                {
                    adc_digi_output_data_t *p = (adc_digi_output_data_t *)&result[i];
                    uint32_t chan_num = EXAMPLE_ADC_GET_CHANNEL(p);
                    uint32_t data = EXAMPLE_ADC_GET_DATA(p);
                    if (chan_num < SOC_ADC_CHANNEL_NUM(EXAMPLE_ADC_UNIT) && data != 0)
                    {
                        uint32_t voltage = 0;
                        if (adc_cali_handle)
                        {
                            adc_cali_raw_to_voltage(adc_cali_handle, data, (int *)&voltage);
                        }
                        else
                        {
                            voltage = data;
                        }
                        adcData[chan_num] = filter_adc_value(chan_num, voltage);
                       //ESP_LOGW(TAG, "Channel: %u, Data: %u, Voltage: %u mV",(unsigned int)chan_num, (unsigned int)data, (unsigned int)voltage);
                       ESP_LOGW(TAG, "Speed: %.2f\r\n", get_speed());
                    }
                }
                vTaskDelay(pdMS_TO_TICKS(300)); // 防止任务看门狗超时
            }
            else if (ret == ESP_ERR_TIMEOUT)
            {
                break;
            }
        }
    }

    // 5. 资源释放（一般不会执行到这里，除非任务退出）
    if (adc_cali_handle)
    {
        adc_cali_delete_scheme_curve_fitting(adc_cali_handle);
    }
    ESP_ERROR_CHECK(adc_continuous_stop(handle));
    ESP_ERROR_CHECK(adc_continuous_deinit(handle));
    vTaskDelete(NULL);
}