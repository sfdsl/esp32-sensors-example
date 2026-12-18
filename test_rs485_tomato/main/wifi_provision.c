/*
 * WiFi 动态配网模块
 *
 * 适用场景：设备需要经常更换使用场地，每个场地的 WiFi 名称与密码都不同。
 * 解决方式：上电后若无法连上已保存的网络，自动开启热点并启动一个配置网页，
 *          现场用手机连上热点、打开浏览器即可选择 WiFi 并输入密码，
 *          无需电脑、无需安装 APP。
 *
 * 存储：凭据保存在 NVS（namespace "wifi_cfg"），掉电不丢失。
 */
#include "wifi_provision.h"
#include "oled_display.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "provision";

/* 配网模式标志：触摸任务据此禁用本地功能 */
static volatile bool s_provision_active = false;

/* HTTP 服务句柄 */
static httpd_handle_t s_server = NULL;

/* 扫描结果最多展示的网络数，避免页面过长 */
#define MAX_AP_SHOW 20

/* 配网热点固定使用的信道与网关地址 */
#define PROVISION_CHANNEL   1
#define PROVISION_IP        "192.168.4.1"

/* ================================================================
 *  NVS 凭据读写
 * ================================================================ */

bool wifi_cred_get(char *ssid, size_t ssid_len, char *pass, size_t pass_len)
{
	if (ssid == NULL || pass == NULL || ssid_len == 0 || pass_len == 0) {
		return false;
	}

	ssid[0] = '\0';
	pass[0] = '\0';

	nvs_handle_t handle;
	esp_err_t err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READONLY, &handle);
	if (err != ESP_OK) {
		ESP_LOGW(TAG, "nvs_open(read) failed: %s", esp_err_to_name(err));
		return false;
	}

	size_t len = ssid_len;
	err = nvs_get_str(handle, WIFI_NVS_KEY_SSID, ssid, &len);
	if (err != ESP_OK || ssid[0] == '\0') {
		/* 未配置过 */
		nvs_close(handle);
		return false;
	}

	len = pass_len;
	/* 开放网络可能没有密码，读取失败时保持空字符串 */
	if (nvs_get_str(handle, WIFI_NVS_KEY_PASS, pass, &len) != ESP_OK) {
		pass[0] = '\0';
	}

	nvs_close(handle);
	return true;
}

esp_err_t wifi_cred_set(const char *ssid, const char *pass)
{
	if (ssid == NULL || ssid[0] == '\0') {
		return ESP_ERR_INVALID_ARG;
	}

	nvs_handle_t handle;
	esp_err_t err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READWRITE, &handle);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "nvs_open(write) failed: %s", esp_err_to_name(err));
		return err;
	}

	err = nvs_set_str(handle, WIFI_NVS_KEY_SSID, ssid);
	if (err == ESP_OK) {
		err = nvs_set_str(handle, WIFI_NVS_KEY_PASS, pass ? pass : "");
	}
	if (err == ESP_OK) {
		err = nvs_commit(handle);
	}

	nvs_close(handle);

	if (err != ESP_OK) {
		ESP_LOGE(TAG, "save credentials failed: %s", esp_err_to_name(err));
	} else {
		ESP_LOGI(TAG, "credentials saved, ssid=%s", ssid);
	}
	return err;
}

esp_err_t wifi_cred_erase(void)
{
	nvs_handle_t handle;
	esp_err_t err = nvs_open(WIFI_NVS_NAMESPACE, NVS_READWRITE, &handle);
	if (err != ESP_OK) {
		return err;
	}

	nvs_erase_key(handle, WIFI_NVS_KEY_SSID);
	nvs_erase_key(handle, WIFI_NVS_KEY_PASS);
	err = nvs_commit(handle);
	nvs_close(handle);

	ESP_LOGI(TAG, "credentials erased");
	return err;
}

/* ================================================================
 *  表单解析工具
 * ================================================================ */

/* URL 解码：把 %XX 还原为字符，'+' 还原为空格 */
static void url_decode(char *dst, const char *src, size_t dst_len)
{
	size_t i = 0;

	if (dst_len == 0) {
		return;
	}

	while (src && *src && i < dst_len - 1) {
		if (*src == '%' && src[1] && src[2]) {
			char hex[3] = { src[1], src[2], '\0' };
			dst[i++] = (char)strtol(hex, NULL, 16);
			src += 3;
		} else if (*src == '+') {
			dst[i++] = ' ';
			src++;
		} else {
			dst[i++] = *src++;
		}
	}
	dst[i] = '\0';
}

/*
 * 从表单正文中取出指定字段的值。
 * 正文形如 "ssid=abc&password=123&ssid_manual="。
 * 只匹配 "&key=" 或开头处的 "key="，避免 "ssid" 误匹配到 "ssid_manual"。
 */
