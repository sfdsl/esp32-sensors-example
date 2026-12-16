# ESP32-S3 测试工程总览

本目录用于存放 ESP32-S3 相关测试与示例工程，内容覆盖 FreeRTOS 基础、GPIO/ADC/PWM/UART/I2C、传感器采集、MQTT 上云、RS485/Modbus、雷达解析、OLED/串口屏显示、RGB 灯以及综合项目。

多数工程基于 ESP-IDF 组织，包含顶层 `CMakeLists.txt`、`main/CMakeLists.txt` 和 `sdkconfig`；`build/`、`managed_components/` 等为编译或依赖生成目录，不是主要源码。

## 快速分类

| 类别 | 工程目录 |
| --- | --- |
| FreeRTOS / GPIO 基础 | `test_task/`、`test_ev/`、`test_queue/`、`test_sem/`、`test_gpio_interrupt/` |
| 外设驱动实验 | `test_adc/`、`test_bh1750/`、`test_ledc/`、`test_pwm/`、`test_ws2812/`、`test_oled/`、`test_uart_tft/` |
| UART / 雷达解析 | `test_uart/`、`test_uart_LD2451/`、`test_uart_LD2415/` |
| RS485 / Modbus 采集 | `test_rs485_sensor/`、`test_rs485_sensor_newland/`、`test_rs485_wendu/` |
| MQTT / 物联网 | `test_mqtt/`、`test_mqtt_radar/`、`test_sensor_mqtt/` |
| 综合项目 | `test_esp-idf-mpr121/` |
| 空目录 | `test_uart_LD2415/` |

## 工程说明

