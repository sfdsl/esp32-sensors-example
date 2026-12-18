# 番茄巡检项目 MQTT 主题订阅与发布

更新：2026-12-16

本文汇总番茄巡检项目中所有 MQTT 客户端需要**订阅**和**发布**的主题，包括：

- 大屏 / 服务器
- 小车侧 RK3588（`mqtt_bridge.py`）
- 小车侧 ESP32-S3（小智语音控制板）
- 大棚 ESP32 采集板

下行命令字段和联调步骤详见《ESP32S3_MQTT通信协议.md》。

---

## 1. 连接参数

| 项 | 值 |
|---|---|
| Broker | `42.192.211.136` |
| MQTT 端口 | `1883`（当前测试环境，明文） |
| WebSocket 端口 | `8083`，Path `/mqtt`（仅面板调试用） |
| 小车侧 MQTT 用户名 | `robot_car` |
| 小车侧 ESP32-S3 用户名 | `robot_esp32s3` |
| 密码 | 本地配置/保存，不要写入代码仓库和文档 |
| 小车话题前缀 | `robot/car01/`（对应 `CONFIG_ROBOT_MQTT_TOPIC_PREFIX`） |
| 小车侧 ESP32-S3 设备 ID | 默认 `esp32s3-car01`（对应 `CONFIG_ROBOT_MQTT_DEVICE_ID`） |
| 大棚采集板设备 ID | 建议 `greenhouse-<board_id>`，例如 `greenhouse-gh01` |
| Client ID | 每个客户端必须全局唯一，例如 `esp32s3-car01`、`dashboard-01`、`esp32-greenhouse-01` |

> 生产环境应改为 `8883` + TLS；当前 `1883` 仅用于测试联调，不要把明文端口直接暴露到公网。

---

## 2. 主题总览

| Topic | 发布者 | 订阅者 | QoS | Retain | 用途 |
|---|---|---|---|---|---|
| `robot/car01/task` | 大屏/服务器控制端、小车侧 ESP32-S3（语音/MCP） | 小车 RK3588 | 1 | 否 | 下发小车控制任务 |
| `robot/car01/result` | 小车 RK3588 | 小车侧 ESP32-S3、大屏/服务器 | 1 | 否 | 每条控制任务的回执 |
| `robot/car01/telemetry` | 小车 RK3588 | 大屏/服务器（小车侧 ESP32-S3 可选） | 1 | 否 | 小车遥测，约 1 Hz |
| `robot/car01/sensor` | 小车侧 ESP32-S3 | 大屏/服务器 | 1 | 否 | 小车侧环境传感器数据，约 1 Hz |
| `robot/car01/presence` | 小车 RK3588 | 小车侧 ESP32-S3、大屏/服务器 | 1 | 是 | 小车在线状态 `online` / `offline` |
| `greenhouse/<board_id>/sensor` | 大棚 ESP32 采集板 | 大屏/服务器（可订阅 `greenhouse/+/sensor`） | 1 | 否 | 大棚土壤/空气环境数据，约 1 Hz |
| `greenhouse/<board_id>/command` | 大屏/服务器 | 大棚 ESP32 采集板 | 1 | 否 | 预留：后续远程控制大棚设备，当前未启用 |

---

## 3. 各端订阅 / 发布清单

### 3.1 大屏 / 服务器

需要订阅：

```text
robot/car01/telemetry        QoS 1   小车遥测（位置、速度、电量、模式等）
robot/car01/sensor           QoS 1   小车侧 ESP32-S3 环境数据（光照、温度、湿度、可燃气体）
robot/car01/result           QoS 1   小车控制命令回执
robot/car01/presence         QoS 1   小车在线状态（retain）
greenhouse/+/sensor          QoS 1   所有大棚采集板的环境数据
```

需要发布：

```text
robot/car01/task             QoS 1   控制小车（前进、后退、停止、目标点等）
```

后续如需控制大棚设备，再发布到 `greenhouse/<board_id>/command`。

### 3.2 小车 RK3588（`mqtt_bridge.py`）

需要订阅：

