# OLED 屏幕显示功能 实现计划

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 在 128×64 I2C OLED 屏幕上实现启动阶段显示、运行状态栏、触摸事件覆盖、上传结果显示、异常全屏提示等完整 UI 功能。

**Architecture:** 新建 `oled_display.c/h` 模块作为 OLED 的控制层，所有渲染集中在独立 FreeRTOS 任务 `oled_display_task` 中。其他任务（mpr121_touch、mqtt_task）通过 mutex 保护的共享状态结构体向显示模块报告事件，显示任务内部用状态机 + 定时器管理不同显示模式的切换和持续时间。

**Tech Stack:** ESP-IDF FreeRTOS, I2C (components/OLED), 8x16 ASCII + 16x16 汉字点阵

**OLED 屏幕布局（4 行，每行 16 像素高，对应 page 0-1 / 2-3 / 4-5 / 6-7）：**

```
Row 1 (page 0-1):  16 chars × 8px = 128px max
Row 2 (page 2-3):  16 chars
Row 3 (page 4-5):  16 chars
Row 4 (page 6-7):  16 chars
```

---

## Task 1: Create `oled_display.h` — 共享状态结构和 API 声明

**Files:**
- Create: `main/oled_display.h`

**Step 1: 写入头文件**

```c
#ifndef _OLED_DISPLAY_H_
#define _OLED_DISPLAY_H_

#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 显示模式枚举 */
typedef enum {
    DISP_MODE_BOOT,          // 启动阶段
    DISP_MODE_DEFAULT,       // 默认运行界面
    DISP_MODE_TOUCH_OVERLAY, // 触摸事件弹出（2 秒）
    DISP_MODE_UPLOAD_RESULT, // 上传结果提示（3 秒）
    DISP_MODE_ERROR_WIFI,    // WiFi 断开全屏
    DISP_MODE_ERROR_MQTT,    // MQTT 断开全屏
    DISP_MODE_ERROR_MPR121,  // MPR121 错误全屏
} oled_display_mode_t;

/* 上传结果枚举 */
typedef enum {
    UPLOAD_OK,       // 上传成功
    UPLOAD_FAIL,     // 上传失败（网络/MQTT未连接）
    UPLOAD_NO_ACK,   // 无 ACK 回执
    UPLOAD_RSP_ERR,  // 返回格式错误
} oled_upload_result_t;

/* 全局显示状态（mutex 保护） */
typedef struct {
    /* 连接状态 */
    bool wifi_connected;
    bool mqtt_connected;
    bool ntp_synced;
    bool mpr121_ok;

    /* 启动阶段信息 */
    char boot_line1[17];  // 第1行（System Boot...）
    char boot_line2[17];  // 第2行（MPR121 / WiFi 状态）
    char boot_line3[17];  // 第3行（SSID / IP）
    char boot_line4[17];  // 第4行（NTP / MQTT 状态）

    /* 触摸信息 */
    uint8_t last_channel;     // 最近触摸通道 (0-9)
    uint8_t last_song;        // 最近播放歌曲编号 (1-30)
    uint32_t total_touches;   // 累计触摸次数

    /* 上传结果 */
    oled_upload_result_t upload_result;

    /* 时间 */
    struct tm current_time;

    /* 错误码 */
    uint8_t mpr121_error_code;

    /* 当前显示模式（仅 display task 写入） */
    oled_display_mode_t mode;

    SemaphoreHandle_t mutex;
} oled_state_t;

/* 获取全局状态指针 */
oled_state_t *oled_state_get(void);

/* 初始化 OLED 和显示模块（由 app_main 调用，在创建 display 任务前） */
void oled_display_init(void);

/* OLED 显示任务入口 */
void oled_display_task(void *arg);

#ifdef __cplusplus
}
#endif

#endif
```

---

## Task 2: Create `oled_display.c` — 显示模块实现（第一部分：基础层）

**Files:**
- Create: `main/oled_display.c`

