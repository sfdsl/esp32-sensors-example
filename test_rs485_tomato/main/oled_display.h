#ifndef OLED_DISPLAY_H
#define OLED_DISPLAY_H

#include <stdint.h>
#include <stdbool.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------- Display mode enum ---------- */
typedef enum {
    DISP_MODE_BOOT,            /**< Boot / initialization screen */
    DISP_MODE_DEFAULT,         /**< Sensor status screen */
    DISP_MODE_UPLOAD_RESULT,   /**< Show MQTT upload result on line 4 */
    DISP_MODE_ERROR_WIFI,      /**< WiFi error screen */
    DISP_MODE_ERROR_MQTT,      /**< MQTT error screen */
    DISP_MODE_CONFIG_MODE      /**< WiFi provisioning screen (SoftAP) */
} oled_display_mode_t;

/* ---------- Upload result enum ---------- */
typedef enum {
    UPLOAD_OK,       /**< MQTT publish acknowledged */
    UPLOAD_FAIL,     /**< MQTT publish failed */
    UPLOAD_NO_ACK,   /**< No PUBACK received */
    UPLOAD_RSP_ERR   /**< Response packet error */
} oled_upload_result_t;

/* ---------- Shared state structure ---------- */
typedef struct {
    /* Connection status flags */
    bool wifi_connected;
    bool mqtt_connected;
    bool ntp_synced;

    /* Boot phase strings (16 chars max each + null terminator) */
    char boot_line1[17];
    char boot_line2[17];
    char boot_line3[17];
    char boot_line4[17];

    /* Sensor values (raw sensor units, temperature/humidity/pH are x10) */
    uint16_t temperature;
    uint16_t humidity;
    uint16_t light_intensity;
    uint16_t soil_moisture;
    uint16_t soil_temperature;
    uint16_t soil_ph;

    /* Upload result */
    oled_upload_result_t upload_result;

    /* Current time (updated by display task) */
    struct tm current_time;

    /* WiFi provisioning info (shown in DISP_MODE_CONFIG_MODE) */
    char ap_ssid[33];            /**< SoftAP name for the phone to join */
    char ap_ip[16];              /**< config page address, e.g. 192.168.4.1 */

    /* Current display mode */
    oled_display_mode_t mode;

    /* Mutex for thread-safe access */
    SemaphoreHandle_t mutex;
} oled_state_t;

/* ---------- API ---------- */

/**
 * @brief  Get a pointer to the global OLED state.
 */
oled_state_t *oled_state_get(void);

/**
 * @brief  Initialise the OLED hardware and the global state.
 */
void oled_display_init(void);

/**
 * @brief  Update sensor values shown on the default screen.
 */
void oled_display_update_sensor(uint16_t temperature, uint16_t humidity,
                                uint16_t light_intensity, uint16_t soil_moisture,
                                uint16_t soil_temperature, uint16_t soil_ph);

/**
 * @brief  FreeRTOS task entry point for the OLED display state machine.
 */
void oled_display_task(void *arg);

#ifdef __cplusplus
}
#endif

#endif /* OLED_DISPLAY_H */