```text
robot/car01/task             QoS 1   接收控制命令
```

需要发布：

```text
robot/car01/result           QoS 1   每条命令的执行回执
robot/car01/telemetry        QoS 1   小车遥测，约 1 Hz
robot/car01/presence         QoS 1   在线状态（retain，带遗嘱 offline）
```

### 3.3 小车侧 ESP32-S3（小智固件）

需要发布：

```text
robot/car01/sensor           QoS 1   环境传感器数据（已实现，约 1 Hz）
robot/car01/task             QoS 1   语音/MCP 控制小车命令
```

需要订阅：

```text
robot/car01/result           QoS 1   命令回执
robot/car01/presence         QoS 1   小车在线状态
```

> `robot/car01/telemetry` 协议中建议 ESP32-S3 也可订阅，但当前 `MqttRobotLink` 只订阅 `/result` 和 `/presence`，未处理 `/telemetry`。

### 3.4 大棚 ESP32 采集板

需要发布：

```text
greenhouse/<board_id>/sensor    QoS 1   土壤温湿度、土壤 pH、空气温湿度、光照
```

需要订阅（预留，当前未启用）：

```text
greenhouse/<board_id>/command   QoS 1   接收大棚控制命令
```

示例：`board_id = gh01` 时，上报主题为 `greenhouse/gh01/sensor`，控制主题为 `greenhouse/gh01/command`。

---

## 4. 各主题消息格式

### 4.1 `robot/car01/task`（下发控制命令）

Payload 为 UTF-8 JSON 对象。公共字段：

| 字段 | 必填 | 类型 | 说明 |
|---|---|---|---|
| `dev` | 是 | string | 发送方标识；大屏建议 `dashboard-01`，ESP32-S3 为 `esp32s3-car01` |
| `ts` | 建议 | number | epoch 秒 |
| `seq` | 是 | integer | 同一 `dev` 内严格递增，重启后不能归零 |
| `req_id` | 是 | string | 唯一请求 ID，≤80 字符 |
| `action` | 是 | string | `stop` / `goal` / `intent` / `manual` / `heartbeat` |
| `args` | 否 | object | 按 `action` 填写 |

大屏控制前进 1 秒：

```json
{
  "dev": "dashboard-01",
  "ts": 1793356010.0,
  "seq": 1,
  "req_id": "dash-forward-001",
  "action": "intent",
  "args": {
    "intent": "forward",
    "args": {"duration": 1}
  }
}
```

大屏控制后退 1 秒：

```json
{
  "dev": "dashboard-01",
  "ts": 1793356011.0,
  "seq": 2,
  "req_id": "dash-back-001",
  "action": "intent",
  "args": {
    "intent": "back",
    "args": {"duration": 1}
  }
}
```

立即停止（最高优先级）：

```json
{
  "dev": "dashboard-01",
  "ts": 1793356012.0,
  "seq": 3,
  "req_id": "dash-stop-001",
  "action": "stop",
  "args": {}
}
```

其他完整命令（`goal`、`manual`、`heartbeat` 等）见《ESP32S3_MQTT通信协议.md》。

> 大屏和 ESP32-S3 都可以发布到 `robot/car01/task`，但双方必须使用不同的 `dev`，各自维护独立递增的 `seq`。如果后续需要将大屏控制通道与语音控制通道完全隔离，可新增 `robot/car01/dashboard/task`，并让小车桥同时订阅新主题。

### 4.2 `robot/car01/result`（小车命令回执）

```json
{
  "req_id": "dash-forward-001",
  "ok": true,
  "msg": "已执行",
  "dev": "car01",
  "ts": 1793356001.4,
  "seq": 27
}
```

| 字段 | 说明 |
|---|---|
| `req_id` | 对应下行请求 |
| `ok` | 是否成功（`true` / `false`） |
| `msg` | 人可读结果或拒绝原因 |
| `dev` | 固定 `car01` |
| `ts` | 小车侧时间 |
| `seq` | 小车上行序号 |
| `duplicate` | 幂等命中时可能出现，表示未重复执行 |