**Step 1: 创建文件骨架和全局状态初始化**

```c
#include "oled_display.h"
#include "oled.h"
#include "esp_log.h"
#include "freertos/task.h"
#include <string.h>
#include <time.h>

static const char *TAG = "oled_disp";

/* 全局状态实例 */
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

    /* 设置初始启动状态 */
    g_oled_state.mode = DISP_MODE_BOOT;
    g_oled_state.wifi_connected = false;
    g_oled_state.mqtt_connected = false;
    g_oled_state.ntp_synced = false;
    g_oled_state.mpr121_ok = false;
    g_oled_state.last_channel = 0xFF; // 无效值
    g_oled_state.last_song = 0;
    g_oled_state.total_touches = 0;

    snprintf(g_oled_state.boot_line1, sizeof(g_oled_state.boot_line1), "System Boot...");
    g_oled_state.boot_line2[0] = '\0';
    g_oled_state.boot_line3[0] = '\0';
    g_oled_state.boot_line4[0] = '\0';

    ESP_LOGI(TAG, "oled_display_init done");
}
```

**Step 2: 实现辅助函数 — 安全获取状态快照**

```c
/* 获取状态快照（加锁） */
static void state_lock(void)
{
    xSemaphoreTake(g_oled_state.mutex, portMAX_DELAY);
}

static void state_unlock(void)
{
    xSemaphoreGive(g_oled_state.mutex);
}
```

---

## Task 3: `oled_display.c` — 第二部分：各界面渲染函数

**Files:**
- Modify: `main/oled_display.c`

**Step 1: Boot 界面渲染**

```c
/* 渲染启动界面 */
static void render_boot(void)
{
    state_lock();
    OLED_CLS();

    if (g_oled_state.boot_line1[0])
        OLED_P8x16Str(0, 0, g_oled_state.boot_line1);
    if (g_oled_state.boot_line2[0])
        OLED_P8x16Str(0, 2, g_oled_state.boot_line2);
    if (g_oled_state.boot_line3[0])
        OLED_P8x16Str(0, 4, g_oled_state.boot_line3);
    if (g_oled_state.boot_line4[0])
        OLED_P8x16Str(0, 6, g_oled_state.boot_line4);

    /* 如果全部就绪，自动切换到 DEFAULT */
    if (g_oled_state.wifi_connected && g_oled_state.mqtt_connected &&
        g_oled_state.mpr121_ok) {
        g_oled_state.mode = DISP_MODE_DEFAULT;
    }
    state_unlock();
}
```

**Step 2: 默认界面渲染 — 状态栏 + 信息行**

```c
/* 格式化状态栏：WiFi图标 + MQTT图标 + 时间 */
static void format_status_bar(char *buf, size_t buf_size)
{
    char time_str[10] = "--:--";
    struct tm *t = &g_oled_state.current_time;
    /* 仅当年份合理时才显示时间 */
    if (t->tm_year >= (2020 - 1900)) {
        snprintf(time_str, sizeof(time_str), "%02d:%02d", t->tm_hour, t->tm_min);
    }

    const char *wifi  = g_oled_state.wifi_connected  ? "w+" : "w-";
    const char *mqtt  = g_oled_state.mqtt_connected  ? "m+" : "m-";

    snprintf(buf, buf_size, "%s %s %s", wifi, mqtt, time_str);
}

/* 渲染默认界面 */
static void render_default(void)
{
    char line1[17];
    char line2[17];
    char line3[17];

    state_lock();
    format_status_bar(line1, sizeof(line1));
    OLED_P8x16Str(0, 0, line1);

    if (g_oled_state.last_channel != 0xFF) {
        snprintf(line2, sizeof(line2), "Ch:%02d Song:%04d",
                 g_oled_state.last_channel, g_oled_state.last_song);
    } else {
        snprintf(line2, sizeof(line2), "Touch to play");
    }
    OLED_P8x16Str(0, 2, line2);

    snprintf(line3, sizeof(line3), "Total: %4lu", (unsigned long)g_oled_state.total_touches);
    OLED_P8x16Str(0, 4, line3);

    /* Line 4: 清空（如果之前有 upload result 覆盖） */
    OLED_P8x16Str(0, 6, "                ");  // 16 个空格清空第 4 行
    state_unlock();
}
```

