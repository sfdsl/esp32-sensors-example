# 智能康复设备固件（ESP32-S3）

本项目基于 [esp-idf-mpr121](https://github.com/nopnop2002/esp-idf-mpr121) 扩展，实现一台触摸交互式康复设备：
猴王宝座拍打检测、叶片触摸播放音乐、OLED 状态显示、MQTT 事件上报，以及免电脑的 WiFi 手机配网。

## 功能概览

| 模块 | 说明 |
|------|------|
| MPR121 触摸 | 12 通道电容触摸检测 |
| ├ ch 0 / 1 | 叶片触摸，随机播放 0001~0003 / 0004~0006 |
| ├ ch 2 | 停止播放（暂停） |
| ├ ch 3 / 4 | 固定播放 0010 / 0011 |
| ├ ch 5 | 随机播放 0012~0015 |
| └ ch 9~11 | 猴王宝座拍打检测，3 秒内累计 2 次触发 `Pat` 上报 |
| OLED | 状态栏 / 触摸提示 / 王座拍打 / 配网模式 / 错误提示 |
| MP3 | UART 控制 MP3-TF-16P，播放 TF 卡内曲目，音量固定 30（最大） |
| MQTT | 触摸与拍打事件上报公网 Broker |
| WiFi | 手机网页配网，60 秒连不上自动进入配网模式 |

## 硬件接线

| 功能 | ESP32-S3 引脚 |
|------|--------------|
| MPR121 SCL | GPIO13 |
| MPR121 SDA | GPIO14 |
| MPR121 IRQ | GPIO8 |
| OLED SCL | GPIO42 |
| OLED SDA | GPIO41 |
| MP3 TX | GPIO12 |
| MP3 RX | GPIO11 |

I2C 地址：MPR121 = `0x5A`，OLED = `0x3C`。

## WiFi 配网

设备**不需要电脑、不需要安装 APP**，更换场地时用手机即可重新配置网络。凭据保存在 NVS 中，掉电不丢失。

### 自动进入配网的条件

1. 首次上电（NVS 中没有保存过 WiFi）
2. 上电后 **60 秒**内未能连上已保存的 WiFi（更换场地时必然发生）

### 配网步骤

1. 观察 OLED，出现以下界面即表示已进入配网模式：

   ```
   > CONFIG MODE
   AP:ESP32-Config-3A2B
   IP:192.168.4.1
   Open by phone
   ```

2. 手机打开 WiFi 设置，连接热点 **`ESP32-Config-XXXX`**
   （`XXXX` 为设备 MAC 地址后两字节，多台设备不会重名；热点**无密码**）

3. 手机浏览器访问 **`http://192.168.4.1`**

4. 在页面中选择搜索到的 WiFi 并输入密码
   （目标网络为隐藏 SSID 时，使用页面下方的手动输入框）

5. 点击 **Save & Connect**，页面提示保存成功后，设备自动重启并连接

### 配网模式下的行为

- 触摸与音乐功能**暂停响应**（设备此时处于配置状态）
- MQTT 不启动
- OLED 固定显示配网提示，不会被触摸事件覆盖

### 注意事项

- MQTT 服务器为**公网地址**，更换场地无需修改
- 酒店、会场等需要"网页认证"的 WiFi **无法使用**，此时请用手机开热点给设备连接

## 分区表

Flash 为 **16MB**，使用自定义分区表 `partitions.csv`：

| 分区 | 偏移 | 大小 | 用途 |
|------|------|------|------|
| nvs | `0x9000` | 24KB | WiFi 凭据等 |
| phy_init | `0xF000` | 4KB | RF 校准数据 |
| factory | `0x10000` | **4MB** | 应用程序 |

## 编译与烧录

```shell
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

__注意__   
修改分区表后首次烧录，请使用完整的 `idf.py flash`（会一并写入 bootloader 与分区表），不要只烧 app。   
若希望从"未配网"状态开始测试配网功能，可先执行 `idf.py -p /dev/ttyUSB0 erase-flash`。   

---

# esp-idf-mpr121
MPR121 Capacitive Touch Driver for esp-idf.

I ported from [here](https://github.com/BareConductive/mpr121).   

# Software requirements
ESP-IDF V5.0 or later.   
ESP-IDF V4.4 release branch reached EOL in July 2024.   
ESP-IDF V5.1 is required when using ESP32-C6.   

__Note for ESP-IDF V5.2.__   
A new i2c driver is now available in ESP-IDF V5.2.   
Under ESP-IDF V5.2 or later, this project uses a new i2c driver.   

# Hardware requirements   
MPR121 Capacitive Touch switch.   
![mpr121-1](https://user-images.githubusercontent.com/6020549/147515909-cd50a16a-5c60-4bd0-bc32-c288f5d8ee88.JPG)

# Installation
```Shell
git clone https://github.com/nopnop2002/esp-idf-mpr121
cd esp-idf-mpr121
idf.py set-target {esp32/esp32s2/esp32s3/esp32c2/esp32c3/esp32c6}
idf.py menuconfig
idf.py flash
```

# Configuration   
![Image](https://github.com/user-attachments/assets/66e7e417-3a55-49aa-ab57-8e9ff0f848a3)
![Image](https://github.com/user-attachments/assets/0629e4ae-c980-4dc8-b18a-07b98681a1a3)

# I2C Clock speed   
According to the MPR121 datasheet, the maximum i2c clock frequency is 400KHz.   
The i2c clock frequency used by this project is 400KHz.   

# I2C Port selection   
XTENSA's ESP32 has two i2c port: I2C_NUM_0/1.   
You can use these two ports freely.   
If you use this module at the same time as another I2C device using I2C port 0, you must change it to I2C port 1.   
![Image](https://github.com/user-attachments/assets/797d89e9-3d6f-45b5-b5a1-791ce00a8340)

# Force legacy i2c driver
XTENSA's ESP32 has two i2c port: I2C_NUM_0/1.   
I2C_NUM_0/1 are initialized independently, but legacy i2c drivers and new i2c drivers cannot be mixed.   
If I2C_NUM_0 is initialized with the legacy i2c driver, I2C_NUM_1 must also be initialized with the legacy i2c driver.   
If you use the MPR121 at the same time as other I2C devices that use legacy I2C drivers, the MPR121 must also be initialized with the legacy I2C driver.   
Enabling this will use the legacy i2c driver even after ESP-IDF V5.2.   
![Image](https://github.com/user-attachments/assets/d40cdd42-3a03-4ea8-a0ea-ebdfe2cdb8e2)

# Wiring

|MPR121||ESP32|ESP32-S2/S3|ESP32-C2/C3/C6|
|:-:|:-:|:-:|:-:|:-:|
|SCL|--|GPIO19|GPIO12|GPIO6|
|SDA|--|GPIO18|GPIO11|GPIO5|
|IRQ|--|GPIO15|GPIO18|GPIO4|
|GND|--|GND|GND|GND|
|VCC|--|3.3V|3.3V|3.3V|

__Note__   
It is recommended to add external pull-up resistors for SDA/SCL pins to make the communication more stable, though the driver will enable internal pull-up resistors.   

__You can change it to any pin using menuconfig.__   

# Screen Shot   
![mpr121-2](https://user-images.githubusercontent.com/6020549/147515969-54901561-66f5-4077-b6f8-7dbd7fe49f2c.jpg)

Supports multiple simultaneous touches.   
```
I (55786) MAIN: electrode 0 was just touched
I (55786) MAIN: electrode 1 was just touched
I (55786) MAIN: electrode 2 was just touched
I (55786) MAIN: electrode 3 was just touched
I (58446) MAIN: electrode 0 was just released
I (58446) MAIN: electrode 1 was just released
I (58446) MAIN: electrode 2 was just released
I (58446) MAIN: electrode 3 was just released
```

# How to use this component in your project   
Create idf_component.yml in the same directory as main.c.   
```
YourProject --+-- CMakeLists.txt
              +-- main --+-- main.c
                         +-- CMakeLists.txt
                         +-- idf_component.yml
```

Contents of idf_component.yml.
```
dependencies:
  nopnop2002/mpr121:
    path: components/mpr121
    git: https://github.com/nopnop2002/esp-idf-mpr121.git
```

When you build a projects esp-idf will automaticly fetch repository to managed_components dir and link with your code.   
```
YourProject --+-- CMakeLists.txt
              +-- main --+-- main.c
              |          +-- CMakeLists.txt
              |          +-- idf_component.yml
              +-- managed_components ----- nopnop2002__mpr121
```

# Reference   
https://github.com/nopnop2002/esp-idf-ttp229