static void form_get(const char *body, const char *key, char *out, size_t out_len)
{
	char raw[128];
	size_t key_len = strlen(key);
	const char *p = body;

	if (out_len == 0) {
		return;
	}
	out[0] = '\0';

	while (p && (p = strstr(p, key)) != NULL) {
		bool at_start = (p == body) || (*(p - 1) == '&');
		if (at_start && p[key_len] == '=') {
			const char *val = p + key_len + 1;
			const char *end = strchr(val, '&');
			size_t val_len = end ? (size_t)(end - val) : strlen(val);

			if (val_len >= sizeof(raw)) {
				val_len = sizeof(raw) - 1;
			}
			memcpy(raw, val, val_len);
			raw[val_len] = '\0';

			url_decode(out, raw, out_len);
			return;
		}
		p += key_len;
	}
}

/* HTML 转义：SSID 由用户环境决定，可能含有 < > & " 等字符 */
static void html_escape(char *dst, size_t dst_len, const char *src)
{
	size_t j = 0;

	if (dst_len == 0) {
		return;
	}

	for (size_t i = 0; src && src[i] && (j + 7) < dst_len; i++) {
		switch (src[i]) {
		case '<':  memcpy(dst + j, "&lt;", 4);   j += 4; break;
		case '>':  memcpy(dst + j, "&gt;", 4);   j += 4; break;
		case '&':  memcpy(dst + j, "&amp;", 5);  j += 5; break;
		case '"':  memcpy(dst + j, "&quot;", 6); j += 6; break;
		case '\'': memcpy(dst + j, "&#39;", 5);  j += 5; break;
		default:   dst[j++] = src[i]; break;
		}
	}
	dst[j] = '\0';
}

/* ================================================================
 *  网页内容
 * ================================================================ */

static const char *HTML_HEAD =
	"<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
	"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
	"<title>ESP32 WiFi Setup</title><style>"
	"body{font-family:-apple-system,Helvetica,Arial,sans-serif;margin:0;padding:16px;"
	"background:#eef1f5;color:#333}"
	".card{background:#fff;border-radius:10px;padding:20px;max-width:420px;margin:0 auto;"
	"box-shadow:0 2px 10px rgba(0,0,0,.08)}"
	"h2{margin:0 0 4px;font-size:20px}"
	".sub{color:#888;font-size:13px;margin-bottom:16px}"
	"label{display:block;margin:14px 0 6px;font-size:14px;color:#555}"
	"select,input{width:100%;padding:10px;font-size:16px;border:1px solid #ccc;"
	"border-radius:6px;box-sizing:border-box;background:#fff}"
	"button{width:100%;margin-top:22px;padding:13px;font-size:16px;font-weight:600;"
	"background:#007bff;color:#fff;border:0;border-radius:6px}"
	".hint{font-size:12px;color:#999;margin-top:10px;line-height:1.5}"
	"</style></head><body><div class=\"card\">"
	"<h2>ESP32 WiFi Setup</h2>"
	"<div class=\"sub\">Choose your WiFi and enter the password</div>"
	"<form method=\"POST\" action=\"/save\">";

static const char *HTML_TAIL =
	"</select>"
	"<label>Password</label>"
	"<input type=\"password\" name=\"password\" placeholder=\"WiFi password\">"
	"<label>Or enter SSID manually</label>"
	"<input type=\"text\" name=\"ssid_manual\" placeholder=\"Only if not in the list\">"
	"<button type=\"submit\">Save &amp; Connect</button>"
	"<div class=\"hint\">Device will restart automatically after saving.<br>"
	"If the list is empty, fill in the SSID manually above.</div>"
	"</form></div></body></html>";

/* 统一的提示页面 */
static esp_err_t send_result_page(httpd_req_t *req, bool ok, const char *msg)
{
	char page[512];

	snprintf(page, sizeof(page),
		 "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
		 "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
		 "<style>body{font-family:-apple-system,Helvetica,Arial,sans-serif;"
		 "padding:40px 20px;text-align:center;background:#eef1f5}"
		 ".m{font-size:19px;font-weight:600;color:%s}</style></head><body>"
		 "<p class=\"m\">%s</p></body></html>",
		 ok ? "#28a745" : "#dc3545", msg);

	httpd_resp_set_type(req, "text/html; charset=utf-8");
	return httpd_resp_send(req, page, HTTPD_RESP_USE_STRLEN);
}

/* ================================================================
 *  扫描周围 WiFi
 * ================================================================ */