**Step 3: 触摸事件覆盖界面**

```c
/* 渲染触摸事件覆盖 */
static void render_touch_overlay(void)
{
    char line2[17];
    char line3[17];

    state_lock();
    OLED_P8x16Str(0, 0, "> NOW PLAYING");

    snprintf(line2, sizeof(line2), "Channel : %02d", g_oled_state.last_channel);
    OLED_P8x16Str(0, 2, line2);

    snprintf(line3, sizeof(line3), "Song No.: %04d", g_oled_state.last_song);
    OLED_P8x16Str(0, 4, line3);

    OLED_P8x16Str(0, 6, "Uploading...");
    state_unlock();
}
```

**Step 4: 上传结果覆盖（仅覆盖第 4 行）**

```c
static void render_upload_result(void)
{
    const char *msg = NULL;
    state_lock();
    switch (g_oled_state.upload_result) {
        case UPLOAD_OK:      msg = "Upload OK";     break;
        case UPLOAD_FAIL:    msg = "Upload FAIL";   break;
        case UPLOAD_NO_ACK:  msg = "No ACK";        break;
        case UPLOAD_RSP_ERR: msg = "Rsp Err";       break;
    }
    /* 只在第 4 行写入，保留前 3 行的触摸覆盖内容 */
    if (msg) {
        OLED_P8x16Str(0, 6, msg);
        /* 尾部补空格清除之前残留 */
        OLED_P8x16Str(strlen(msg) * 8, 6, "        ");
    }
    state_unlock();
}
```

**Step 5: 异常全屏界面**

```c
static void render_error_wifi(void)
{
    OLED_CLS();
    OLED_P8x16Str(0, 0, "!!! WIFI LOST !!!");
    OLED_P8x16Str(0, 2, "Reconnecting...");
}

static void render_error_mqtt(void)
{
    OLED_CLS();
    OLED_P8x16Str(0, 0, "!!! MQTT LOST !!!");
    OLED_P8x16Str(0, 2, "Reconnecting...");
}

static void render_error_mpr121(void)
{
    char line3[17];
    state_lock();
    OLED_CLS();
    OLED_P8x16Str(0, 0, "!!! MPR121 ERR !!!");
    OLED_P8x16Str(0, 2, "I2C Error");
    snprintf(line3, sizeof(line3), "Code: 0x%02X", g_oled_state.mpr121_error_code);
    OLED_P8x16Str(0, 4, line3);
    state_unlock();
}
```

---

## Task 4: `oled_display.c` — 第三部分：OLED 显示任务 + 状态机

**Files:**
- Modify: `main/oled_display.c`

**Step 1: 实现状态机任务**

```c
void oled_display_task(void *arg)
{
    TickType_t overlay_start = 0;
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
            render_default();
            vTaskDelay(pdMS_TO_TICKS(1000)); // 每秒刷新时间
            break;

        case DISP_MODE_TOUCH_OVERLAY:
            render_touch_overlay();
            overlay_start = xTaskGetTickCount();
            /* 在此循环内等待 2 秒，期间检查是否有 upload result 到来 */
            state_lock();
            g_oled_state.mode = DISP_MODE_UPLOAD_RESULT; // 假设接下来就是上传结果
            state_unlock();
            upload_start = xTaskGetTickCount();
            render_upload_result();
            /* 等待 3 秒后恢复默认 */
            while ((xTaskGetTickCount() - upload_start) < pdMS_TO_TICKS(3000)) {
                vTaskDelay(pdMS_TO_TICKS(100));
                /* 如果在此窗口内发生异常，切出 */
                state_lock();
                mode = g_oled_state.mode;
                state_unlock();
                if (mode != DISP_MODE_UPLOAD_RESULT) break;
            }
            /* 恢复默认 */
            state_lock();
            if (g_oled_state.mode == DISP_MODE_UPLOAD_RESULT ||
                g_oled_state.mode == DISP_MODE_TOUCH_OVERLAY) {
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
                if (mode != DISP_MODE_UPLOAD_RESULT) break;
            }
            state_lock();
            if (g_oled_state.mode == DISP_MODE_UPLOAD_RESULT) {
                g_oled_state.mode = DISP_MODE_DEFAULT;
            }
            state_unlock();
            break;

        case DISP_MODE_ERROR_WIFI:
            render_error_wifi();
            /* 每秒重绘一次（实现"闪烁"感用交替空白） */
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
        }
    }
}
```