### 4.3 `robot/car01/telemetry`（小车遥测，约 1 Hz）

```json
{
  "dev": "car01",
  "ts": 1793356005.0,
  "seq": 28,
  "pose": {"x": 1.23, "y": -0.45, "yaw": 0.78},
  "vel": {"vx": 0.1, "wz": 0.0},
  "battery": {"voltage": 12.1, "pct": 76.0},
  "mode": {"mode": "TELEOP", "holder": "mqtt"},
  "goal": null,
  "map_id": "..."
}
```

无定位/无底盘时，`pose`、`vel`、`battery` 可能为 `null`。

### 4.4 `robot/car01/sensor`（小车侧 ESP32-S3 环境数据，约 1 Hz）

```json
{
  "dev": "esp32s3-car01",
  "ts": 1793356005.0,
  "seq": 12,
  "lux": 123,
  "temperature": 25.6,
  "humidity": 60,
  "mq2_ppm": 830
}
```

| 字段 | 类型 | 说明 |
|---|---|---|
| `dev` | string | 设备标识，对应 `CONFIG_ROBOT_MQTT_DEVICE_ID` |
| `ts` | number | epoch 秒 |
| `seq` | integer | 同一 `dev` 内严格递增（传感器数据每 60 次持久化到 NVS） |
| `lux` | number | 光照强度，单位 lux |
| `temperature` | number | 温度，单位 ℃，保留 1 位小数 |
| `humidity` | number | 相对湿度，单位 % |
| `mq2_ppm` | number | MQ-2 可燃气体浓度估算值，单位 ppm |

### 4.5 `robot/car01/presence`（小车在线状态）

Payload 是纯文本字符串，不是 JSON；retained 消息，由小车桥发布，掉线时 Broker 发送遗嘱 `offline`：

```text
online
offline
```

### 4.6 `greenhouse/<board_id>/sensor`（大棚 ESP32 环境数据，约 1 Hz）

例如 `board_id = gh01`，主题为 `greenhouse/gh01/sensor`：

```json
{
  "dev": "greenhouse-gh01",
  "ts": 1793356005.0,
  "seq": 8,
  "soil_temperature": 21.5,
  "soil_humidity": 45.0,
  "soil_ph": 6.8,
  "air_temperature": 25.6,
  "air_humidity": 60.0,
  "lux": 12500
}
```

| 字段 | 类型 | 说明 |
|---|---|---|
| `dev` | string | 大棚采集板设备标识，例如 `greenhouse-gh01` |
| `ts` | number | epoch 秒 |
| `seq` | integer | 同一 `dev` 内严格递增 |
| `soil_temperature` | number | 土壤温度，单位 ℃ |
| `soil_humidity` | number | 土壤湿度，单位 % |
| `soil_ph` | number | 土壤 pH 值 |
| `air_temperature` | number | 空气温度，单位 ℃ |
| `air_humidity` | number | 空气湿度，单位 % |
| `lux` | number | 光照强度，单位 lux |

---

## 5. 约束与注意事项

- 所有业务消息 Topic 下的 payload 均为 UTF-8 JSON（`presence` 除外）。
- 每个客户端的 `dev` 和 MQTT Client ID 必须唯一；同一 `dev` 的 `seq` 严格递增，命令 `req_id` 每条唯一。
- `robot/car01/telemetry` 是小车遥测，`robot/car01/sensor` 是 ESP32-S3 环境数据，两者不要混用。
- `robot/car01/task` 是大屏/ESP32-S3 控制小车的统一下行主题；大屏使用独立 `dev`（如 `dashboard-01`）。
- 大棚数据与小车数据使用不同主题前缀：`robot/car01/` 与 `greenhouse/<board_id>/`。
- 密码只保存在本地配置/NVS，不要提交到 git。
- 当前已实现部分：小车侧 ESP32-S3 的 `robot/car01/sensor` 定时上传、`robot/car01/task` 控制命令、`result`/`presence` 订阅；大棚采集板上报协议已定义，但大棚 ESP32 固件侧尚未接入本仓库。
