/*	MPR121 Example

	This example code is in the Public Domain (or CC0 licensed, at your option.)

	Unless required by applicable law or agreed to in writing, this
	software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
	CONDITIONS OF ANY KIND, either express or implied.
*/
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "mpr121.h"
#include "mp3.h"
#include "mqtt/mqtt_task.h"
#include "oled_display.h"
#include "wifi_provision.h"

static const char *TAG = "MAIN";

/* 全局设备句柄，供 MPR121 触摸任务使用 */
static MPR121_t s_mpr121_dev;

/* 将通道号映射为对应的三首音乐编号（通道 0/1 使用） */
static uint8_t channel_to_rand_song(uint8_t channel)
{
	/* channel 0 -> 1,2,3
	 * channel 1 -> 4,5,6
	 */
	uint8_t base = channel * 3 + 1;
	return base + (esp_random() % 3);
}

/* ================================================================
 *  MPR121 电极诊断
 *  - 每 1 秒打印全部 12 个通道的 基线值 / 滤波值 / 触摸状态
 *  - 用于排查延长导线后电极失效的问题：
 *      * filtered 与 baseline 差值（delta）过小  → 信号太弱（充电时间不足 / 寄生电容过大）
 *      * filtered 恒为 0 或接近满量程          → 电荷饱和（需减小充电电流或时间）
 *      * 触摸与未触摸时 delta 变化不明显        → 灵敏度不足
 *  - 通过 DIAG_ENABLE 开关控制，调试完成后置 0 即可关闭
 * ================================================================ */

#define DIAG_ENABLE      0      // 1=开启诊断输出, 0=关闭
#define DIAG_INTERVAL_MS 1000   // 打印周期

#if DIAG_ENABLE
/*
 * 注意：诊断任务与触摸任务共用同一个 MPR121 设备句柄，
 * 二者通过 s_diag_mutex 串行化对 I2C 的访问，避免读数据错乱。
 * 该互斥锁在 app_main 中创建，两个任务启动前即已就绪。
 */
static SemaphoreHandle_t s_diag_mutex;