---

## Task 5: 集成 — 修改 `main.c`，加入 OLED 初始化和任务创建

**Files:**
- Modify: `main/main.c`

**Step 1: 添加 OLED 相关 include 和初始化**

在 `main.c` 顶部 `#include "mqtt/mqtt_task.h"` 之后添加：

```c
#include "oled_display.h"
```

**Step 2: 在 `app_main` 中初始化 OLED 并创建显示任务**

在 `app_main` 中，`uart1_init()` 之后、MPR121 初始化之前，插入 OLED 初始化：

```c
	// 初始化 OLED 显示
	oled_display_init();

	// 记录启动状态到 OLED
	oled_state_t *disp = oled_state_get();
	xSemaphoreTake(disp->mutex, portMAX_DELAY);
	snprintf(disp->boot_line1, sizeof(disp->boot_line1), "System Boot...");
	xSemaphoreGive(disp->mutex);
```

**Step 3: 创建 OLED 显示任务**

在 `app_main` 末尾，`mqtt_task` 创建之后，创建显示任务：

```c
	// 创建 OLED 显示任务
	xReturn = xTaskCreate(oled_display_task, "oled_disp",
			      4096, NULL, tskIDLE_PRIORITY + 2, NULL);
	if (xReturn != pdPASS) {
		ESP_LOGE(TAG, "failed to create oled_display task");
	}
```

**Step 4: MPR121 初始化成功/失败报告给 OLED**

修改 MPR121 初始化成功后的代码块，添加到 OLED：

```c
	// 报告 MPR121 成功到 OLED
	xSemaphoreTake(disp->mutex, portMAX_DELAY);
	disp->mpr121_ok = true;
	snprintf(disp->boot_line2, sizeof(disp->boot_line2), "MPR121 OK");
	xSemaphoreGive(disp->mutex);
```

修改 MPR121 初始化失败的代码块：

```c
	xSemaphoreTake(disp->mutex, portMAX_DELAY);
	disp->mpr121_ok = false;
	disp->mpr121_error_code = MPR121_getError(&s_mpr121_dev);
	snprintf(disp->boot_line2, sizeof(disp->boot_line2), "MPR121 FAIL");
	disp->mode = DISP_MODE_ERROR_MPR121;
	xSemaphoreGive(disp->mutex);
```

---

## Task 6: 集成 — 修改 `mqtt_task.cc`，报告 WiFi/MQTT/NTP 状态

**Files:**
- Modify: `main/mqtt/mqtt_task.cc`

**Step 1: 添加 include**

在文件头部添加：

```c
#include "oled_display.h"
```

**Step 2: WiFi 连接成功时报告 OLED**

在 `wifi_event_handler` 中，`WIFI_CONNECTED` 分支内，添加：

```c
void wifi_event_handler(WIFI_EV_e ev)
{
    if (ev == WIFI_CONNECTED)
    {
        xEventGroupSetBits(s_wifi_ev, WIFI_CONNECT_BIT);

        oled_state_t *disp = oled_state_get();
        xSemaphoreTake(disp->mutex, portMAX_DELAY);
        disp->wifi_connected = true;
        snprintf(disp->boot_line2, sizeof(disp->boot_line2), "WiFi Connected");
        /* 需要在 IP 事件中填 IP，这里先占位 */
        xSemaphoreGive(disp->mutex);
    }
}
```

