#include "oled_display.h"
#include "oled.h"
#include "freertos/task.h"
#include "esp_log.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static const char *TAG = "OLED";

/* ===================================================================
 *  Part A — State initialisation
 * =================================================================== */

static oled_state_t g_oled_state = {0};

oled_state_t *oled_state_get(void)
{
    return &g_oled_state;
}

void oled_display_init(void)
{
    g_oled_state.mutex = xSemaphoreCreateMutex();
    assert(g_oled_state.mutex != NULL);

    OLED_Init();
    OLED_CLS();

    g_oled_state.mode           = DISP_MODE_BOOT;
    g_oled_state.wifi_connected = false;
    g_oled_state.mqtt_connected = false;
    g_oled_state.ntp_synced     = false;
    g_oled_state.mpr121_ok      = false;
    g_oled_state.last_channel     = 0xFF;
    g_oled_state.last_song        = 0;
    g_oled_state.total_touches    = 0;
    g_oled_state.total_throne_pats = 0;

    /* 配网信息由 wifi_provision 在进入配网模式时填充 */
    g_oled_state.ap_ssid[0] = '\0';
    g_oled_state.ap_ip[0]   = '\0';

    snprintf(g_oled_state.boot_line1, sizeof(g_oled_state.boot_line1), "System Boot...");
    g_oled_state.boot_line2[0] = '\0';
    g_oled_state.boot_line3[0] = '\0';
    g_oled_state.boot_line4[0] = '\0';

    ESP_LOGI(TAG, "OLED display initialised");
}

/* ===================================================================
 *  Part B — Mutex helpers
 * =================================================================== */

static void state_lock(void)
{
    xSemaphoreTake(g_oled_state.mutex, portMAX_DELAY);
}

static void state_unlock(void)
{
    xSemaphoreGive(g_oled_state.mutex);
}

/* ===================================================================
 *  Part C — Render functions
 * =================================================================== */

/* --- render_boot -------------------------------------------------- */
static void render_boot(void)
{
    state_lock();

    /* Print each boot line at its designated page */
    OLED_P8x16Str(0, 0, g_oled_state.boot_line1);   /* row 1, pages 0-1 */
    OLED_P8x16Str(0, 2, g_oled_state.boot_line2);   /* row 2, pages 2-3 */
    OLED_P8x16Str(0, 4, g_oled_state.boot_line3);   /* row 3, pages 4-5 */
    OLED_P8x16Str(0, 6, g_oled_state.boot_line4);   /* row 4, pages 6-7 */

    /* Auto-transition to DEFAULT when all subsystems are up */
    if (g_oled_state.wifi_connected &&
        g_oled_state.mqtt_connected &&
        g_oled_state.mpr121_ok) {
        g_oled_state.mode = DISP_MODE_DEFAULT;
        ESP_LOGI(TAG, "Boot complete, switching to DEFAULT mode");
    }

    state_unlock();
}

