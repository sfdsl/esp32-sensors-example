#include "oled_display.h"
#include "oled.h"
#include "freertos/task.h"
#include "esp_log.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static const char *TAG = "OLED";

static oled_state_t g_oled_state = {0};

oled_state_t *oled_state_get(void)
{
    return &g_oled_state;
}

static void state_lock(void)
{
    xSemaphoreTake(g_oled_state.mutex, portMAX_DELAY);
}

static void state_unlock(void)
{
    xSemaphoreGive(g_oled_state.mutex);
}

void oled_display_init(void)
{
    g_oled_state.mutex = xSemaphoreCreateMutex();
    assert(g_oled_state.mutex != NULL);

    OLED_Init();
    OLED_CLS();

    g_oled_state.mode = DISP_MODE_BOOT;
    g_oled_state.wifi_connected = false;
    g_oled_state.mqtt_connected = false;
    g_oled_state.ntp_synced = false;
    g_oled_state.upload_result = UPLOAD_OK;
    g_oled_state.temperature = 0;
    g_oled_state.humidity = 0;
    g_oled_state.light_intensity = 0;
    g_oled_state.soil_moisture = 0;
    g_oled_state.soil_temperature = 0;
    g_oled_state.soil_ph = 0;

    g_oled_state.ap_ssid[0] = '\0';
    g_oled_state.ap_ip[0] = '\0';

    snprintf(g_oled_state.boot_line1, sizeof(g_oled_state.boot_line1), "System Boot...");
    g_oled_state.boot_line2[0] = '\0';
    g_oled_state.boot_line3[0] = '\0';
    g_oled_state.boot_line4[0] = '\0';

    ESP_LOGI(TAG, "OLED display initialised");
}

void oled_display_update_sensor(uint16_t temperature, uint16_t humidity,
                                uint16_t light_intensity, uint16_t soil_moisture,
                                uint16_t soil_temperature, uint16_t soil_ph)
{
    state_lock();
    g_oled_state.temperature = temperature;
    g_oled_state.humidity = humidity;
    g_oled_state.light_intensity = light_intensity;
    g_oled_state.soil_moisture = soil_moisture;
    g_oled_state.soil_temperature = soil_temperature;
    g_oled_state.soil_ph = soil_ph;
    state_unlock();
}

static void format_tenths(char *buf, size_t len, uint16_t raw)
{
    int value = (int)(int16_t)raw;
    int abs_value = value < 0 ? -value : value;
    snprintf(buf, len, "%s%d.%d", value < 0 ? "-" : "", abs_value / 10, abs_value % 10);
}

/* --- render_boot -------------------------------------------------- */
static void render_boot(void)
{
    state_lock();

    OLED_P8x16Str(0, 0, g_oled_state.boot_line1);
    OLED_P8x16Str(0, 2, g_oled_state.boot_line2);
    OLED_P8x16Str(0, 4, g_oled_state.boot_line3);
    OLED_P8x16Str(0, 6, g_oled_state.boot_line4);

    if (g_oled_state.wifi_connected) {
        g_oled_state.mode = DISP_MODE_DEFAULT;
        ESP_LOGI(TAG, "WiFi connected, switching to DEFAULT mode");
    }

    state_unlock();
}

/* --- render_default ----------------------------------------------- */
static void render_default(void)
{
    char line[32];
    char temp_str[8];
    char soil_temp_str[8];

    state_lock();

    {
        const char *wifi_sym = g_oled_state.wifi_connected ? "W+" : "W-";
        const char *mqtt_sym = g_oled_state.mqtt_connected ? "M+" : "M-";
        char time_str[6] = "--:--";

        if (g_oled_state.current_time.tm_year >= 120) {
            snprintf(time_str, sizeof(time_str), "%02d:%02d",
                     g_oled_state.current_time.tm_hour,
                     g_oled_state.current_time.tm_min);
        }

        snprintf(line, sizeof(line), "%-3s %-3s  %5s",
                 wifi_sym, mqtt_sym, time_str);
        line[16] = '\0';
        OLED_P8x16Str(0, 0, line);
    }

    format_tenths(temp_str, sizeof(temp_str), g_oled_state.temperature);
    snprintf(line, sizeof(line), "T%s H%u.%u L%u",
             temp_str,
             (unsigned)(g_oled_state.humidity / 10),
             (unsigned)(g_oled_state.humidity % 10),
             (unsigned)g_oled_state.light_intensity);
    line[16] = '\0';
    OLED_P8x16Str(0, 2, line);

    format_tenths(soil_temp_str, sizeof(soil_temp_str), g_oled_state.soil_temperature);
    snprintf(line, sizeof(line), "S%u.%u ST%s P%u.%u",
             (unsigned)(g_oled_state.soil_moisture / 10),
             (unsigned)(g_oled_state.soil_moisture % 10),
             soil_temp_str,
             (unsigned)(g_oled_state.soil_ph / 10),
             (unsigned)(g_oled_state.soil_ph % 10));
    line[16] = '\0';
    OLED_P8x16Str(0, 4, line);

    OLED_P8x16Str(0, 6, "                ");

    state_unlock();
}