**Step 3: MQTT 连接/断开时报告 OLED**

在 `aliot_mqtt_event_handler` 中：

```c
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "mqtt connected");
        s_is_mqtt_connected = true;
        {
            oled_state_t *disp = oled_state_get();
            xSemaphoreTake(disp->mutex, portMAX_DELAY);
            disp->mqtt_connected = true;
            snprintf(disp->boot_line4, sizeof(disp->boot_line4), "MQTT OK");
	    /* 异常消除 */
            if (disp->mode == DISP_MODE_ERROR_MQTT)
                disp->mode = DISP_MODE_DEFAULT;
            xSemaphoreGive(disp->mutex);
        }
        break;

    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGI(TAG, "mqtt disconnected");
        s_is_mqtt_connected = false;
        {
            oled_state_t *disp = oled_state_get();
            xSemaphoreTake(disp->mutex, portMAX_DELAY);
            disp->mqtt_connected = false;
            /* 只有在非 BOOT 阶段才切到错误模式，避免启动时闪烁 */
            if (disp->mode != DISP_MODE_BOOT)
                disp->mode = DISP_MODE_ERROR_MQTT;
            xSemaphoreGive(disp->mutex);
        }
        break;
```

**Step 4: NTP 时间同步成功时报告 OLED**

在 `obtain_time` 中，同步成功后：

```c
    if (timeinfo.tm_year >= (2020 - 1900)) {
        oled_state_t *disp = oled_state_get();
        xSemaphoreTake(disp->mutex, portMAX_DELAY);
        disp->ntp_synced = true;
        snprintf(disp->boot_line4, sizeof(disp->boot_line4), "NTP OK");
        /* 更新初始时间 */
        disp->current_time = timeinfo;
        xSemaphoreGive(disp->mutex);
    }
```

---

## Task 7: 集成 — 修改 `mpr121_touch_task` 和 `publish_touch_event`，报告触摸和上传结果

**Files:**
- Modify: `main/main.c` (mpr121_touch_task)
- Modify: `main/mqtt/mqtt_task.cc` (publish_touch_event)

**Step 1: 触摸事件时更新 OLED 状态**

在 `mpr121_touch_task` 中，播放音乐之后添加：

```c
				// 更新 OLED 显示状态
				oled_state_t *disp = oled_state_get();
				xSemaphoreTake(disp->mutex, portMAX_DELAY);
				disp->last_channel = i;
				disp->last_song = song;
				disp->total_touches++;
				disp->mode = DISP_MODE_TOUCH_OVERLAY;
				xSemaphoreGive(disp->mutex);
```

**Step 2: 上传成功/失败时报告**

修改 `publish_touch_event`，在 `esp_mqtt_client_publish` 调用前后设置上传结果：

```c
    /* 检查 MQTT 是否连接（已在 send 前检查） */
    int msg_id = esp_mqtt_client_publish(s_mqtt_client, MQTT_PUBLIC_TOPIC,
                                          json_str, strlen(json_str), 1, 0);

    /* 报告上传结果 */
    oled_state_t *disp = oled_state_get();
    xSemaphoreTake(disp->mutex, portMAX_DELAY);
    if (msg_id < 0) {
        disp->upload_result = UPLOAD_FAIL;
    } else {
        disp->upload_result = UPLOAD_OK;
    }
    xSemaphoreGive(disp->mutex);
```

在连接失败的早期 return 处也报告：

```c
    if (!s_is_mqtt_connected || s_mqtt_client == NULL) {
        ESP_LOGW(TAG, "mqtt not ready, skip publish (channel=%d song=%u)", channel, song);
        oled_state_t *disp = oled_state_get();
        xSemaphoreTake(disp->mutex, portMAX_DELAY);
        disp->upload_result = UPLOAD_FAIL;
        xSemaphoreGive(disp->mutex);
        return;
    }
```

