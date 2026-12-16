# WiFi 动态配网设计（SoftAP 网页配网）

日期：2026-09-16
状态：设计已确认，待实现

## 1. 背景与目标

设备（ESP32-S3 + MPR121 触摸 + OLED + MP3 + MQTT）需要经常更换使用场地，
每次场地的 WiFi 名称与密码都不同。

当前实现把凭据硬编码在 `main/mqtt/simple_wifi_sta.cc`：

```c
#define DEFAULT_WIFI_SSID     "amj11"
#define DEFAULT_WIFI_PASSWORD "66666666"
```

每次换场地都要改代码、重新编译烧录，不可接受。

**目标**：现场无需电脑、无需安装 APP，仅用手机即可完成 WiFi 配置。

## 2. 前置结论

MQTT 服务器为公网地址，换场地无需变更：

```c
#define MQTT_URI "mqtt://101.34.216.166:1883"
```

因此**只需动态化 WiFi SSID/密码**，MQTT 配置保持不动。

## 3. 方案选择

| 方案 | 配置方式 | 现场可行性 |
|------|---------|-----------|
| **A. SoftAP 网页配网** | 手机连热点，浏览器填表 | ✅ 零安装、零接线 |
| B. SmartConfig | 手机装 APP 一键配网 | ⚠️ 依赖 APP，iOS 兼容性差 |
| C. 串口命令 | USB 接电脑发命令 | ❌ 与"经常换场地"矛盾 |
| D. 多 SSID 备份列表 | 预存多个网络自动轮询 | ⚠️ 新网络仍连不上 |

**选定方案 A**。理由：换场地时操作者手上大概率只有手机，SoftAP 网页配网是唯一
"零安装、零接线"的方案，且可扫描周围网络列表，避免手输 SSID 出错。

**触发方式**：全自动。上电后读 NVS 凭据尝试连接，**60 秒内未获取 IP 即自动进入
配网模式**。换场地必然触发，无需任何人工操作。

## 4. 架构设计

### 4.1 启动流程

```
app_main / mqtt_task
      │
      ├─ nvs_flash_init()
      │
      ├─ 读 NVS: wifi_cfg / ssid, pass
      │
      ├─ 无凭据 ─────────────────────┐
      │                              │
      └─ 有凭据 → wifi_sta_init()    │
                     │               │
              等待 IP，超时 60s      │
                     │               │
          ┌──────────┴──────────┐    │
          │                     │    │
       拿到 IP               超时    │
          │                     │    │
   obtain_time()          wifi_sta_stop()
   mqtt_start()                 │    │
                        进入配网模式 ◄┘
                               │
                     esp_restart() 后回到起点
```

### 4.2 配网模式流程

```
esp_wifi_set_mode(WIFI_MODE_APSTA)   ← AP+STA 并存，AP 供手机连、STA 用于扫描
      │
开热点  ESP32-Config-XXXX            ← XXXX 取 MAC 后 2 字节，多设备不冲突
      │
启 HTTP server @ 192.168.4.1:80
      │
OLED 切到 DISP_MODE_CONFIG_MODE
      │
手机连热点 → 浏览器访问 192.168.4.1
      │
GET  /       → 扫描周围 WiFi，渲染下拉列表 + 密码框 + 手动输入框
POST /save   → 保存到 NVS → 返回成功页 → esp_restart()
```

### 4.3 OLED 显示

```
DISP_MODE_CONFIG_MODE:
  ┌──────────────────┐
  │  > CONFIG MODE   │   page 0
  │ AP:ESP32-Conf    │   page 2
  │ 192.168.4.1      │   page 4
  │ Use phone web    │   page 6
  └──────────────────┘
```

## 5. 组件设计

### 5.1 新增 `main/wifi_provision.c/.h`

```c
/* 凭据读写（NVS namespace "wifi_cfg"） */
bool      wifi_cred_get(char *ssid, size_t ssid_len,
                        char *pass, size_t pass_len);
esp_err_t wifi_cred_set(const char *ssid, const char *pass);
esp_err_t wifi_cred_erase(void);

/* 启动配网模式（不返回，成功后 esp_restart） */
esp_err_t wifi_provision_start(void);
```

HTTP 处理函数：

| 路由 | 方法 | 功能 |
|------|------|------|
| `/` | GET | 扫描 WiFi 并渲染配置页 |
| `/save` | POST | 解析表单，写 NVS，返回成功页 |

网页内嵌为 C 字符串常量，无外部文件依赖。表单字段：

- `ssid`：扫描结果下拉选择（必选其一）
- `ssid_manual`：手动输入（当目标网络为隐藏 SSID 时使用）
- `password`：密码输入框

服务端优先取 `ssid_manual`（非空时），否则取 `ssid`。

