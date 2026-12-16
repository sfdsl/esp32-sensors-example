#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "driver/i2c_master.h"
#include "bh1750.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "bh1750";

static i2c_master_bus_handle_t bh1750_i2c_bus = NULL;
static i2c_master_dev_handle_t bh1750_dev = NULL;

int i2c_master_init(gpio_num_t scl_num, gpio_num_t sda_num)
{
    i2c_master_bus_config_t bus_config = {};
    bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_config.i2c_port = I2C_MASTER_NUM;
    bus_config.scl_io_num = scl_num;
    bus_config.sda_io_num = sda_num;
    bus_config.glitch_ignore_cnt = 7;
    bus_config.flags.enable_internal_pullup = 1;

    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bh1750_i2c_bus));

    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = BH1750_SENSOR_ADDR;
    dev_cfg.scl_speed_hz = I2C_MASTER_FREQ_HZ_SLOW;

    ESP_ERROR_CHECK(i2c_master_bus_add_device(bh1750_i2c_bus, &dev_cfg, &bh1750_dev));
    return ESP_OK;
}
int bh1750_register_write_byte(uint8_t data)
{
    esp_err_t ret = i2c_master_transmit(bh1750_dev, &data, 1, I2C_MASTER_TIMEOUT_MS);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Write failed: %d", ret);
    }
    vTaskDelay(pdMS_TO_TICKS(2)); // 适当延时
    return ret;
}

int bh1750_register_read(uint8_t *data, size_t len)
{
    esp_err_t ret = i2c_master_receive(bh1750_dev, data, len, I2C_MASTER_TIMEOUT_MS);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Read failed: %d", ret);
    }
    return ret;
}

int bh1750_send(uint8_t data)
{
    return bh1750_register_write_byte(data);
}

void bh1750_set_measure_mode(uint8_t mode, uint8_t time)
{
    bh1750_send(BH1750_RESET);
    bh1750_send(mode);
    vTaskDelay(pdMS_TO_TICKS(time));
}

float bh1750_read_light()
{
    uint8_t data[2] = {0};
    bh1750_set_measure_mode(BH1750_CON_H_RES_MODE, 180);
    bh1750_register_read(data, 2);
    float lux = (data[0] << 8 | data[1]) / 1.2f;
    return lux;
}

void BH1750_Init(gpio_num_t scl_num, gpio_num_t sda_num)
{
    ESP_ERROR_CHECK(i2c_master_init(scl_num, sda_num));
    ESP_LOGI(TAG, "BH1750 I2C initialized successfully");
    bh1750_send(BH1750_POWER_ON);
    bh1750_send(BH1750_RESET);
}