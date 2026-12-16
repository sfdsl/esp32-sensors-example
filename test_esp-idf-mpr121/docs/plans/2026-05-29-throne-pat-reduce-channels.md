# 缩减音乐通道 + 王座拍打检测 — Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 将音乐触发通道从 0~9 缩减为 0~5，并实现通道 9/10/11 的王座拍打检测（3 秒 ≥2 次 → Pat 上报）

**Architecture:** 在 `mpr121_touch_task` 循环中分两段处理：ch 0~5 音乐 + ch 9~11 拍打计数。拍打使用滑动窗口（环形缓冲记录最近 3 次时间戳），满足条件时调用新的 `publish_pat_event()` 发送 Pat="true" JSON。

**Tech Stack:** ESP-IDF FreeRTOS, cJSON, MQTT

---

### Task 1: 缩减音乐通道 (main.c)

**Files:**
- Modify: `main/main.c:44-66`

**Step 1: 修改通道循环范围**

将 `mpr121_touch_task` 中音乐通道循环从 `i < 10` 改为 `i < 6`：

```c
// Before (line 46):
for (int i = 0; i < 10; i++) {

// After:
for (int i = 0; i < 6; i++) {
```

同时更新 `channel_to_rand_song` 的注释，删除 ch 6-9 的说明：

```c
// Before:
static uint8_t channel_to_rand_song(uint8_t channel)
{
	/* channel 0 -> 1,2,3
	 * channel 1 -> 4,5,6
	 * ...
	 * channel 9 -> 28,29,30
	 */
	uint8_t base = channel * 3 + 1;
	return base + (esp_random() % 3);
}

// After:
static uint8_t channel_to_rand_song(uint8_t channel)
{
	/* channel 0 -> 1,2,3
	 * channel 1 -> 4,5,6
	 * ...
	 * channel 5 -> 16,17,18
	 */
	uint8_t base = channel * 3 + 1;
	return base + (esp_random() % 3);
}
```

---

### Task 2: 新增 publish_pat_event (mqtt_task.h + mqtt_task.cc)

**Files:**
- Modify: `main/mqtt/mqtt_task.h:42-43`
- Modify: `main/mqtt/mqtt_task.cc:177-221`

**Step 1: 在 mqtt_task.h 添加声明**

在 `publish_touch_event` 声明下方添加：

```c
void publish_pat_event(void);
```

**Step 2: 在 mqtt_task.cc 添加实现**

在 `publish_touch_event` 函数之后（约第 221 行后）添加：

```c
void publish_pat_event(void)
{
    if (!s_is_mqtt_connected || s_mqtt_client == NULL) {
        ESP_LOGW(TAG, "mqtt not ready, skip Pat publish");
        return;
    }

    time_t now;
    time(&now);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "device_id", "esp32_board_02");
    cJSON_AddNumberToObject(root, "timestamp", (double)now);

    cJSON *events = cJSON_CreateObject();
    cJSON_AddStringToObject(events, "Pat", "true");
    cJSON_AddItemToObject(root, "events", events);

    char *json_str = cJSON_PrintUnformatted(root);

    int msg_id = esp_mqtt_client_publish(s_mqtt_client, MQTT_PUBLIC_TOPIC,
                            json_str, strlen(json_str), 1, 0);

    ESP_LOGI(TAG, "publish Pat: json=%s msg_id=%d", json_str, msg_id);

    cJSON_free(json_str);
    cJSON_Delete(root);
}
```

---

### Task 3: 实现王座拍打检测逻辑 (main.c)

**Files:**
- Modify: `main/main.c:38-68`

**Step 1: 添加头文件**

`main.c` 需要 `<sys/time.h>` 获取毫秒时间戳（或用 `esp_timer_get_time()`）。ESP-IDF 中更推荐 `esp_timer_get_time()`，但需要 `#include "esp_timer.h"`。

在 `main.c` 已有的 include 中添加：

```c
#include "esp_timer.h"
```

**Step 2: 添加拍打追踪状态**

在 `channel_to_rand_song` 之后、`mpr121_touch_task` 之前添加：