static wifi_ap_record_t *wifi_scan_aps(uint16_t *out_count)
{
	wifi_scan_config_t scan_cfg = { 0 };
	scan_cfg.show_hidden = false;

	*out_count = 0;

	esp_err_t err = esp_wifi_scan_start(&scan_cfg, true); /* true = 阻塞直到扫描完成 */
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "wifi scan failed: %s", esp_err_to_name(err));
		return NULL;
	}

	uint16_t ap_num = 0;
	esp_wifi_scan_get_ap_num(&ap_num);
	if (ap_num == 0) {
		return NULL;
	}

	if (ap_num > MAX_AP_SHOW) {
		ap_num = MAX_AP_SHOW;
	}

	wifi_ap_record_t *list = malloc(sizeof(wifi_ap_record_t) * ap_num);
	if (list == NULL) {
		ESP_LOGE(TAG, "no memory for scan result");
		return NULL;
	}

	if (esp_wifi_scan_get_ap_records(&ap_num, list) != ESP_OK) {
		free(list);
		return NULL;
	}

	*out_count = ap_num;
	ESP_LOGI(TAG, "scan done, %u AP found", ap_num);
	return list;
}

/* ================================================================
 *  HTTP 处理
 * ================================================================ */

/* GET / ：扫描并渲染配置页 */
static esp_err_t root_get_handler(httpd_req_t *req)
{
	ESP_LOGI(TAG, "GET / received from client, scanning WiFi...");

	uint16_t ap_count = 0;
	wifi_ap_record_t *ap_list = wifi_scan_aps(&ap_count);

	httpd_resp_set_type(req, "text/html; charset=utf-8");
	httpd_resp_send_chunk(req, HTML_HEAD, HTTPD_RESP_USE_STRLEN);
	httpd_resp_send_chunk(req,
		"<label>Select WiFi</label><select name=\"ssid\">"
		"<option value=\"\">-- please select --</option>",
		HTTPD_RESP_USE_STRLEN);

	for (int i = 0; i < ap_count; i++) {
		if (ap_list[i].ssid[0] == '\0') {
			continue;
		}

		char esc[128];
		char suffix[48];

		html_escape(esc, sizeof(esc), (const char *)ap_list[i].ssid);
		snprintf(suffix, sizeof(suffix),
			 " (signal %d)</option>", ap_list[i].rssi);

		/* 分段发送：SSID 转义后长度不定，拼接成单个缓冲区容易溢出 */
		httpd_resp_send_chunk(req, "<option value=\"", HTTPD_RESP_USE_STRLEN);
		httpd_resp_send_chunk(req, esc, HTTPD_RESP_USE_STRLEN);
		httpd_resp_send_chunk(req, "\">", HTTPD_RESP_USE_STRLEN);
		httpd_resp_send_chunk(req, esc, HTTPD_RESP_USE_STRLEN);
		httpd_resp_send_chunk(req, suffix, HTTPD_RESP_USE_STRLEN);
	}

	httpd_resp_send_chunk(req, HTML_TAIL, HTTPD_RESP_USE_STRLEN);
	httpd_resp_send_chunk(req, NULL, 0); /* 结束分段响应 */

	if (ap_list != NULL) {
		free(ap_list);
	}
	return ESP_OK;
}

/* POST /save ：保存凭据并重启 */
static esp_err_t save_post_handler(httpd_req_t *req)
{
	ESP_LOGI(TAG, "POST /save received, len=%d", req->content_len);

	char body[768];
	char ssid_sel[WIFI_SSID_MAX_LEN] = { 0 };
	char ssid_man[WIFI_SSID_MAX_LEN] = { 0 };
	char pass[WIFI_PASS_MAX_LEN] = { 0 };

	if (req->content_len <= 0 || req->content_len >= (int)sizeof(body)) {
		ESP_LOGE(TAG, "bad content_len=%d", req->content_len);
		return send_result_page(req, false, "Invalid request");
	}

	int received = httpd_req_recv(req, body, req->content_len);
	if (received <= 0) {
		ESP_LOGE(TAG, "recv form failed");
		return send_result_page(req, false, "Receive failed");
	}
	body[received] = '\0';

	form_get(body, "ssid_manual", ssid_man, sizeof(ssid_man));
	form_get(body, "ssid", ssid_sel, sizeof(ssid_sel));
	form_get(body, "password", pass, sizeof(pass));

	/* 手动输入的 SSID 优先 */
	const char *ssid = (ssid_man[0] != '\0') ? ssid_man : ssid_sel;

	if (ssid[0] == '\0') {
		ESP_LOGW(TAG, "empty ssid submitted");
		return send_result_page(req, false, "Please select or enter a WiFi name");
	}

	if (wifi_cred_set(ssid, pass) != ESP_OK) {
		return send_result_page(req, false, "Failed to save, please retry");
	}

	ESP_LOGI(TAG, "provision done, restarting to apply ssid=%s", ssid);

	send_result_page(req, true, "Saved! Device is restarting...");

	/* 等待响应发送完毕再重启 */
	vTaskDelay(pdMS_TO_TICKS(1500));
	esp_restart();

	return ESP_OK;
}

