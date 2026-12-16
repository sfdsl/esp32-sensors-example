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
    DISP_MODE_DEFAULT,         /**< Default status screen */
    DISP_MODE_TOUCH_OVERLAY,   /**< Touch event overlay ("Now Playing") */
    DISP_MODE_UPLOAD_RESULT,   /**< Show MQTT upload result on line 4 */
    DISP_MODE_THRONE_PAT,      /**< Throne pat trigger overlay */
    DISP_MODE_ERROR_WIFI,      /**< WiFi error screen */
    DISP_MODE_ERROR_MQTT,      /**< MQTT error screen */
    DISP_MODE_ERROR_MPR121,    /**< MPR121 error screen */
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
    bool mpr121_ok;

    /* Boot phase strings (16 chars max each + null terminator) */
    char boot_line1[17];
    char boot_line2[17];
    char boot_line3[17];
    char boot_line4[17];

    /* Touch info */
    uint8_t  last_channel;     /**< 0xFF means "none" */
    uint8_t  last_song;
    uint32_t total_touches;

    /* Upload result */
    oled_upload_result_t upload_result;

    /* Current time (updated by display task) */
    struct tm current_time;

    /* Throne pat tracking (ch 9/10/11) */
    uint32_t total_throne_pats;  /**< cumulative throne pat count */

    /* MPR121 error code */
    uint8_t mpr121_error_code;

    /* WiFi provisioning info (shown in DISP_MODE_CONFIG_MODE) */
    char ap_ssid[33];            /**< SoftAP name for the phone to join */
    char ap_ip[16];              /**< config page address, e.g. 192.168.4.1 */

    /* Current display mode — only the display task writes this */
    oled_display_mode_t mode;

    /* Mutex for thread-safe access */
    SemaphoreHandle_t mutex;
} oled_state_t;

/* ---------- API ---------- */

/**
 * @brief  Get a pointer to the global OLED state.
 * @return Pointer to the singleton oled_state_t.
 */
oled_state_t *oled_state_get(void);

/**
 * @brief  Initialise the OLED hardware and the global state.
 */
void oled_display_init(void);

/**
 * @brief  FreeRTOS task entry point for the OLED display state machine.
 * @param  arg  Unused.
 */
void oled_display_task(void *arg);

#ifdef __cplusplus
}
#endif

#endif /* OLED_DISPLAY_H */