### 5.2 改造 `main/mqtt/simple_wifi_sta.cc`

- 删除 `DEFAULT_WIFI_SSID` / `DEFAULT_WIFI_PASSWORD` 宏
- `wifi_sta_init()` 改为从 NVS 读取凭据；无凭据时返回错误
- 新增 `wifi_sta_stop()`：停止 STA 与自动重连，供转配网前调用
- `WIFI_EVENT_STA_DISCONNECTED` 中设置 OLED 错误模式时，
  **需排除 `DISP_MODE_CONFIG_MODE`**，避免配网界面被覆盖

### 5.3 改造 `main/mqtt/mqtt_task.cc`

- NVS 初始化前移到本任务开头（已是现状，保留）
- 等待 WiFi 由 `portMAX_DELAY` 改为 `pdMS_TO_TICKS(60000)`
- 超时或凭据缺失时：`wifi_sta_stop()` → `wifi_provision_start()`
- 配网模式期间**不启动 MQTT**，音乐/触摸本地功能不受影响

### 5.4 改造 `main/oled_display.c/.h`

- `oled_display_mode_t` 新增 `DISP_MODE_CONFIG_MODE`
- 新增 `render_config_mode()`，显示热点名与访问地址
- `render_boot()` 的自动切换条件（wifi && mqtt && mpr121）天然不满足，
  不会误覆盖配网界面

### 5.5 改造 `main/CMakeLists.txt`

```cmake
idf_component_register(
    SRCS "mp3.c" "main.c" "oled_display.c" "wifi_provision.c"
         "mqtt/mqtt_task.cc" "mqtt/simple_wifi_sta.cc"
    INCLUDE_DIRS "." "mqtt"
    REQUIRES esp_http_server esp_wifi nvs_flash)
```

## 6. 错误处理

| 场景 | 处理 |
|------|------|
| NVS 无凭据 | 直接进配网模式 |
| 60s 内未获取 IP | 停 STA，进配网模式 |
| 凭据错误（密码错） | 表现为连接超时 → 自动进配网，用户重新配置 |
| 配网页面提交空 SSID | 返回错误提示页，不写 NVS |
| NVS 写入失败 | 返回错误提示页，不重启 |
| 目标为隐藏 SSID | 通过手动输入框录入 |
| 场地为网页认证型 WiFi | **不支持**（ESP32 无法通过 captive portal），需手机开热点 |

## 7. 测试方法

1. **首次上电**（NVS 为空）→ OLED 应显示 CONFIG MODE，热点可被手机搜索到
2. 手机连热点 → 访问 192.168.4.1 → 应看到 WiFi 列表
3. 选择正确 WiFi + 密码 → 提交 → 设备重启 → 连上 → MQTT 恢复正常
4. **模拟换场地**：把手机热点改名 → 设备 60s 后自动进配网 → 重新配置成功
5. **密码错误**：故意输错 → 60s 超时 → 自动回到配网界面
6. **功能回归**：配网模式下触摸通道 0~5 应仍能播放音乐（本地功能不受影响）

## 8. 改动清单

| 文件 | 类型 | 说明 |
|------|------|------|
| `main/wifi_provision.c` | 新增 | SoftAP + HTTP 页面 + 扫描 + NVS 读写 |
| `main/wifi_provision.h` | 新增 | 对外接口声明 |
| `main/mqtt/simple_wifi_sta.cc` | 修改 | 去硬编码，改读 NVS；新增 stop |
| `main/mqtt/simple_wifi_sta.h` | 修改 | 声明 `wifi_sta_stop()` |
| `main/mqtt/mqtt_task.cc` | 修改 | 60s 超时；超时/无凭据转配网 |
| `main/oled_display.c` | 修改 | 新增配网界面渲染 |
| `main/oled_display.h` | 修改 | 新增 `DISP_MODE_CONFIG_MODE` |
| `main/CMakeLists.txt` | 修改 | 增加源文件与组件依赖 |

## 9. 设计取舍

- **配网成功后立即重启**，而非运行时热切换网络。避免管理切网时 MQTT 重连、
  SNTP 时间同步、各任务状态的复杂度。
- **配网模式保留本地功能**（触摸、音乐），仅停用依赖网络的 MQTT 上报。
- **AP 热点不设密码**，现场操作最简；配网页面仅在配网模式期间开放。
- **不做配网模式超时重启**。用户换场地后会主动配网，增加超时逻辑属多余复杂度。

## 10. 假设记录

- 假设 1：配网模式下触摸/音乐功能继续可用（用户未提异议）
- 假设 2：AP 热点不设密码（用户未提异议）
- 假设 3：MQTT 为公网地址，换场地无需变更（已由代码确认）
