#include "driver/i2c.h"
#include "bh1750.h"
#include "esp_log.h"
#include <stdio.h>


static const char *TAG = "i2c-bh1750";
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
void bh1750_read_light(uint8_t *data)
{
    bh1750_set_measure_mode(BH1750_CON_H_RES_MODE, 180);

    // get recv
    bh1750_recv(data, 2);
}

/**
 * @brief i2c master initialization
 */
int i2c_master_init(void)
{
    int i2c_master_port = I2C_MASTER_NUM;

    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_MASTER_SDA_IO,
        .scl_io_num = I2C_MASTER_SCL_IO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_MASTER_FREQ_HZ_SLOW,
    };

    i2c_param_config(i2c_master_port, &conf);

    return i2c_driver_install(i2c_master_port, conf.mode, I2C_MASTER_RX_BUF_DISABLE, I2C_MASTER_TX_BUF_DISABLE, 0);
}