static void mpr121_diag_task(void *arg)
{
	ESP_LOGI(TAG, "===== MPR121 electrode diagnostic started =====");
	ESP_LOGI(TAG, "  delta = filtered - baseline (touch normally DROPS filtered value)");

	/* 打印关键配置寄存器，确认 CDT / CDC / 阈值 */
	{
		uint8_t afe1 = MPR121_getRegister(&s_mpr121_dev, MPR121_AFE1);
		uint8_t afe2 = MPR121_getRegister(&s_mpr121_dev, MPR121_AFE2);

		ESP_LOGI(TAG, "AFE1(0x5C)=0x%02X  global CDC = %u uA", afe1, afe1 & 0x3F);
		ESP_LOGI(TAG, "AFE2(0x5D)=0x%02X  global CDT = %u", afe2, (afe2 >> 5) & 0x07);
		ESP_LOGI(TAG, "ECR (0x5E)=0x%02X  (SFI/ESI/ECR low nibble = num electrodes)",
			 MPR121_getRegister(&s_mpr121_dev, MPR121_ECR));
		ESP_LOGI(TAG, "ACCR0(0x7B)=0x%02X  ACCR1(0x7C)=0x%02X",
			 MPR121_getRegister(&s_mpr121_dev, MPR121_ACCR0),
			 MPR121_getRegister(&s_mpr121_dev, MPR121_ACCR1));
		ESP_LOGI(TAG, "USL=%-3u TL=%-3u LSL=%-3u",
			 MPR121_getRegister(&s_mpr121_dev, MPR121_USL),
			 MPR121_getRegister(&s_mpr121_dev, MPR121_TL),
			 MPR121_getRegister(&s_mpr121_dev, MPR121_LSL));

		/* 基线跟踪参数：确认修改已生效（NCLR/NCLF/NCLT 应为 0xFF） */
		ESP_LOGI(TAG, "baseline filter: MHDR=%u NHDR=%u NCLR=%u FDLR=%u",
			 MPR121_getRegister(&s_mpr121_dev, MPR121_MHDR),
			 MPR121_getRegister(&s_mpr121_dev, MPR121_NHDR),
			 MPR121_getRegister(&s_mpr121_dev, MPR121_NCLR),
			 MPR121_getRegister(&s_mpr121_dev, MPR121_FDLR));
		ESP_LOGI(TAG, "               : NCLF=%u NCLT=%u NHDT=%u FDLT=%u",
			 MPR121_getRegister(&s_mpr121_dev, MPR121_NCLF),
			 MPR121_getRegister(&s_mpr121_dev, MPR121_NCLT),
			 MPR121_getRegister(&s_mpr121_dev, MPR121_NHDT),
			 MPR121_getRegister(&s_mpr121_dev, MPR121_FDLT));

		for (int i = 0; i < 12; i++) {
			uint8_t cdt_reg = MPR121_getRegister(&s_mpr121_dev,
							     MPR121_CDT01 + (i >> 1));
			ESP_LOGI(TAG, "cfg ch%-2d: CDC=%-2u CDT=%-2u TTH=%-3u RTH=%-3u",
				 i,
				 MPR121_getRegister(&s_mpr121_dev, MPR121_CDC0 + i),
				 (cdt_reg >> ((i % 2) << 2)) & 0x0F,
				 MPR121_getTouchThreshold(&s_mpr121_dev, i),
				 MPR121_getReleaseThreshold(&s_mpr121_dev, i));
		}
		ESP_LOGI(TAG, "注意: CDT=0 表示该电极充电时间非法/未配置，必须为 1~7");
	}
	ESP_LOGI(TAG, "==============================================");

	while (1) {
		int filtered[12];
		int baseline[12];
		bool touched[12];

		/* 一次性取回数据，尽快释放锁 */
		xSemaphoreTake(s_diag_mutex, portMAX_DELAY);
		for (int i = 0; i < 12; i++) {
			filtered[i] = MPR121_getFilteredData(&s_mpr121_dev, i);
			baseline[i] = MPR121_getBaselineData(&s_mpr121_dev, i);
			touched[i]  = MPR121_getTouchData(&s_mpr121_dev, i);
		}
		xSemaphoreGive(s_diag_mutex);

		/* 逐通道打印，便于串口工具对照观察 */
		for (int i = 0; i < 12; i++) {
			ESP_LOGI(TAG, "ch%-2d base=%-4d filt=%-4d delta=%-5d %s",
				 i, baseline[i], filtered[i],
				 filtered[i] - baseline[i],
				 touched[i] ? "TOUCH" : "     ");
		}
		ESP_LOGI(TAG, "----------------------------------------------");

		vTaskDelay(pdMS_TO_TICKS(DIAG_INTERVAL_MS));
	}
}
#endif /* DIAG_ENABLE */

/* ================================================================
 *  王座（通道 9/10/11）拍打检测
 *  - 触摸即上报 Pat="true"，松开上报 Pat="false"
 *  - 与叶片触摸（通道 0~5）采用同一套逻辑：
 *    不做时间窗口累计、不设触发阈值，触摸就直接上报
 * ================================================================ */

/**
 * MPR121 触摸检测任务
 * 轮询 12 个通道的触摸状态，触发音乐播放和 MQTT 上报
 */