/* --- render_default ----------------------------------------------- */
static void render_default(void)
{
    char line[17];   /* 16 chars + null */

    state_lock();

    /* ---- Line 1 (page 0): status bar with wifi, mqtt, time ---- */
    {
        const char *wifi_sym = g_oled_state.wifi_connected ? "W+" : "W-";
        const char *mqtt_sym = g_oled_state.mqtt_connected ? "M+" : "M-";

        char time_str[6] = "--:--";
        if (g_oled_state.current_time.tm_year >= 120) {  /* year >= 2020 */
            snprintf(time_str, sizeof(time_str), "%02d:%02d",
                     g_oled_state.current_time.tm_hour,
                     g_oled_state.current_time.tm_min);
        }

        snprintf(line, sizeof(line), "%-3s %-3s  %5s",
                 wifi_sym, mqtt_sym, time_str);
        OLED_P8x16Str(0, 0, line);
    }

    /* ---- Line 2 (page 2): last touch info ---- */
    if (g_oled_state.last_channel != 0xFF) {
        snprintf(line, sizeof(line), "Ch:%02u Song:%04u",
                 g_oled_state.last_channel,
                 g_oled_state.last_song);
    } else {
        snprintf(line, sizeof(line), "Touch to play");
    }
    OLED_P8x16Str(0, 2, line);

    /* ---- Line 3 (page 4): total touches ---- */
    snprintf(line, sizeof(line), "Total: %04u",
             (unsigned int)(g_oled_state.total_touches > 9999
                            ? 9999 : g_oled_state.total_touches));
    OLED_P8x16Str(0, 4, line);

    /* ---- Line 4 (page 6): throne pat total ---- */
    if (g_oled_state.total_throne_pats > 0) {
        snprintf(line, sizeof(line), "Pats: %04u",
                 (unsigned int)(g_oled_state.total_throne_pats > 9999
                                ? 9999 : g_oled_state.total_throne_pats));
    } else {
        snprintf(line, sizeof(line), "                ");  /* 16 spaces */
    }
    OLED_P8x16Str(0, 6, line);

    state_unlock();
}

/* --- render_touch_overlay ----------------------------------------- */
static void render_touch_overlay(void)
{
    char line[17];

    state_lock();

    /* Line 1 */
    snprintf(line, sizeof(line), "> NOW PLAYING");
    OLED_P8x16Str(0, 0, line);

    /* Line 2 */
    if (g_oled_state.last_channel != 0xFF) {
        snprintf(line, sizeof(line), "Channel : %02u",
                 g_oled_state.last_channel);
    } else {
        snprintf(line, sizeof(line), "Channel : --");
    }
    OLED_P8x16Str(0, 2, line);

    /* Line 3 */
    snprintf(line, sizeof(line), "Song No.: %04u",
             g_oled_state.last_song);
    OLED_P8x16Str(0, 4, line);

    /* Line 4 */
    snprintf(line, sizeof(line), "Uploading...");
    OLED_P8x16Str(0, 6, line);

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

    /* Only update line 4 (page 6) */
    OLED_P8x16Str(0, 6, line);

    state_unlock();
}

/* --- render_throne_pat -------------------------------------------- */
static void render_throne_pat(void)
{
    char line[17];

    state_lock();

    snprintf(line, sizeof(line), "> THRONE PAT!");
    OLED_P8x16Str(0, 0, line);

    snprintf(line, sizeof(line), "Ch: %02u", g_oled_state.last_channel);
    OLED_P8x16Str(0, 2, line);

    snprintf(line, sizeof(line), "Pat: TRUE");
    OLED_P8x16Str(0, 4, line);

    snprintf(line, sizeof(line), "                ");
    OLED_P8x16Str(0, 6, line);

    state_unlock();
}

/* --- render_error_wifi -------------------------------------------- */
static void render_error_wifi(void)
{
    char line[17];

    OLED_CLS();

    snprintf(line, sizeof(line), "!! WIFI LOST !!");
    OLED_P8x16Str(0, 0, line);

    snprintf(line, sizeof(line), "Reconnecting...");
    OLED_P8x16Str(0, 2, line);
}

/* --- render_error_mqtt -------------------------------------------- */
static void render_error_mqtt(void)
{
    char line[17];

    OLED_CLS();

    snprintf(line, sizeof(line), "!! MQTT LOST !!");
    OLED_P8x16Str(0, 0, line);

    snprintf(line, sizeof(line), "Reconnecting...");
    OLED_P8x16Str(0, 2, line);
}

/* --- render_error_mpr121 ------------------------------------------ */
static void render_error_mpr121(void)
{
    char line[17];

    OLED_CLS();

    snprintf(line, sizeof(line), "!! MPR121 ERR !!");
    OLED_P8x16Str(0, 0, line);

    snprintf(line, sizeof(line), "I2C Error");
    OLED_P8x16Str(0, 2, line);

    state_lock();
    snprintf(line, sizeof(line), "Code: 0x%02X",
             g_oled_state.mpr121_error_code);
    state_unlock();
    OLED_P8x16Str(0, 4, line);
}