**Step 3: 每秒钟更新时间到 OLED state**

在 `oled_display_task` 的 `DISP_MODE_DEFAULT` 处理中，每次循环前更新 `current_time`。这需要在 display task 内部自行获取时间：

```c
case DISP_MODE_DEFAULT:
    /* 更新当前时间 */
    state_lock();
    time_t now;
    time(&now);
    localtime_r(&now, &g_oled_state.current_time);
    state_unlock();
    render_default();
    vTaskDelay(pdMS_TO_TICKS(1000));
    break;
```

---

## Task 8: 更新 CMakeLists — 加入 `oled_display.c` 编译

**Files:**
- Modify: `main/CMakeLists.txt`

**Step 1: 修改**

```cmake
idf_component_register(SRCS "mp3.c" "main.c" "oled_display.c"
                       "mqtt/mqtt_task.cc" "mqtt/simple_wifi_sta.cc"
                       INCLUDE_DIRS "." "mqtt")
```

---

## Task 9: WiFi 断开时报告 OLED（补充 simple_wifi_sta.cc 集成）

**Files:**
- Modify: `main/mqtt/simple_wifi_sta.cc`

**Step 1: 在 `event_handler` 的 `WIFI_EVENT_STA_DISCONNECTED` 中报告**

```c
    if (event_base == WIFI_EVENT)
    {
        switch (event_id)
        {
        case WIFI_EVENT_STA_START:
            esp_wifi_connect();
            break;
        case WIFI_EVENT_STA_CONNECTED:
            ESP_LOGI(TAG, "connected to AP");
            break;
        case WIFI_EVENT_STA_DISCONNECTED:
            {
                oled_state_t *disp = oled_state_get();
                xSemaphoreTake(disp->mutex, portMAX_DELAY);
                disp->wifi_connected = false;
                if (disp->mode != DISP_MODE_BOOT)
                    disp->mode = DISP_MODE_ERROR_WIFI;
                xSemaphoreGive(disp->mutex);
            }
            esp_wifi_connect();
            ESP_LOGI(TAG, "connect to the AP fail,retry now");
            break;
        default:
            break;
        }
    }
```

并在文件头部添加 `#include "oled_display.h"`。

---

## Task 10: 编译验证 + 提交

**Step 1: 编译**

```bash
cd /home/vi3/esp32/test_examples/test_esp-idf-mpr121
idf.py build
```

**Step 2: 检查编译输出，修复任何编译错误**

**Step 3: 提交**

```bash
git add main/oled_display.h main/oled_display.c main/main.c main/CMakeLists.txt main/mqtt/mqtt_task.cc main/mqtt/simple_wifi_sta.cc
git commit -m "feat: add OLED display module with startup, status bar, touch overlay, upload result, and error screens"
```

---

## 文件清单总览

| 操作 | 文件 | 说明 |
|------|------|------|
| **创建** | `main/oled_display.h` | 状态结构体、API 声明 |
| **创建** | `main/oled_display.c` | 渲染函数 + 显示任务 + 状态机 |
| **修改** | `main/main.c` | OLED 初始化、任务创建、MPR121 状态报告、触摸事件报告 |
| **修改** | `main/mqtt/mqtt_task.cc` | WiFi/MQTT/NTP 状态报告、上传结果报告 |
| **修改** | `main/mqtt/simple_wifi_sta.cc` | WiFi 断开报告 |
| **修改** | `main/CMakeLists.txt` | 添加 oled_display.c 编译 |

## 任务执行顺序依赖

```
Task 1 → Task 2 → Task 3 → Task 4 → Task 5 → Task 6 → Task 7 → Task 8 → Task 9 → Task 10
                   └───────────────── 可并行 ──────────────┘  ↑ 集成时串行
```
