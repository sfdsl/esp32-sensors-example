# ESP-IDF 多版本开发环境使用指南

## 已安装的 ESP-IDF 版本

| 版本    | 路径                                                | Python 环境                              |
| ------- | --------------------------------------------------- | ---------------------------------------- |
| v5.4.0  | `/home/vi3/esp32/esp-idf`                           | `idf5.4_py3.10_env`                      |
| v5.5.4  | `/home/vi3/.espressif/v5.5.4/esp-idf`               | `idf5.5_py3.10_env`                      |
| v6.0.1  | `/home/vi3/.espressif/v6.0.1/esp-idf`               | `idf6.0_py3.10_env`                      |

---

## 1. 切换 ESP-IDF 版本

**⚠️ 重要：打开新终端后，先清除 VSCode 残留的旧环境变量，再加载目标版本。**

### 切换到 v5.4.0

```bash
unset IDF_PATH IDF_PYTHON_ENV_PATH
source /home/vi3/esp32/esp-idf/export.sh
idf.py --version   # 验证：ESP-IDF v5.4
```

### 切换到 v5.5.4

```bash
unset IDF_PATH IDF_PYTHON_ENV_PATH
source /home/vi3/.espressif/v5.5.4/esp-idf/export.sh
idf.py --version   # 验证：ESP-IDF v5.5.4
```

### 切换到 v6.0.1

```bash
unset IDF_PATH IDF_PYTHON_ENV_PATH
source /home/vi3/.espressif/v6.0.1/esp-idf/export.sh
idf.py --version   # 验证：ESP-IDF v6.0.1
```

---

## 2. 编译 & 烧录 & 监视

以下命令在**项目根目录**（如 `/home/vi3/AICode/XingYuESP32S3ProjectV2.2.6/xiaozhi-esp32-main`）下执行。

### 设置目标芯片（仅首次）

```bash
idf.py set-target esp32s3
```

### 编译项目

```bash
idf.py build
```

### 烧录到设备

```bash
idf.py -p /dev/ttyUSB0 flash
```

> 根据实际串口修改 `/dev/ttyUSB0`，可用 `ls /dev/ttyUSB*` 查看。

### 打开串口监视器

```bash
idf.py -p /dev/ttyUSB0 monitor
```

> 退出监视器：按 `Ctrl + ]`

### 一键编译+烧录+监视

```bash
idf.py -p /dev/ttyUSB0 build flash monitor
```

### 仅擦除 Flash

```bash
idf.py -p /dev/ttyUSB0 erase-flash
```

---

## 3. 常用命令速查

| 操作                     | 命令                                                              |
| ------------------------ | ----------------------------------------------------------------- |
| 查看版本                 | `idf.py --version`                                                |
| 查看当前 IDF_PATH        | `echo $IDF_PATH`                                                  |
| 设置芯片型号             | `idf.py set-target esp32s3`                                       |
| 编译                     | `idf.py build`                                                    |
| 烧录                     | `idf.py -p /dev/ttyUSB0 flash`                                    |
| 监视                     | `idf.py -p /dev/ttyUSB0 monitor`                                  |
| 编译+烧录+监视           | `idf.py -p /dev/ttyUSB0 build flash monitor`                      |
| 擦除 Flash               | `idf.py -p /dev/ttyUSB0 erase-flash`                              |
| 清理编译产物             | `idf.py fullclean`                                                |
| 查看项目配置             | `idf.py menuconfig`                                               |
| 查看项目大小             | `idf.py size-components`                                          |
| 查看设备信息             | `esptool.py -p /dev/ttyUSB0 chip_id`                              |
| 卸载旧工具链（释放磁盘） | `python /home/vi3/espressif/v6.0.1/esp-idf/tools/idf_tools.py uninstall` |

使用命令ls /dev/ttyA* 查询可用串口
使用ESP32S3开发板的USB端口烧录
idf.py -p /dev/ttyACM0 flash

idf.py -p /dev/ttyACM0 monitor
---

## 4. 环境验证

执行以下命令确认环境正确：

```bash
echo "IDF_PATH = $IDF_PATH"
echo "IDF_PYTHON_ENV_PATH = $IDF_PYTHON_ENV_PATH"
idf.py --version
```

正常输出示例（v6.0.1）：

```
IDF_PATH = /home/vi3/.espressif/v6.0.1/esp-idf
IDF_PYTHON_ENV_PATH = /home/vi3/.espressif/python_env/idf6.0_py3.10_env
ESP-IDF v6.0.1
```

---

## 5. 常见问题

### Q: 执行 `idf.py` 提示 `command not found`

当前 shell 未加载 ESP-IDF 环境。先 source 对应版本的 `export.sh`。

### Q: 切换版本后仍显示旧版本

VSCode 终端可能缓存了旧环境变量。解决方法：

1. 先执行 `unset IDF_PATH IDF_PYTHON_ENV_PATH`
2. 再 source 目标版本
3. 或在 VSCode 中 `Ctrl+Shift+P` → `Terminal: Clear Environment Variable Collection` → 关闭并重开终端

### Q: 烧录失败，找不到串口

```bash
# 查看可用串口
ls /dev/ttyUSB* /dev/ttyACM*

# 检查串口权限
sudo usermod -a -G dialout $USER
# 重新登录生效
```

### Q: `riscv32-esp-elf-gcc` 找不到

工具链未安装完整，重新运行目标版本的 `install.sh`：

```bash
unset IDF_PATH IDF_PYTHON_ENV_PATH
cd /home/vi3/.espressif/v6.0.1/esp-idf && ./install.sh
```