/* --- render_upload_result ----------------------------------------- */
static void render_upload_result(void)
{
    char line[17];

    state_lock();

    switch (g_oled_state.upload_result) {
    case UPLOAD_OK:
        snprintf(line, sizeof(line), "Upload OK       ");
        break;
    case UPLOAD_FAIL:
        snprintf(line, sizeof(line), "Upload FAIL     ");
        break;
    case UPLOAD_NO_ACK:
        snprintf(line, sizeof(line), "No ACK          ");
        break;
    case UPLOAD_RSP_ERR:
        snprintf(line, sizeof(line), "Rsp Err         ");
        break;
    default:
        snprintf(line, sizeof(line), "                ");
        break;
    }

    OLED_P8x16Str(0, 6, line);

    state_unlock();
}

/* --- render_error_wifi -------------------------------------------- */
static void render_error_wifi(void)
{
    OLED_CLS();
    OLED_P8x16Str(0, 0, "!! WIFI LOST !!");
    OLED_P8x16Str(0, 2, "Reconnecting...");
}

/* --- render_error_mqtt -------------------------------------------- */
static void render_error_mqtt(void)
{
    OLED_CLS();
    OLED_P8x16Str(0, 0, "!! MQTT LOST !!");
    OLED_P8x16Str(0, 2, "Reconnecting...");
}

/* --- render_config_mode ------------------------------------------- */
static void render_config_mode(void)
{
    char line[17];

    state_lock();

    OLED_P8x16Str(0, 0, "> CONFIG MODE");

    snprintf(line, sizeof(line), "AP:%.13s", g_oled_state.ap_ssid);
    OLED_P8x16Str(0, 2, line);

    snprintf(line, sizeof(line), "IP:%.13s", g_oled_state.ap_ip);
    OLED_P8x16Str(0, 4, line);

    OLED_P8x16Str(0, 6, "Open by phone");

    state_unlock();
}

/* --- display task -------------------------------------------------- */
void oled_display_task(void *arg)
{
    TickType_t hold_start;

    while (1) {
        oled_display_mode_t mode;

        state_lock();
        mode = g_oled_state.mode;
        state_unlock();

        switch (mode) {
        case DISP_MODE_BOOT:
            render_boot();
            vTaskDelay(pdMS_TO_TICKS(200));
            break;

        case DISP_MODE_DEFAULT:
            {
                time_t now;
                time(&now);
                state_lock();
                localtime_r(&now, &g_oled_state.current_time);
                state_unlock();
            }
            render_default();
            vTaskDelay(pdMS_TO_TICKS(1000));
            break;

        case DISP_MODE_UPLOAD_RESULT:
            render_upload_result();
            hold_start = xTaskGetTickCount();
            while ((xTaskGetTickCount() - hold_start) < pdMS_TO_TICKS(3000)) {
                vTaskDelay(pdMS_TO_TICKS(100));
                state_lock();
                mode = g_oled_state.mode;
                state_unlock();
                if (mode != DISP_MODE_UPLOAD_RESULT) {
                    break;
                }
            }

            state_lock();
            if (g_oled_state.mode == DISP_MODE_UPLOAD_RESULT) {
                g_oled_state.mode = DISP_MODE_DEFAULT;
            }
            state_unlock();
            break;

        case DISP_MODE_ERROR_WIFI:
            render_error_wifi();
            vTaskDelay(pdMS_TO_TICKS(500));
            OLED_CLS();
            vTaskDelay(pdMS_TO_TICKS(500));
            break;

        case DISP_MODE_ERROR_MQTT:
            render_error_mqtt();
            vTaskDelay(pdMS_TO_TICKS(500));
            OLED_CLS();
            vTaskDelay(pdMS_TO_TICKS(500));
            break;

        case DISP_MODE_CONFIG_MODE:
            render_config_mode();
            vTaskDelay(pdMS_TO_TICKS(500));
            break;

        default:
            vTaskDelay(pdMS_TO_TICKS(200));
            break;
        }
    }
}