static void mpr121_touch_task(void *arg)
{
	while (1) {
		/* 配网模式下禁用触摸与音乐：
		 * 设备此时处于配置状态，且触摸产生的界面会把 OLED 上的
		 * 配网提示（热点名、访问地址）覆盖掉，导致用户无法完成配置 */
		if (wifi_provision_is_active()) {
			vTaskDelay(pdMS_TO_TICKS(200));
			continue;
		}
#if DIAG_ENABLE
		/* 与诊断任务串行访问 MPR121（I2C 非线程安全） */
		if (s_diag_mutex) {
			xSemaphoreTake(s_diag_mutex, portMAX_DELAY);
			MPR121_updateAll(&s_mpr121_dev);
			xSemaphoreGive(s_diag_mutex);
		} else {
			MPR121_updateAll(&s_mpr121_dev);
		}
#else
		MPR121_updateAll(&s_mpr121_dev);
#endif
		// --- 叶片触摸：通道 0~5 触发音乐播放 ---
		for (int i = 0; i < 6; i++) {
			if (MPR121_isNewTouch(&s_mpr121_dev, i)) {
				uint8_t song;

				if (i == 2) {
					/* 通道 2：停止播放音乐（暂停，不再播背景乐） */
					ESP_LOGI(TAG, "electrode 2 touched, STOP playback");
					mp3_send_cmd(MP3_PAUSE);
					{
						oled_state_t *disp = oled_state_get();
						xSemaphoreTake(disp->mutex, portMAX_DELAY);
						disp->last_channel = i;
						disp->total_touches++;
						disp->mode = DISP_MODE_TOUCH_OVERLAY;
						xSemaphoreGive(disp->mutex);
					}
					continue;
				}

				if (i < 3) {
					/* 通道 0/1：随机播放对应的三首音乐
					 * ch0 -> 0001~0003, ch1 -> 0004~0006 */
					song = channel_to_rand_song(i);
				} else if (i == 5) {
					/* 通道 5：随机播放 0012~0015 共 4 首 */
					song = 12 + (esp_random() % 4);
				} else {
					/* 通道 3/4：固定播放单首
					 * ch3 -> 0010, ch4 -> 0011 */
					song = 10 + (i - 3);
				}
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
		// 与叶片触摸一致：触摸即上报，不做窗口累计、不设触发阈值
		for (int i = 9; i <= 11; i++) {
			if (MPR121_isNewTouch(&s_mpr121_dev, i)) {
				ESP_LOGI(TAG, "throne electrode %d touched, Pat->true", i);
				publish_pat_event(true);

				// 弹出王座拍打覆盖层
				{
					oled_state_t *disp = oled_state_get();
					xSemaphoreTake(disp->mutex, portMAX_DELAY);
					disp->last_channel = i;
					disp->total_throne_pats++;
					disp->mode = DISP_MODE_THRONE_PAT;
					xSemaphoreGive(disp->mutex);
				}
			} else if (MPR121_isNewRelease(&s_mpr121_dev, i)) {
				ESP_LOGI(TAG, "throne electrode %d released, Pat->false", i);
				publish_pat_event(false);
			}
		}

		vTaskDelay(pdMS_TO_TICKS(10));
	}
}

void app_main(void)
{
	ESP_LOGI(TAG, "CONFIG_I2C_ADDRESS=0x%X", CONFIG_I2C_ADDRESS);
	ESP_LOGI(TAG, "CONFIG_SCL_GPIO=%d", CONFIG_SCL_GPIO);
	ESP_LOGI(TAG, "CONFIG_SDA_GPIO=%d", CONFIG_SDA_GPIO);
	ESP_LOGI(TAG, "CONFIG_IRQ_GPIO=%d", CONFIG_IRQ_GPIO);

	/* 触摸/释放阈值：
	 * 导线延长后电极信号变化量减小，原 40/20 偏高容易漏触，
	 * 这里下调到 20/10 提升灵敏度；若出现误触发可再逐步调高。 */
	uint16_t touchThreshold = 20;
	uint16_t releaseThreshold = 10;

	// 初始化 MPR121
	MPR121_type(&s_mpr121_dev);
	uart1_init();
	// 等待 MP3 模块上电稳定
	vTaskDelay(pdMS_TO_TICKS(200));
	// 设置 MP3 音量为最大（30 级），需在串口初始化之后发送
	mp3_send_cmd_with_param(MP3_SET_VOLUME, 0, 30);

	// 初始化 OLED 显示
	oled_display_init();

	bool ret = MPR121_begin(&s_mpr121_dev, CONFIG_I2C_ADDRESS, touchThreshold,
				releaseThreshold, CONFIG_IRQ_GPIO, CONFIG_SDA_GPIO, CONFIG_SCL_GPIO);
	ESP_LOGI(TAG, "MPR121_begin=%d", ret);
	if (ret == false) {
		switch (MPR121_getError(&s_mpr121_dev)) {
			case NO_ERROR:
				ESP_LOGE(TAG, "no error"); break;
			case ADDRESS_UNKNOWN:
				ESP_LOGE(TAG, "incorrect address"); break;
			case READBACK_FAIL:
				ESP_LOGE(TAG, "readback failure"); break;
			case OVERCURRENT_FLAG:
				ESP_LOGE(TAG, "overcurrent on REXT pin"); break;
			case OUT_OF_RANGE:
				ESP_LOGE(TAG, "electrode out of range"); break;
			case NOT_INITED:
				ESP_LOGE(TAG, "not initialised"); break;
			default:
				ESP_LOGE(TAG, "unknown error"); break;
		}
		ESP_LOGE(TAG, "MPR121 init failed, abort");
		{
			oled_state_t *disp = oled_state_get();
			xSemaphoreTake(disp->mutex, portMAX_DELAY);
			disp->mode = DISP_MODE_ERROR_MPR121;
			xSemaphoreGive(disp->mutex);
		}
		return;
	}

	MPR121_setFFI(&s_mpr121_dev, FFI_10);
	MPR121_setSFI(&s_mpr121_dev, SFI_10);

	/* 充电时间配置：
	 * - setGlobalCDT 只写 AFE2 的全局 CDT 位，不会写入各电极的 CDT01~CDT1011 寄存器，
	 *   而这两个寄存器复位值为 0；CDT=0 属于非法值，会导致电极实际未配置、触摸失效。
	 * - 因此这里必须显式为 12 个电极逐一写入 CDT。
	 * - 使用延长导线后电极电容增大，4us 充不满，改用 32us（最长）以恢复灵敏度。 */
	MPR121_setGlobalCDT(&s_mpr121_dev, CDT_32US);
	for (int i = 0; i < 12; i++) {
		MPR121_setElectrodeCDT(&s_mpr121_dev, i, CDT_32US);
	}

	/* 自动配置（autoSetElectrodes）：
	 * - 第二个参数 fixedChargeTime 传 false，保留自动重配置能力；
	 *   传 true 会把 ACCR1 的固定充电时间位置 1，导致自动配置失败时电极被停用。
	 * - 该函数会依据 VCC 自动求取 USL/TL/LSL 并开启自动配置。 */
	MPR121_autoSetElectrodesDefault(&s_mpr121_dev, false);

	/* 自动配置会重写 AFE2（CDT 全局位）与各电极 CDC，
	 * 这里在自动配置之后再次写入电极 CDT，确保充电时间为 32us */
	for (int i = 0; i < 12; i++) {
		MPR121_setElectrodeCDT(&s_mpr121_dev, i, CDT_32US);
	}

	MPR121_updateTouchData(&s_mpr121_dev);

	// 报告 MPR121 成功到 OLED
	{
		oled_state_t *disp = oled_state_get();
		xSemaphoreTake(disp->mutex, portMAX_DELAY);
		disp->mpr121_ok = true;
		snprintf(disp->boot_line2, sizeof(disp->boot_line2), "MPR121 OK");
		xSemaphoreGive(disp->mutex);
	}

#if DIAG_ENABLE
	// 创建诊断互斥锁（触摸任务与诊断任务串行访问 MPR121 用）
	s_diag_mutex = xSemaphoreCreateMutex();
	if (s_diag_mutex == NULL) {
		ESP_LOGE(TAG, "failed to create diag mutex");
		return;
	}
#endif

	// 创建 MPR121 触摸检测任务
	BaseType_t xReturn = xTaskCreate(mpr121_touch_task, "mpr121_touch",
					 3072, NULL, tskIDLE_PRIORITY + 2, NULL);
	if (xReturn != pdPASS) {
		ESP_LOGE(TAG, "failed to create mpr121_touch task");
		return;
	}

	// 创建 MQTT 任务（定义在 mqtt_task.cc 中）
	xReturn = xTaskCreate(mqtt_task, "mqtt_task",
			      6144, NULL, tskIDLE_PRIORITY + 1, NULL);
	if (xReturn != pdPASS) {
		ESP_LOGE(TAG, "failed to create mqtt_task");
		return;
	}

#if DIAG_ENABLE
	// 创建 MPR121 电极诊断任务（调试用，优先级低于触摸任务）
	xReturn = xTaskCreate(mpr121_diag_task, "mpr121_diag",
			      4096, NULL, tskIDLE_PRIORITY + 1, NULL);
	if (xReturn != pdPASS) {
		ESP_LOGE(TAG, "failed to create mpr121_diag task");
	}
#endif

	// 创建 OLED 显示任务
	xReturn = xTaskCreate(oled_display_task, "oled_disp",
			      4096, NULL, tskIDLE_PRIORITY + 2, NULL);
	if (xReturn != pdPASS) {
		ESP_LOGE(TAG, "failed to create oled_display task");
	}

	ESP_LOGI(TAG, "all tasks created, app_main exiting");
	// app_main 返回后由 FreeRTOS 自动删除本任务
}
