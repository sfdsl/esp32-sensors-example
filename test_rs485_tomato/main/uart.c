#include <string.h>
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "uart_rs485_sensor.h"
#include "oled_display.h"
#include "mqtt/mqtt_task.h"


#define TAG "uart"
#define USER_UART_NUM UART_NUM_2
#define UART_BUFFER_SIZE 1024
#define SENSOR_ADDR_SOIL 0x02
#define SENSOR_ADDR_AIR  0x01
#define MODBUS_FUNC_READ 0x03
#define UART_READ_TIMEOUT_MS 100

static uint8_t uart_buffer[UART_BUFFER_SIZE];
static uint8_t uart_rx_frame[UART_BUFFER_SIZE];
static size_t uart_rx_len = 0;

static QueueHandle_t uart_queue;
static SensorData_t sensorData_uart;
static SemaphoreHandle_t sensorData_mutex = NULL;

static void uartSend_event_task(void *pvParameters)
{
    while (1)
    {
        uartSend_EightInOneSensorCmd();
        vTaskDelay(pdMS_TO_TICKS(1500)); // 等待土壤传感器响应
        uartSend_LightHumiTempSensorCmd();
        vTaskDelay(pdMS_TO_TICKS(1500)); // 等待温湿度传感器响应
    }
    vTaskDelete(NULL);
}


static SensorData_t get_sensor_snapshot(void)
{
    SensorData_t snapshot;
    if (sensorData_mutex != NULL)
    {
        xSemaphoreTake(sensorData_mutex, portMAX_DELAY);
        snapshot = sensorData_uart;
        xSemaphoreGive(sensorData_mutex);
    }
    else
    {
        snapshot = sensorData_uart;
    }
    return snapshot;
}


static void sensor_publish_task(void *pvParameters)
{
    while (1)
    {
        vTaskDelay(pdMS_TO_TICKS(1000));
        SensorData_t snapshot = get_sensor_snapshot();
        publish_sensor_data(snapshot.temperature, snapshot.humidity, snapshot.light_intensity,
                            snapshot.soil_moisture, snapshot.soil_temperature, snapshot.soil_ph);
    }
    vTaskDelete(NULL);
}


static size_t find_frame_start(void)
{
    for (size_t i = 0; i + 2 < uart_rx_len; i++)
    {
        uint8_t addr = uart_rx_frame[i];
        uint8_t func = uart_rx_frame[i + 1];
        uint8_t byte_count = uart_rx_frame[i + 2];

        if (func != MODBUS_FUNC_READ)
        {
            continue;
        }

        if ((addr == SENSOR_ADDR_SOIL && byte_count == 0x0A) ||
            (addr == SENSOR_ADDR_AIR && byte_count == 0x10))
        {
            return i;
        }
    }
    return uart_rx_len;
}


static void process_uart_frames(void)
{
    while (uart_rx_len >= 5)
    {
        size_t start = find_frame_start();
        if (start == uart_rx_len)
        {
            if (uart_rx_len > 2)
            {
                memmove(uart_rx_frame, uart_rx_frame + uart_rx_len - 2, 2);
                uart_rx_len = 2;
            }
            return;
        }

        if (start > 0)
        {
            memmove(uart_rx_frame, uart_rx_frame + start, uart_rx_len - start);
            uart_rx_len -= start;
        }

        size_t frame_len = (size_t)uart_rx_frame[2] + 5;
        if (uart_rx_len < frame_len)
        {
            return;
        }

        if (sensorData_mutex != NULL)
        {
            xSemaphoreTake(sensorData_mutex, portMAX_DELAY);
        }

        if (uart_rx_frame[0] == SENSOR_ADDR_SOIL)
        {
            receiveUart_EightInOneSensorData_process(uart_rx_frame, frame_len, &sensorData_uart);
        }
        else
        {
            receiveUart_LightHumiTempSensorData_process(uart_rx_frame, frame_len, &sensorData_uart);
        }

        SensorData_t snapshot = sensorData_uart;

        if (sensorData_mutex != NULL)
        {
            xSemaphoreGive(sensorData_mutex);
        }

        oled_display_update_sensor(snapshot.temperature, snapshot.humidity,
                                   snapshot.light_intensity, snapshot.soil_moisture,
                                   snapshot.soil_temperature, snapshot.soil_ph);

        memmove(uart_rx_frame, uart_rx_frame + frame_len, uart_rx_len - frame_len);
        uart_rx_len -= frame_len;
    }
}


