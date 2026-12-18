#ifndef _WIFI_PROVISION_H_
#define _WIFI_PROVISION_H_

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------- NVS 存储定义 ----------------
 * WiFi 凭据保存在 NVS 中，掉电不丢失。
 * 命名空间与键名集中在此定义，避免各处硬编码字符串。 */
#define WIFI_NVS_NAMESPACE  "wifi_cfg"
#define WIFI_NVS_KEY_SSID   "ssid"
#define WIFI_NVS_KEY_PASS   "pass"

/* SSID 最大长度 32 字节，密码最大长度 64 字节（含结尾 '\0' 需 +1） */
#define WIFI_SSID_MAX_LEN   33
#define WIFI_PASS_MAX_LEN   65

/**
 * @brief  读取已保存的 WiFi 凭据
 * @param  ssid      输出缓冲区
 * @param  ssid_len  缓冲区长度
 * @param  pass      输出缓冲区
 * @param  pass_len  缓冲区长度
 * @return true=读取成功且 SSID 非空，false=未配置或读取失败
 */
bool wifi_cred_get(char *ssid, size_t ssid_len, char *pass, size_t pass_len);

/**
 * @brief  保存 WiFi 凭据到 NVS
 * @param  ssid  WiFi 名称
 * @param  pass  密码（开放网络传空字符串）
 * @return ESP_OK 表示保存成功
 */
esp_err_t wifi_cred_set(const char *ssid, const char *pass);

/**
 * @brief  清除已保存的 WiFi 凭据
 * @return ESP_OK 表示清除成功
 */
esp_err_t wifi_cred_erase(void);

/**
 * @brief  启动配网模式（SoftAP + 手机网页配置）
 *
 *  开启热点（名称形如 ESP32-Config-3A2B，后缀取自 MAC 地址），
 *  并启动 HTTP 服务。手机连接热点后访问 192.168.4.1 即可选择
 *  周围 WiFi 并输入密码。保存成功后设备会自动重启。
 *
 * @return ESP_OK 表示配网服务启动成功
 */
esp_err_t wifi_provision_start(void);

/**
 * @brief  查询当前是否处于配网模式
 *
 *  触摸任务据此判断是否需要禁用本地功能（配网期间不响应触摸与音乐）。
 *
 * @return true=正在配网
 */
bool wifi_provision_is_active(void);

#ifdef __cplusplus
}
#endif

#endif /* _WIFI_PROVISION_H_ */