/* --- render_config_mode ------------------------------------------- */
/* WiFi 配网模式：提示用户连接热点并用手机打开配置页 */
static void render_config_mode(void)
{
    char line[17];

    state_lock();

    snprintf(line, sizeof(line), "> CONFIG MODE");
    OLED_P8x16Str(0, 0, line);

    /* 热点名形如 ESP32-Config-3A2B，超长时截断显示 */
    snprintf(line, sizeof(line), "AP:%.13s", g_oled_state.ap_ssid);
    OLED_P8x16Str(0, 2, line);

    snprintf(line, sizeof(line), "IP:%.13s", g_oled_state.ap_ip);
    OLED_P8x16Str(0, 4, line);

    snprintf(line, sizeof(line), "Open by phone");
    OLED_P8x16Str(0, 6, line);

    state_unlock();
}

/* ===================================================================
 *  Part D — Display task (state machine)
 * =================================================================== */

void oled_display_task(void *arg)
{
    TickType_t upload_start = 0;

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
            /* Update current time before rendering */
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

        case DISP_MODE_TOUCH_OVERLAY:
            render_touch_overlay();

            /* Immediately transition to upload-result mode */
            state_lock();
            g_oled_state.mode = DISP_MODE_UPLOAD_RESULT;
            state_unlock();

            render_upload_result();

            /* Wait up to 3 seconds, or until mode changes */
            upload_start = xTaskGetTickCount();
            while ((xTaskGetTickCount() - upload_start) < pdMS_TO_TICKS(3000)) {
                vTaskDelay(pdMS_TO_TICKS(100));
                state_lock();
                mode = g_oled_state.mode;
                state_unlock();
                if (mode != DISP_MODE_UPLOAD_RESULT)
                    break;
            }

            /* Restore to default if still showing upload result */
            state_lock();
            if (g_oled_state.mode == DISP_MODE_UPLOAD_RESULT) {
                g_oled_state.mode = DISP_MODE_DEFAULT;
            }
            state_unlock();
            break;

        case DISP_MODE_UPLOAD_RESULT:
            render_upload_result();

            upload_start = xTaskGetTickCount();
            while ((xTaskGetTickCount() - upload_start) < pdMS_TO_TICKS(3000)) {
                vTaskDelay(pdMS_TO_TICKS(100));
                state_lock();
                mode = g_oled_state.mode;
                state_unlock();
                if (mode != DISP_MODE_UPLOAD_RESULT)
                    break;
            }

            state_lock();
            if (g_oled_state.mode == DISP_MODE_UPLOAD_RESULT) {
                g_oled_state.mode = DISP_MODE_DEFAULT;
            }
            state_unlock();
            break;

        case DISP_MODE_THRONE_PAT:
            render_throne_pat();

            /* Wait 2 seconds then restore to default */
            upload_start = xTaskGetTickCount();
            while ((xTaskGetTickCount() - upload_start) < pdMS_TO_TICKS(2000)) {
                vTaskDelay(pdMS_TO_TICKS(100));
                state_lock();
                mode = g_oled_state.mode;
                state_unlock();
                if (mode != DISP_MODE_THRONE_PAT)
                    break;
            }

            state_lock();
            if (g_oled_state.mode == DISP_MODE_THRONE_PAT) {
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

        case DISP_MODE_ERROR_MPR121:
            render_error_mpr121();
            vTaskDelay(pdMS_TO_TICKS(500));
            OLED_CLS();
            vTaskDelay(pdMS_TO_TICKS(500));
            break;

        case DISP_MODE_CONFIG_MODE:
            /* 配网界面保持常亮，便于用户照着输入地址 */
            render_config_mode();
            vTaskDelay(pdMS_TO_TICKS(500));
            break;
        }
    }
}