static void uart_event_task(void *pvParameters)
{
    uart_event_t event;

    while (1)
    {
        // Waiting for UART event.
        if (xQueueReceive(uart_queue, (void *)&event, (TickType_t)portMAX_DELAY))
        {
            ESP_LOGD(TAG, "uart[%d] event:", USER_UART_NUM);
            switch (event.type)
            {
            case UART_DATA: // 收到数据，先缓存再按完整 Modbus 帧解析
                if (event.size > 0)
                {
                    if (event.size > UART_BUFFER_SIZE - uart_rx_len)
                    {
                        ESP_LOGW(TAG, "UART rx buffer full, reset frame buffer");
                        uart_rx_len = 0;
                    }

                    size_t to_read = event.size;
                    if (to_read > UART_BUFFER_SIZE - uart_rx_len)
                    {
                        to_read = UART_BUFFER_SIZE - uart_rx_len;
                    }

                    int read_len = uart_read_bytes(USER_UART_NUM, uart_buffer, to_read,
                                                   pdMS_TO_TICKS(UART_READ_TIMEOUT_MS));
                    if (read_len > 0)
                    {
                        memcpy(uart_rx_frame + uart_rx_len, uart_buffer, read_len);
                        uart_rx_len += read_len;
                        process_uart_frames();
                    }
                }
                break;
            // Event of HW FIFO overflow detected
            case UART_FIFO_OVF: // 硬件 FIFO 溢出，清空输入缓冲区并重置队列。
                ESP_LOGW(TAG, "hw fifo overflow");
                uart_flush_input(USER_UART_NUM);
                xQueueReset(uart_queue);
                uart_rx_len = 0;
                break;
            // Event of UART ring buffer full
            case UART_BUFFER_FULL: // 环形缓冲区满，清空输入缓冲区并重置队列。
                ESP_LOGW(TAG, "ring buffer full");
                uart_flush_input(USER_UART_NUM);
                xQueueReset(uart_queue);
                uart_rx_len = 0;
                break;
            // Event of UART RX break detected
            case UART_BREAK: // RX 断开事件，打印日志。
                uart_flush_input(USER_UART_NUM);
                xQueueReset(uart_queue);
                uart_rx_len = 0;
                ESP_LOGW(TAG, "uart rx break");
                break;
            // Event of UART parity check error
            case UART_PARITY_ERR:
                ESP_LOGW(TAG, "uart parity error");
                uart_rx_len = 0;
                break;
            // Event of UART frame error
            case UART_FRAME_ERR:
                ESP_LOGW(TAG, "uart frame error");
                uart_rx_len = 0;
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
    ESP_ERROR_CHECK(uart_param_config(USER_UART_NUM, &uart_cfg));
    ESP_ERROR_CHECK(uart_set_pin(USER_UART_NUM, GPIO_NUM_13, GPIO_NUM_14,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE)); // tx=13, rx=14
    ESP_ERROR_CHECK(uart_driver_install(USER_UART_NUM, UART_BUFFER_SIZE, UART_BUFFER_SIZE,
                                        20, &uart_queue, 0));

    sensorData_mutex = xSemaphoreCreateMutex();
    if (sensorData_mutex == NULL)
    {
        ESP_LOGE(TAG, "Failed to create sensor data mutex");
    }

    // 初始化 OLED 及共享状态，必须在 UART/MQTT 任务之前完成
    oled_display_init();

    //select_uart_device(UART_RS485_SENSOR); // 选择RS485传感器串口
    if (xTaskCreatePinnedToCore(uart_event_task, "uart", 4096, NULL, 3, NULL, 1) != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create uart event task");
    }
    if (xTaskCreatePinnedToCore(uartSend_event_task, "uartSend", 4096, NULL, 4, NULL, 1) != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create uart send task");
    }
    if (xTaskCreate(mqtt_task, "mqtt_task", 6144, NULL, tskIDLE_PRIORITY + 1, NULL) != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create mqtt task");
    }
    if (xTaskCreate(oled_display_task, "oled_disp", 4096, NULL, tskIDLE_PRIORITY + 2, NULL) != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create oled display task");
    }
    if (xTaskCreate(sensor_publish_task, "sensor_pub", 6144, NULL, tskIDLE_PRIORITY + 1, NULL) != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create sensor publish task");
    }
}
