#include <stdio.h>
#include "esp_log.h"
#include "driver/i2c.h"
#include "bh1750.h"
#include <string.h>
#include "freertos/FreeRTOS.h"


static const char *TAG = "bh1750";
/**
 * @brief Read a sequence of bytes from a BH1750 sensor registers
 */
int bh1750_register_read(uint8_t *data, size_t len)
{
    int ret = 0;
    ret = i2c_master_read_from_device(I2C_MASTER_NUM, BH1750_SENSOR_ADDR, data, len, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);

    if (ret != 0)
        ESP_LOGI(TAG, "%s error [%02X] \n", __FUNCTION__, ret);
    return ret;
}

int bh1750_recv(uint8_t *data, size_t len)
{
    int ret;
    ret = bh1750_register_read(data, len);

    // ESP_LOGI(TAG, "%s \t 0x[%d][%d]",__FUNCTION__,data[0],data[1]);

    if (ret != 0)
        ESP_LOGI(TAG, "%s error [%02X] \n", __FUNCTION__, ret);
    return ret;
}

/**
 * @brief Write a byte to a BH1750 sensor register
 */
int bh1750_register_write_byte(uint8_t data)
{
    int ret;
    uint8_t write_buf[2] = {data, 0x00};

    ret = i2c_master_write_to_device(I2C_MASTER_NUM, BH1750_SENSOR_ADDR, write_buf, 1, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);

    return ret;
}

int bh1750_send(uint8_t data)
{
    int ret;
    ret = bh1750_register_write_byte(data);

    if (ret != 0)
        ESP_LOGI(TAG, "%s error [%d] send [%d]", __FUNCTION__, ret, data);
    return ret;
}

int bh1750_send2(uint8_t data)
{
    int ret;
    uint8_t write_buf[2] = {data, 0x00};

    ret = i2c_master_write_to_device(I2C_MASTER_NUM, BH1750_SENSOR_ADDR, write_buf, 1, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);

    if (ret != 0)
        ESP_LOGI(TAG, "%s error [%d] send [%d]", __FUNCTION__, ret, data);
    return ret;
}

void bh1750_set_measure_mode(uint8_t mode, uint8_t time)
{
    // ESP_LOGI(TAG, "%s RESET ... ",__FUNCTION__);
    bh1750_send(BH1750_RESET);

    // ESP_LOGI(TAG, "%s SETMODE ... ",__FUNCTION__);
    bh1750_send(mode);

    // wait 180ms to read
    //  ESP_LOGI(TAG, "%s WAIT ... \n",__FUNCTION__);
    vTaskDelay(pdMS_TO_TICKS(time));
}

/**
 * @brief get BH1750 sensor light value
 */
float  bh1750_read_light()
{
     uint8_t data[2];   
    bh1750_set_measure_mode(BH1750_CON_H_RES_MODE, 180);
    // get recv
    bh1750_recv(data, 2);
    // ESP_LOGI(TAG, "%s \t 0x[%02x%02x] [%d]",__FUNCTION__,data[0],data[1],data[0]*0x100 + data[1]);
    float lux = (data[0] << 8 | data[1]) / 1.2; // Convert to lux
    return lux;
}

/**
 * @brief i2c master initialization
 */
int i2c_master_init(int scl_num, int sda_num)
{
    int i2c_master_port = I2C_MASTER_NUM;

    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = sda_num,
        .scl_io_num = scl_num,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_MASTER_FREQ_HZ_SLOW,
    };

    i2c_param_config(i2c_master_port, &conf);

    return i2c_driver_install(i2c_master_port, conf.mode, I2C_MASTER_RX_BUF_DISABLE, I2C_MASTER_TX_BUF_DISABLE, 0);
}

void BH1750_Init(int scl_num, int sda_num)
{
    int ret = ESP_OK;
    uint8_t data;
    ESP_ERROR_CHECK(i2c_master_init(scl_num,sda_num));
    ESP_LOGI(TAG, "BH1750 I2C initialized successfully\n");
    data = BH1750_POWER_ON; // 发送启动命令
    if(ret != 0)
        ESP_LOGI(TAG, "ret = %X\n",ret);
    bh1750_send(data);
    bh1750_send(BH1750_RESET);
   
}

// void BH1750_Task(void)
// {
//     uint8_t data[2];   
//     while (1)
//     {
//         bh1750_read_light(data);
//         ESP_LOGI(TAG, "%s\t%d \t0x[%02x%02x] [%d]",__FUNCTION__,test,data[0],data[1],data[0]*0x100 + data[1]);
//     }
//     // ESP_ERROR_CHECK(i2c_driver_delete(I2C_MASTER_NUM));
//     // ESP_LOGI(TAG, "I2C unitialized successfully");
// }