/* ================================================================
 *  配网模式启动
 * ================================================================ */

esp_err_t wifi_provision_start(void)
{
	/* 必须先确保 WiFi 驱动已初始化，否则 esp_netif_create_default_wifi_ap()
	 * 会因 ESP_ERR_INVALID_STATE 直接 abort，导致设备反复重启。
	 * 正常路径由 wifi_sta_init() 完成初始化，这里再防御性检查一次。 */
	wifi_mode_t mode;
	esp_err_t err = esp_wifi_get_mode(&mode);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "WiFi driver not initialized (%s), cannot start provisioning",
			 esp_err_to_name(err));
		return err;
	}

	s_provision_active = true;

	/* 用 MAC 后两字节生成后缀，多台设备同时上电也不会重名 */
	uint8_t mac[6] = { 0 };
	esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
	char ap_ssid[33];
	snprintf(ap_ssid, sizeof(ap_ssid), "ESP32-Config-%02X%02X", mac[4], mac[5]);

	/* 创建 AP 网络接口 */
	esp_netif_create_default_wifi_ap();

	/* 切换为 AP+STA：AP 供手机连接，STA 用于扫描周围网络 */
	esp_wifi_stop();
	err = esp_wifi_set_mode(WIFI_MODE_APSTA);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "set APSTA mode failed: %s", esp_err_to_name(err));
	}

	wifi_config_t ap_cfg = { 0 };
	strncpy((char *)ap_cfg.ap.ssid, ap_ssid, sizeof(ap_cfg.ap.ssid) - 1);
	ap_cfg.ap.ssid_len = strlen(ap_ssid);
	ap_cfg.ap.channel = PROVISION_CHANNEL;
	ap_cfg.ap.max_connection = 4;
	ap_cfg.ap.authmode = WIFI_AUTH_OPEN; /* 不设密码，现场操作最简 */

	ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
	ESP_ERROR_CHECK(esp_wifi_start());

	ESP_LOGI(TAG, "provision AP started: %s (open)", ap_ssid);

	/* OLED 切换到配网界面 */
	{
		oled_state_t *disp = oled_state_get();
		xSemaphoreTake(disp->mutex, portMAX_DELAY);
		snprintf(disp->ap_ssid, sizeof(disp->ap_ssid), "%s", ap_ssid);
		snprintf(disp->ap_ip, sizeof(disp->ap_ip), "%s", PROVISION_IP);
		disp->mode = DISP_MODE_CONFIG_MODE;
		xSemaphoreGive(disp->mutex);
	}

	/* 启动 HTTP 服务 */
	httpd_config_t http_cfg = HTTPD_DEFAULT_CONFIG();
	http_cfg.lru_purge_enable = true;
	http_cfg.max_uri_handlers = 4;
	http_cfg.stack_size = 8192;        /* 扫描与网页渲染需要较大栈 */
	http_cfg.recv_wait_timeout = 10;   /* 扫描耗时数秒，放宽超时 */
	http_cfg.send_wait_timeout = 10;

	err = httpd_start(&s_server, &http_cfg);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "httpd start failed: %s", esp_err_to_name(err));
		return err;
	}
	ESP_LOGI(TAG, "httpd started on port %d", http_cfg.server_port);

	/* 打印 AP 实际 IP，确认与提示给用户的地址一致 */
	{
		esp_netif_t *ap_netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
		if (ap_netif != NULL) {
			esp_netif_ip_info_t ip_info;
			if (esp_netif_get_ip_info(ap_netif, &ip_info) == ESP_OK) {
				ESP_LOGI(TAG, "AP IP: " IPSTR, IP2STR(&ip_info.ip));
			}
		}
	}

	httpd_uri_t uri_root = {
		.uri = "/",
		.method = HTTP_GET,
		.handler = root_get_handler,
		.user_ctx = NULL
	};
	httpd_uri_t uri_save = {
		.uri = "/save",
		.method = HTTP_POST,
		.handler = save_post_handler,
		.user_ctx = NULL
	};

	httpd_register_uri_handler(s_server, &uri_root);
	httpd_register_uri_handler(s_server, &uri_save);

	ESP_LOGI(TAG, "please connect to AP '%s' and open http://%s", ap_ssid, PROVISION_IP);
	return ESP_OK;
}

bool wifi_provision_is_active(void)
{
	return s_provision_active;
}