```c
/* 王座（通道 9/10/11）拍打检测状态 */

#define THRONE_WINDOW_MS    5000   // 5 秒时间窗口
#define THRONE_PAT_THRESH   3      // 累计 3 次触发上报

static int64_t s_pat_timestamps[THRONE_PAT_THRESH] = {0};
static uint8_t s_pat_index = 0;
static bool     s_pat_reported = false;  // 本轮窗口内是否已上报

/* 检查是否满足拍打触发条件 */
static bool check_throne_pat(void)
{
    int64_t now_us = esp_timer_get_time();
    int64_t window_start_us = now_us - (int64_t)THRONE_WINDOW_MS * 1000;

    // 统计窗口内的拍打次数
    int count = 0;
    for (int i = 0; i < THRONE_PAT_THRESH; i++) {
        if (s_pat_timestamps[i] > window_start_us) {
            count++;
        }
    }
    return (count >= THRONE_PAT_THRESH && !s_pat_reported);
}

/* 记录一次王座拍打 */
static void record_throne_pat(void)
{
    s_pat_timestamps[s_pat_index] = esp_timer_get_time();
    s_pat_index = (s_pat_index + 1) % THRONE_PAT_THRESH;

    // 窗口重置检测：如果最早的拍打已经过期，允许再次上报
    int64_t window_start_us = esp_timer_get_time() - (int64_t)THRONE_WINDOW_MS * 1000;
    if (s_pat_reported) {
        // 检查是否所有记录都已过期 → 重置上报标志
        bool any_recent = false;
        for (int i = 0; i < THRONE_PAT_THRESH; i++) {
            if (s_pat_timestamps[i] > window_start_us) {
                any_recent = true;
                break;
            }
        }
        if (!any_recent) {
            s_pat_reported = false;
        }
    }
}
```

**Step 3: 在触摸任务中添加王座检测**

修改 `mpr121_touch_task` 函数，将原来的单循环拆分为两个循环：

```c
static void mpr121_touch_task(void *arg)
{
	while (1) {
		MPR121_updateAll(&s_mpr121_dev);

		// --- 叶片触摸：通道 0~5 触发音乐播放 ---
		for (int i = 0; i < 6; i++) {
			if (MPR121_isNewTouch(&s_mpr121_dev, i)) {
				uint8_t song = channel_to_rand_song(i);
				ESP_LOGI(TAG, "electrode %d touched, play song #%04d", i, song);
				mp3_send_cmd_with_param(MP3_PLAY_MP3_NUM, 0, song);
				publish_touch_event(i, song);

				// 更新 OLED 显示状态
				{
					oled_state_t *disp = oled_state_get();
					xSemaphoreTake(disp->mutex, portMAX_DELAY);
					disp->last_channel = i;
					disp->last_song = song;
					disp->total_touches++;
					disp->mode = DISP_MODE_TOUCH_OVERLAY;
					xSemaphoreGive(disp->mutex);
				}
			} else if (MPR121_isNewRelease(&s_mpr121_dev, i)) {
				ESP_LOGI(TAG, "electrode %d was just released", i);
			}
		}

		// --- 王座拍打：通道 9/10/11 检测 ---
		for (int i = 9; i <= 11; i++) {
			if (MPR121_isNewTouch(&s_mpr121_dev, i)) {
				ESP_LOGI(TAG, "throne electrode %d touched", i);
				record_throne_pat();

				if (check_throne_pat()) {
					ESP_LOGI(TAG, "throne pat trigger! 3+ touches in 5s");
					publish_pat_event();
					s_pat_reported = true;
				}
			}
		}

		vTaskDelay(pdMS_TO_TICKS(10));
	}
}
```

---

### Task 4: 编译验证

**Files:** None (build only)

**Step 1: 编译**

```bash
cd /home/vi3/esp32/test_examples/test_esp-idf-mpr121
idf.py build
```

**Expected:** 无 error，编译成功。

---

### Task 5: 提交

```bash
git add main/main.c main/mqtt/mqtt_task.h main/mqtt/mqtt_task.cc
git commit -m "feat: reduce music channels to 0-5, add throne pat detection (ch 9/10/11, 3 touches in 5s)"
```