| 目录 | 工程简介 | 主要功能 / 外设 / 协议 | 关键源码 |
| --- | --- | --- | --- |
| `test_adc/` | ADC 连续采样测速与电池电压检测 | ADC DMA、校准、FreeRTOS 任务通知、去极值滤波 | `main/adc.c`、`main/main.c` |
| `test_bh1750/` | I2C 读取 BH1750 光照强度 | I2C（GPIO13/14，地址 `0x23`）、连续高分辨率模式 | `main/myBH1750.c` |
| `test_esp-idf-mpr121/` | 触摸交互式康复设备综合项目 | MPR121 触摸、OLED、MP3 模块、MQTT、SoftAP 网页配网、NVS、FreeRTOS 同步 | `main/main.c`、`main/mp3.c`、`main/oled_display.c`、`main/wifi_provision.c`、`main/mqtt/mqtt_task.cc`；详见工程内 `README.md` |
| `test_ev/` | FreeRTOS 任务通知收发示例 | `xTaskNotify` / `xTaskNotifyWait` | `main/test_ev.c` |
| `test_gpio_interrupt/` | GPIO 中断与队列事件传递示例，附带 GPIO21 测速 | GPIO 中断、ISR 队列、边沿触发 | `main/gpio_example_main.c`、`main/measureSpeed.c` |
| `test_ledc/` | GPIO 闪烁与 LEDC PWM 呼吸灯实验 | LEDC 13 位 PWM、渐变回调、事件组；呼吸灯逻辑默认注释 | `ledc/main/main.c`；实际工程在 `test_ledc/ledc/` |
| `test_mqtt/` | WiFi STA 连接后周期发布 MQTT 计数消息 | MQTT、WiFi 事件组、NVS；Broker 为 `101.35.119.239:1883`，主题 `/test/sensor`、`/test/control` | `main/main.c`、`main/simple_wifi_sta.c` |
| `test_mqtt_radar/` | 雷达 UART 数据接收并通过 MQTT 上报 | UART2、MQTT、WiFi STA、C++ 任务模块 | `main/main.c`、`main/sensor/uart2.cc`、`main/mqtt/mqtt_task.cc` |
| `test_oled/` | OLED 静态文字显示（直流电机保护提示） | I2C OLED、自定义 `components/OLED` 组件、C++ `app_main`；`doc/` 另有新驱动版 BH1750 示例 | `main/test_task.cc`、`components/OLED/oled.c`、`doc/bh1750.cc` |
| `test_pwm/` | 按键切换 LED 亮度 | GPIO39 按键、LEDC 13 位 500Hz、GPIO10 PWM 输出 | `test_task/main/test_task.c`、`test_task/main/pwmlight.c`；实际工程在 `test_pwm/test_task/` |
| `test_queue/` | FreeRTOS 队列在任务间传递数据 | `xQueueCreate` / `xQueueSend` / `xQueueReceive`、双核任务 | `main/test_queue.c` |
| `test_rs485_sensor/` | RS485/Modbus-RTU 多合一传感器轮询，并通过模拟开关切换 UART 外设 | UART2 9600、GPIO8/13/14 MUX、温湿度/风速/PM2.5/光照、雷达、TFT 屏 | `main/uart.c`、`main/uart_rs485_sensor.c` |
| `test_rs485_sensor_newland/` | 新大陆系列 RS485 传感器采集 | Modbus-RTU 功能码 `0x03`/`0x04`、UART2、MUX、温湿度/PM2.5/光照/噪声 | `main/uart_rs485_sensor.c`、`main/uart.c` |
| `test_rs485_wendu/` | RS485 温湿度光照传感器与八合一土壤传感器采集 | Modbus-RTU、UART2、土壤含水率/EC/PH/NPK；工程内 `readme.md` 说明协议 | `main/uart_rs485_sensor.c`、`readme.md` |
| `test_sem/` | 使用互斥信号量保护 DHT11 读取的双任务示例 | 互斥量、DHT11（GPIO40）、温湿度采集 | `main/test_sem.c`、`main/dht11.c` |
| `test_sensor_mqtt/` | 完整智慧照明节点：多传感器采集 + MQTT 上云 + 远程调光 | BH1750、DHT11、GP2Y、MQ2/电池 ADC、LD2410/LD2451 雷达、LEDC、MQTT、SNTP、cJSON、WiFi STA | `main/main.c`、`main/sensor/sensor_task.c`、`main/mqtt/mqtt_task.c`、`main/actuator/actuator_task.c` |
| `test_task/` | 最简 FreeRTOS 单任务示例 | `xTaskCreatePinnedToCore`、周期日志 | `main/test_task.c` |
| `test_uart/` | UART 指令控制 PWM 灯光 | UART2 115200（TX17/RX18）、`ON`/`OFF`/`Range` 指令解析、LEDC 调光 | `uart/main/uart.c`、`uart/main/pwm/pwmlight.c`；实际工程在 `test_uart/uart/` |
| `test_uart_LD2415/` | 预留目录，当前未发现源码和工程配置 | 暂无 | 暂无 |
| `test_uart_LD2451/` | LD2451 雷达串口帧解析并提取目标速度 | UART2 115200（TX17/RX18）、帧头 `F4 F3 F2 F1`、目标数量/速度解析 | `uart/main/uart.c`；实际工程在 `test_uart_LD2451/uart/` |
| `test_uart_tft/` | 串口 TFT 屏通信：接收 SOS 帧并向屏幕写传感器数据 | UART1 115200（TX19/RX20）、`5A A5` 协议帧、灯光/温湿度/PM2.5/电量/风速/雷达显示 | `main/uart1.c`、`main/pwm/pwmlight.c` |
| `test_ws2812/` | WS2812 RGB 灯、DHT11、BH1750 三任务综合实验 | RMT 自定义编码驱动 WS2812（GPIO48，GRB）、HSV→RGB、DHT11（GPIO4）、I2C BH1750 | `main/main.c`、`main/led_ws2812.c` |

## 编译与烧录

进入对应工程目录后执行：

```bash
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
idf.py -p <串口设备> flash monitor
```

以下工程需要进入其内部的实际工程目录再编译：

```bash
cd test_ledc/ledc
cd test_pwm/test_task
cd test_uart/uart
cd test_uart_LD2451/uart
```

## 注意事项

- MQTT 相关工程中的 Broker 地址、主题和账号信息可能直接写在源码中，运行前请按实际服务器修改。
- 各工程引脚定义不同，接线前请以源码中的 GPIO 宏定义为准。
- 部分工程使用旧版 ESP-IDF 外设驱动，另一部分使用新版驱动（如 `i2c_master`）；升级 IDF 版本时可能需要适配 API。
- `test_uart_LD2415/` 目前为空目录，可后续用于 LD2415 相关实验。
