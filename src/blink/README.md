| Supported Targets | ESP32 | ESP32-C2 | ESP32-C3 | ESP32-C5 | ESP32-C6 | ESP32-C61 | ESP32-H2 | ESP32-H21 | ESP32-P4 | ESP32-S2 | ESP32-S3 | ESP32-S31 |
| ----------------- | ----- | -------- | -------- | -------- | -------- | --------- | -------- | --------- | -------- | -------- | -------- | --------- |

# Blink Example

(See the README.md file in the upper level 'examples' directory for more information about examples.)

This example demonstrates how to blink a LED by using the GPIO driver or using the [led_strip](https://components.espressif.com/component/espressif/led_strip) library if the LED is addressable e.g. [WS2812](https://cdn-shop.adafruit.com/datasheets/WS2812B.pdf). The `led_strip` library is installed via [component manager](main/idf_component.yml).

## How to Use Example

Before project configuration and build, be sure to set the correct chip target using `idf.py set-target <chip_name>`.

### Hardware Required

* A development board with normal LED or addressable LED on-board (e.g., ESP32-S3-DevKitC, ESP32-C6-DevKitC etc.)
* A USB cable for Power supply and programming

See [Development Boards](https://www.espressif.com/en/products/devkits) for more information about it.

### Configure the Project

Open the project configuration menu (`idf.py menuconfig`).

In the `Example Configuration` menu:

* Select the LED type in the `Blink LED type` option.
  * Use `GPIO` for regular LED
  * Use `LED strip` for addressable LED
* If the LED type is `LED strip`, select the backend peripheral
  * `RMT` is only available for ESP targets with RMT peripheral supported
  * `SPI` is available for all ESP targets
* Set the GPIO number used for the signal in the `Blink GPIO number` option.
* Set the blinking period in the `Blink period in ms` option.

### Build and Flash

Run `idf.py -p PORT flash monitor` to build, flash and monitor the project.

(To exit the serial monitor, type ``Ctrl-]``.)

See the [Getting Started Guide](https://docs.espressif.com/projects/esp-idf/en/latest/get-started/index.html) for full steps to configure and use ESP-IDF to build projects.

## Example Output

As you run the example, you will see the LED blinking, according to the previously defined period. For the addressable LED, you can also change the LED color by setting the `led_strip_set_pixel(led_strip, 0, 16, 16, 16);` (LED Strip, Pixel Number, Red, Green, Blue) with values from 0 to 255 in the [source file](main/blink_example_main.c).

```text
I (315) example: Example configured to blink addressable LED!
I (325) example: Turning the LED OFF!
I (1325) example: Turning the LED ON!
I (2325) example: Turning the LED OFF!
I (3325) example: Turning the LED ON!
I (4325) example: Turning the LED OFF!
I (5325) example: Turning the LED ON!
I (6325) example: Turning the LED OFF!
I (7325) example: Turning the LED ON!
I (8325) example: Turning the LED OFF!
```

Note: The color order could be different according to the LED model.

The pixel number indicates the pixel position in the LED strip. For a single LED, use 0.

## Troubleshooting

* If the LED isn't blinking, check the GPIO or the LED type selection in the `Example Configuration` menu.

For any technical queries, please open an [issue](https://github.com/espressif/esp-idf/issues) on GitHub. We will get back to you soon.


# ESP32 学习指南（个人定制版）
 
> 基于我的实际环境编写：
> - **开发板**：38Pin NodeMCU-32S 风格开发板（ESP-WROOM-32 模组，USB-C 口，EN/BOOT 按键）
> - **开发环境**：Windows + VSCode + ESP-IDF 扩展（v6.1.1，位于 `D:\soft\ESPIDE\.espressif\`）
> - **当前进度**：已跑通 Blink 示例（GPIO5 / 丝印 D5，1Hz 闪烁）
> - **工作区**：`D:\code\MY_EMBcode\firstESP32\src\blink`
 
---
 
## 一、先搞清楚三个东西的关系
 
| 概念 | 是什么 | 类比 |
|------|--------|------|
| **ESP32 芯片** | 乐鑫的双核 240MHz MCU，带 WiFi + 蓝牙 | 大脑 |
| **ESP-WROOM-32 模组** | 芯片 + Flash + 天线封成一块小板 | 大脑+硬盘 |
| **开发板** | 模组 + 供电 + USB 转串口 + 按键 + 排针 | 整台电脑 |
 
- 写代码烧录的是 **芯片**，通过板上的 USB 转串口芯片（CH340/CP2102）下载。
- **EN 键** = 复位（Restart），**BOOT 键** = 进下载模式（按住 BOOT 再按 EN 再松开，手动烧录用；一般 `idf.py flash` 会自动处理）。
 
## 二、两种开发路线，我选 ESP-IDF
 
| | Arduino | **ESP-IDF（我在用）** |
|---|---------|----------------------|
| 上手难度 | 简单 | 中等，但更专业 |
| 语言 | C++ 封装 | C，直接操作乐鑫官方 API |
| 适合 | 快速原型、爱好者 | 深入理解、产品级开发、找工作 |
| FreeRTOS | 被隐藏 | 原生暴露，必学 |
 
> 已经装好了 ESP-IDF v6.1.1 就不用犹豫，官方文档、示例都是第一手资料。Arduino 以后想玩随时可以叠加。
 
## 三、学习路线（按顺序练，每个阶段都有实战）
 
### 阶段 0：环境与工作流 ✅（已完成大半）
- [x] 安装 ESP-IDF + VSCode 扩展
- [x] 编译 Blink（`idf.py build`）
- [ ] 烧录 + 串口监视（`idf.py -p COMx flash monitor`）
- [ ] 学会用 `idf.py menuconfig` 改配置（比如把 LED 引脚从 5 改成 2）
- [ ] 理解工程结构：
 
```
blink/
├── CMakeLists.txt          # 工程级构建脚本
├── sdkconfig               # 当前生效的全部配置（自动生成，别手改）
├── sdkconfig.defaults      # 默认配置（可以手写）
├── main/                   # ★ 我的代码写在这里
│   ├── CMakeLists.txt      # 注册源文件
│   ├── Kconfig.projbuild   # menuconfig 里那些选项的定义
│   └── blink_example_main.c
└── managed_components/     # 组件管理器自动下载的第三方库
```
 
### 阶段 1：基础外设（1~2 周）
目标：离开示例代码，自己从零写。每个都新建一个工程文件夹练。
 
1. **GPIO 输出** —— 不用 blink 示例，自己 `gpio_config()` 点灯
2. **GPIO 输入 + 按键** —— 读 BOOT 键（GPIO0），按下点亮 LED（注意上拉/下拉、消抖）
3. **日志系统** —— `ESP_LOGI / ESP_LOGW / ESP_LOGE`，学会看启动信息和错误栈
4. **定时器** —— 用软件定时器或硬件定时器代替 `vTaskDelay` 闪烁
5. **PWM（LEDC）** —— 呼吸灯，理解频率与占空比
6. **ADC** —— 读电位器（用 VP=GPIO36 或 VN=GPIO39，这两个是纯输入脚，最适合）
7. **UART** —— 和电脑双向通信，自己做个命令行（输 on/off 控制 LED）
8. **I2C / SPI** —— 接一个传感器（OLED 屏 SSD1306 是最好的 I2C 入门件）
 
> 实战检验标准：**不用看示例，能凭官方 API 文档写出来**。写的时候开着 https://docs.espressif.com/projects/esp-idf/zh_CN/latest/ 查 API。
 
### 阶段 2：FreeRTOS（1~2 周）★ ESP-IDF 的核心
ESP-IDF 里 `app_main` 本身就是一个任务，必须理解 RTOS。
 
1. **任务**：`xTaskCreate`，理解优先级、栈大小
2. **延时**：`vTaskDelay` vs `vTaskDelayUntil`（周期性任务该用后者）
3. **队列**：`xQueueSend / xQueueReceive`，任务间传数据（比如按键任务 → LED 任务）
4. **信号量/互斥锁**：保护共享资源（比如 I2C 总线）
5. **事件组**：等待多个条件同时成立
 
实战：多任务小程序 —— 任务A读ADC、任务B算平均值、任务C在OLED上显示，用队列串联。
 
### 阶段 3：联网（2~3 周）★ ESP32 的灵魂
1. **WiFi STA 模式** —— 连上家里路由器，拿到 IP（用 `esp_wifi` API 或 `esp_netif`）
2. **WiFi 事件系统** —— 断线重连、事件回调
3. **HTTP Client** —— 请求一个天气 API，解析 JSON（`cJSON`，IDF 自带）
4. **mDNS / 局域网发现**
5. **简单 TCP/UDP socket** —— 手机发 UDP 包控制 LED
6. **（选学）蓝牙 BLE** —— 手机蓝牙控制 LED（难度较大，可放后面）
7. **（选学）SmartConfig / BLE 配网** —— 没有串口时给设备配网
 
实战：**联网桌面天气站**（WiFi + HTTP + cJSON + OLED），这是检验前三个阶段的综合项目。
 
### 阶段 4：进阶话题（按需选学）
- NVS（掉电保存配置，如 WiFi 密码）
- OTA 升级（远程更新固件）
- SPIFFS / LittleFS（文件系统，存网页、字体）
- 低功耗（deep sleep，做电池供电设备必学）
- ESP-NOW（ESP32 之间的私有协议，做遥控很好用）
- MQTT（接 HomeAssistant / 物联网平台）
 
### 阶段 5：综合项目（选一个认真做完）
- 桌面天气站 / 时钟（NTP 对时）
- HomeAssistant 传感器节点（MQTT）
- BLE 遥控小车
- 电池供电的门口感应提醒器（deep sleep + 微信推送）
 
## 四、我的板子引脚速查（38Pin NodeMCU-32S）
 
```
（上排）VIN  GND  D13  D12  D14  D27  D26  D25  D33  D32  D35  D34  VN   VP   EN
（下排）3V3  GND  D15  D2   D4   D16  D17  D5   D18  D19  D21  RX0  TX0  D22  D23
```
 
| 引脚 | 特殊用途 / 坑 |
|------|---------------|
| **D0 (GPIO0)** | BOOT 键；烧录时必须为高，别做输出用 |
| **D2 (GPIO2)** | 板载 LED 常接在此；也是启动 Strap 脚 |
| **D5 (GPIO5)** | 启动时必须为高（Strap 脚），我 blink 用的就是它 |
| **D12 (GPIO12)** | 启动 Strap 脚（MTDI），外接下拉可能导致 Flash 电压错误启动失败，慎用 |
| **D15 (GPIO15)** | 启动 Strap 脚，慎用 |
| **RX0/TX0 (GPIO3/1)** | 下载串口，占用后无法正常烧录/看日志 |
| **VP/VN (GPIO36/39)** | 仅输入，无内部上拉，最适合 ADC |
| **D34/D35 (GPIO34/35)** | 仅输入，无内部上拉/下拉 |
| **D6~D11** | 不存在！这板子没有 GPIO6~11（接内部 Flash） |
 
> **Strap 脚**：芯片上电瞬间会采样这些脚的电平决定启动模式，外接的电路如果把它们拉错电平，板子就"变砖"（其实按住 BOOT 还能救）。做产品时重点规避。
 
## 五、常用命令速查（VSCode 里都有对应按钮，但命令行更本质）
 
```bash
# 进入 ESP-IDF 环境后（VSCode 的 "ESP-IDF Terminal" 已自动进入）：
idf.py set-target esp32        # 设置目标芯片（第一次必做）
idf.py menuconfig              # 图形化配置
idf.py build                   # 编译
idf.py -p COM5 flash           # 烧录（COM 号看设备管理器）
idf.py -p COM5 flash monitor   # 烧录+监视，Ctrl+] 退出
idf.py -p COM5 monitor         # 只看串口
idf.py fullclean               # 彻底清缓存重编（玄学问题救命命令）
```
 
VSCode 快捷键（ESP-IDF 扩展）：底部状态栏的 🔥(烧录) / 🖥(监视) / 🔧(build) / ⚙(menuconfig)。
 
## 六、排错心法
 
1. **烧不进去** → 设备管理器看 COM 口和驱动（CH340 装驱动）；手动按住 BOOT → EN → 松 EN → 松 BOOT 进下载模式
2. **反复重启** → 看串口日志，一般是看门狗复位 / 栈溢出 / 空指针，日志里会写原因
3. **编译玄学错误** → `idf.py fullclean` 再来
4. **改了代码没生效** → 确认烧录成功了没，别只 build 不 flash
5. **日志全是乱码** → 波特率不对，monitor 默认 115200
 
## 七、学习资源
 
| 资源 | 用途 |
|------|------|
| [ESP-IDF 编程指南（中文）](https://docs.espressif.com/projects/esp-idf/zh_CN/latest/) | ★ API 权威文档，遇到任何外设先查这里 |
| [ESP-IDF 官方示例](https://github.com/espressif/esp-idf/tree/master/examples) | 每个外设都有，学习期多抄多改 |
| 《ESP32 嵌入式之旅》B站搜 ESP-IDF 教程 | 视频入门 |
| 乐鑫官方公众号 / B站 | 官方教程和直播 |
| FreeRTOS 官方文档 | 阶段 2 配合看 |
 
## 八、学习原则
 
1. **每个知识点都亲手写一遍**，不复制粘贴示例代码
2. **先看官方文档再看博客**（网上很多教程基于旧版 IDF v4/v5，API 已经变了）
3. **每天 git 提交**，每个练习一个文件夹，代码就是笔记
4. 遇到问题：读串口日志 → 查文档 → 搜 GitHub issue → 再问 AI
 
---
 
*最后更新：2026-11-21 · 进度：阶段 0（Blink 已编译，待烧录验证）*
 
