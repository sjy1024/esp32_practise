# ESP32 快速迁移学习方案（STM32 → ESP32）

> 我的背景：**有 STM32 基础**（GPIO/UART/I2C/SPI/ADC/PWM/中断/DMA 这些概念都熟），目标是用最短时间迁移到 ESP32。
>
> 环境：
> - **开发板**：38Pin NodeMCU-32S 风格开发板（ESP-WROOM-32 模组，USB-C 口，EN/BOOT 按键，丝印 D+数字）
> - **开发环境**：Windows + VSCode + ESP-IDF 扩展（v6.1.1，位于 `D:\soft\ESPIDE\.espressif\`）
> - **当前进度**：Blink 已编译通过（GPIO5 / 丝印 D5）
> - **工作区**：`D:\code\MY_EMBcode\firstESP32\src\blink`

---

## 一、迁移地图：哪些白送，哪些要真学

| 类别 | 内容 | 迁移成本 |
|------|------|----------|
| ✅ 概念白送 | GPIO、中断、UART/I2C/SPI、ADC、PWM、定时器、DMA、看门狗、低功耗、Bootloader/分区 | **只查 API 对照表**，几天刷完 |
| ⚠️ 同名不同形 | FreeRTOS（STM32 上若用过则只剩 ESP32 特有部分）、工程构建（CMake/Kconfig 取代 Keil/CubeMX）、调试方式（日志取代 SWD 单步） | 1 周 |
| ❌ 全新领域 | **WiFi/蓝牙协议栈**、事件驱动框架（esp_event）、双核、NVS、OTA、组件生态 | **这才是重点**，2 周+ |

> 结论：外设阶段从"学习"降级为"刷 API 迁移练习"；省下的时间全部投给**联网**——这也是你从 STM32 换到 ESP32 的根本原因。

## 二、API 对照表（STM32 HAL ↔ ESP-IDF）★ 核心速查

### 2.1 外设 API

| 功能 | STM32 (HAL) | ESP-IDF (v5.x/v6.x 新驱动) |
|------|-------------|---------------------------|
| GPIO 初始化 | `HAL_GPIO_Init()` / CubeMX | `gpio_config()`（一个结构体配全：掩码/方向/上下拉） |
| 电平读写 | `HAL_GPIO_WritePin/ReadPin()` | `gpio_set_level()` / `gpio_get_level()`（无 GPIOA/B 分组，纯数字） |
| 外部中断 | EXTI + `NVIC_Init` + `HAL_GPIO_EXTI_Callback` | `gpio_install_isr_service()` + `gpio_isr_handler_add()`，回调加 `IRAM_ATTR` |
| 串口发送 | `HAL_UART_Transmit()` | `uart_write_bytes()` |
| 串口接收 | `HAL_UART_Receive_IT()` + IDLE 中断 + DMA 自己组包 | `uart_read_bytes()`（自带超时）；或 UART 事件队列（官方把"空闲+DMA"做成了事件任务，不用自己造轮子） |
| I2C 读寄存器 | `HAL_I2C_Mem_Read()` | `i2c_master_write_read_device()`（总线/设备句柄分离） |
| SPI 收发 | `HAL_SPI_TransmitReceive()` | `spi_device_transmit()`（先 `spi_bus_initialize` + `spi_bus_add_device`） |
| ADC 单次 | `HAL_ADC_Start()` + 轮询转换 | `adc_oneshot_read()`（oneshot 驱动） |
| ADC 连续(DMA) | `HAL_ADC_Start_DMA()` + 双缓冲 | `adc_continuous` 驱动（内建 DMA + 回调） |
| PWM | TIM + `HAL_TIM_PWM_Start()` + `__HAL_TIM_SET_COMPARE()` | **LEDC**：`ledc_set_duty()` + `ledc_update_duty()`（专为 LED；电机用 MCPWM，对应高级定时器） |
| 定时中断 | TIM + `HAL_TIM_PeriodElapsedCallback` | `esp_timer`（μs 级软件定时器）或 `gptimer`（硬件计数/捕获） |
| 毫秒延时 | `HAL_Delay()` | `vTaskDelay(pdMS_TO_TICKS(ms))`；μs 忙等 `esp_rom_delay_us()` |
| 看门狗 | IWDG（全局） | `esp_task_wdt`（**任务级**，要显式 add/喂） |
| 掉电存储 | EEPROM 模拟 / Flash | **NVS** 键值对（`nvs_set/get`），WiFi 密码就存这 |
| 深睡眠 | STOP/STANDBY | `esp_deep_sleep()` + 定时器/GPIO 唤醒 |
| 复位原因 | 读 RCC_CSR | `esp_reset_reason()` |

### 2.2 工具链对照

| STM32 世界 | ESP32 世界 |
|------------|------------|
| Keil / CubeIDE 工程 | CMake + `idf.py`（编译器是 Xtensa 版 GCC，无图形 IDE 依赖） |
| CubeMX 图形化配置 | `idf.py menuconfig`（Kconfig 文本图形界面） |
| `.ioc` 文件 | `sdkconfig`（自动生成，改 defaults 而不是它） |
| HAL/LL 库 | esp_driver 等内建组件 |
| CubeIDE 装中间件 / Keil Pack | 组件管理器 `idf_component.yml`（一条依赖自动下载） |
| ST-Link SWD 单步调试 | **日志为主** + backtrace 自动解析 + Core Dump（JTAG 也支持，但日常用不到） |
| 0x08000000 直接烧 | 分区表 `partitions.csv`（bootloader+app+factory 区，为 OTA 服务） |
| SystemClock_Config 手配 | 不用配，ROM→bootloader→app 自动链 |

## 三、思维转变清单（STM32 习惯 → ESP32 正确姿势）★ 必读

1. **没有裸机 `main()`**：入口是 `app_main()`，它本身就运行在一个 FreeRTOS 任务里。你可以 while(1)，但正确姿势是拆成多个任务。
2. **阻塞不可耻**：`vTaskDelay` 会**让出 CPU** 给别的任务。别再用"volatile 标志位 + 主循环轮询"的裸机套路，任务间用队列/信号量。
3. **ISR 规矩更严**：中断回调必须加 `IRAM_ATTR`（放 RAM，因为 Flash 代码走 cache）；调 FreeRTOS API 要用 `xxxFromISR` 版本；**禁止在 ISR 里 printf/LOG**，用队列通知任务再打。
4. **双核**：ESP32 是双核，`xTaskCreatePinnedToCore()` 指定任务跑哪个核；中断默认在 CPU0。STM32 单核没有的坑：两个任务真·并行访问同一外设要加锁。
5. **代码在 Flash 里经 cache 执行**（XIP）：写 Flash 时另一个核会被暂停，中断里不能有 Flash 上的代码——这就是 `IRAM_ATTR` 存在的原因。
6. **栈是任务级的、要自己定**：`xTaskCreate` 的 stack 参数单位是**字节**（不是字！），局部大数组爆栈会触发 "stack canary" 崩溃。
7. **看门狗默认在盯任务**：长时间不让出 CPU 的循环会触发 Task WDT（idle 任务饿死）。循环里要么 `vTaskDelay`，要么主动 `esp_task_wdt_reset()`。
8. **调试 = 读日志**：崩溃时 monitor 会自动把 backtrace 地址翻译成函数名；学会读 `abort` 前后几十行，比 SWD 单步还快。手动解析：`xtensa-esp32-elf-addr2line -pf -e blink.elf 0x400d1234`。
9. **printf 已重定向**：默认走 UART0（RX0/TX0 引脚），所以这两个脚别挪作他用，否则丢日志。
10. **寄存器文化不同**：IDF 把外设封装得很彻底，直接怼寄存器属于少数派玩法，跟 HAL 的分层习惯类似，接受就好。

## 四、四周冲刺计划

### 第 1 周：外设 API 迁移刷题（每天 1~2 个，只查表写代码）
- [ ] D1：GPIO 输出（`gpio_config` 点灯，扔掉 blink 示例自己写）
- [ ] D1：GPIO 输入 + BOOT 键（GPIO0，注意消抖——你懂的，软件消抖或定时器）
- [ ] D2：**按键中断**（`gpio_isr_handler_add` + 队列通知任务，练 IRAM_ATTR + FromISR）
- [ ] D2：UART 命令行（收 "on"/"off" 控制 LED，练 `uart_read_bytes` 超时阻塞）
- [ ] D3：LEDC 呼吸灯（对照 TIM PWM 理解通道/频率/占空比刷新两级设置）
- [ ] D3：ADC 读电位器（VP=GPIO36；oneshot 驱动 + 衰减设置）
- [ ] D4：I2C OLED（SSD1306，可装 `esp_lcd` 组件或手写；对照 `HAL_I2C_Mem_Read`）
- [ ] D5：综合小考：**多任务**——按键任务 + ADC 任务 + 显示任务，队列串联（顺便预习 RTOS）

### 第 2 周：FreeRTOS 差异 + 工程化
- [ ] STM32 上用过 FreeRTOS 的：只补 ESP32 特有——`esp_timer`、任务 WDT、任务绑定核、`esp_event` 事件循环
- [ ] 没用过的：任务/队列/信号量/互斥锁/事件组，按官方 FreeRTOS 文档过一遍（3 天够了，你有中断和抢占的基础概念）
- [ ] 工程化：组件化（把 OLED 驱动拆成自己的 component）、`Kconfig.projbuild` 给自己组件加配置项、分区表概念、git 管理
- [ ] 会一手崩溃分析：故意写个空指针，看 backtrace 怎么解析

### 第 3 周：联网冲刺 ★ 真正的新大陆
- [ ] WiFi STA 连上路由器（`esp_wifi` + `esp_netif`），事件回调里拿 IP
- [ ] 断线重连（事件驱动，不是轮询）
- [ ] NVS 存 WiFi 账号密码
- [ ] HTTP Client 拉天气 API + `cJSON` 解析（IDF 内置）
- [ ] NTP 对时（SNTP，几行代码）
- [ ] （选）TCP/UDP socket：手机发包控 LED
- [ ] （选）ESP-MQTT：连 HomeAssistant 或公共 broker

### 第 4 周：综合项目（二选一）
- **联网桌面天气站**：WiFi + HTTP + cJSON + OLED + NTP，桌上一放很有成就感
- **MQTT 传感器节点**：ADC 采集 + MQTT 上报 + 手机控制 LED，物联网全家桶
- 结业加分项：加 deep sleep（电池供电）或 OTA（远程升级）

### 之后按需深入
BLE（协议栈较陡，需要时再学）· SPIFFS/LittleFS · RMT（红外/单总线，STM32 没有的好东西）· PCNT 脉冲计数 · USB OTG

## 五、我的板子引脚速查（38Pin NodeMCU-32S）

```
（上排）VIN  GND  D13  D12  D14  D27  D26  D25  D33  D32  D35  D34  VN   VP   EN
（下排）3V3  GND  D15  D2   D4   D16  D17  D5   D18  D19  D21  RX0  TX0  D22  D23
```

| 引脚 | 坑（类比 STM32 的领会更快） |
|------|------|
| **D0 (GPIO0)** | BOOT 键 + 下载模式脚（≈ BOOT0）；做输出要小心 |
| **D2 (GPIO2)** | 板载 LED 常在此；也是 Strap 脚 |
| **D5 (GPIO5)** | Strap 脚，上电必须为高（我的 blink 用它，没问题） |
| **D12/D15** | Strap 脚（≈ nBOOT/电平采样脚），外接上下拉要谨慎 |
| **RX0/TX0** | 下载+日志串口（≈ PA9/PA10 的 SWO 地位），别占用 |
| **VP/VN (36/39)、D34/35** | 仅输入，无内部上下拉（≈ STM32 的模拟脚） |
| **D6~D11** | 不存在，接内部 Flash（≈ STM32 的 SWD 脚别乱用） |

## 六、命令速查

```bash
# ★ 第一步永远是激活 ESP-IDF 环境（我的机器是 EIM 安装的，export.bat 不能用！）
#   任意 PowerShell 点源这个脚本即可（开始菜单 IDF_v6.1.1_Powershell 快捷方式干的就是这事）：
. 'C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1'
#   （VSCode 的 "ESP-IDF Terminal" / 底部按钮已自动激活，无需这步）

idf.py set-target esp32        # 设目标芯片（≈ 选型号）
idf.py menuconfig              # ≈ CubeMX 配置界面
idf.py build                   # ≈ Build（F7）
idf.py -p COM5 flash monitor   # 烧录+看日志（≈ 烧录+Debug printf，Ctrl+] 退出）
idf.py fullclean               # 玄学编译错误救命（≈ Project Clean）

# 崩溃地址转函数（≈ map 文件人肉查询，但 monitor 一般自动做了）：
xtensa-esp32-elf-addr2line -pf -e build/blink.elf 0x400d1234
```

VSCode 状态栏按钮：🔥烧录 🖥监视 🔧构建 ⚙menuconfig。

## 七、排错心法（STM32 经验大部分通用）

1. **烧不进** → 查 COM 口/驱动（CH340）；手动进下载模式：按住 BOOT → 点按 EN → 松 BOOT（≈ 复位进 Bootloader）
2. **反复重启** → 看日志重启原因行（WDT / stack canary / abort），比 STM32 的 HardFault_Handler 信息量大得多
3. **Task WDT 触发** → 长循环没让出 CPU，加 `vTaskDelay`
4. **改代码没生效** → 只 build 没 flash 的经典乌龙
5. **串口乱码** → 波特率不对（默认 115200）；**完全没输出** → 可能跑飞或波特率 74880 的 boot 阶段信息，正常
6. **I2C 找不到设备** → 先跑 `i2c-tools` 扫总线（IDF example），七成是接线/地址错——和你调 STM32 时一样

## 八、学习资源（迁移向）

| 资源 | 用途 |
|------|------|
| [ESP-IDF 编程指南（中文）](https://docs.espressif.com/projects/esp-idf/zh_CN/latest/) | ★ 唯一权威，API 变化快（v4/v5 教程已过时），认准版本号 |
| IDF 自带 examples（安装目录里） | 每个外设一份，对照 HAL 库例子看迁移很高效 |
| [ESP-IDF 中文 B 站教程] 搜"ESP-IDF" | 补视频视角，跳着看 |
| 乐鑫大学计划 / 官方公众号 | 体系化课程 |
| 你自己的 STM32 笔记 | 遇到外设先想"STM32 我怎么干的"，再查第二节对照表 |

## 九、学习原则（迁移版）

1. **映射学习法**：每个外设都问三句——STM32 怎么做？IDF 对应什么 API？有什么 ESP32 特有的坑？
2. **只信官方文档**，网传教程八成是旧版 API（`i2c_master_write_to_device` 换名这类变更很多）
3. **每个练习一个文件夹 + git**，代码即笔记
4. **新领域（WiFi/BLE/事件驱动）慢学**，那是真知识；外设部分快刷，别浪费时间
5. 卡住顺序：串口日志 → 官方文档对应章节 → GitHub issues → 问 AI

## 十、实战笔记：编辑器、工程结构与网络示例（2026-11-21）

### 10.1 红波浪线 ≠ 编译错误 ★ 必记
- 代码里的红波浪线 / 问题面板条目来自**编辑器的 IntelliSense**，**编译成败只看终端**：出现内存占用表 + `Project build done` 才算成功；失败会停在 `error:` 行且没有内存表。
- **我的机器实际用的是微软 C/C++ 扩展（cpptools），没装 clangd**——所以 `.clangd` 文件在本机不起作用（ blink/http_request 里那份是无效摆设）。真正管跳转/波浪线的是 `.vscode/c_cpp_properties.json`，核心一行：
  ```json
  "compileCommands": "${workspaceFolder}/build/compile_commands.json"
  ```
- **手建新项目的标准流程**：build 一次（生成 compile_commands.json）→ 补 `.vscode/c_cpp_properties.json`（照抄任意老项目，改成本地路径）→ `Ctrl+Shift+P` → **C/C++: Reset IntelliSense Database**（或 Reload Window）→ F12 跳转恢复。
- 波浪线异常时的流程：先 build 一次 → Reset IntelliSense Database（或 Reload Window）。

### 10.2 工程摆放原则
- **不要**在 `esp-idf\examples\` 安装目录里直接打开/编译官方示例（build、managed_components 会生成在安装目录里，污染 IDF）。
- 所有项目统一放 `D:\code\MY_EMBcode\firstESP32\src\` 下（如 `src/http_request`），从示例复制出来时排除 `build/` 和 `managed_components/`（会自动重新生成），并记得补 `.vscode/c_cpp_properties.json`。

### 10.3 idf.py 在哪 & 环境激活（我的机器是 EIM 安装的 ★）
- 本体位置：`D:\soft\ESPIDE\.espressif\v6.1.1\esp-idf\tools\idf.py`（不能裸运行，需先激活环境）
- ⚠️ 经典的 `export.bat` / `export.ps1` 在我的机器上**永远报错**——报 `Python virtual environment not found`。原因：我是用 **EIM 新版安装器**装的，虚拟环境不在经典布局的 `python_env\idf6.1_py3.10_env`。
- 我的实际布局（EIM 专属，排查环境问题先看这个）：
  - `IDF_PATH` = `D:\soft\ESPIDE\.espressif\v6.1.1\esp-idf`
  - `IDF_TOOLS_PATH` = `C:\Espressif\tools`
  - Python venv = `C:\Espressif\tools\python\v6.1.1\venv`
- 正确的激活方式（按日常推荐排序）：
  1. VSCode：`Ctrl+Shift+P` → **ESP-IDF: Open ESP-IDF Terminal**（扩展经 `idf.currentSetup` 自动激活；底部按钮同理）
  2. 开始菜单搜 **IDF** → `IDF_v6.1.1_Powershell` 快捷方式
  3. 任意 PowerShell 点源 EIM 激活脚本：`. 'C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1'`
- 激活成功的标志：提示符出现 **`(venv)`**；必须 `cd` 进含 `CMakeLists.txt` 的项目目录再运行；验证：`idf.py --version`。

### 10.4 工程结构解剖（blink vs http_request 对比结论）
必需骨架只有 3 个文件，其余全部自动生成或按需添加：

```
project/
├── CMakeLists.txt           # 工程入口模板
└── main/
    ├── CMakeLists.txt       # 注册源文件
    └── main.c               # 代码
```

| 文件 | 来源 / 作用 |
|------|-------------|
| `sdkconfig` | menuconfig 产物，**勿手改** |
| `build/`、`managed_components/`、`dependencies.lock` | 编译器 / 组件管理器自动生成 |
| `main/Kconfig.projbuild` | 可选：定义 menuconfig 里 "Example Configuration" 的选项（blink 有：GPIO 号/周期；http_request 没有自己的配置项所以没有） |
| `sdkconfig.defaults(.esp32/.c3/…)` | 可选：固化默认配置；blink 支持 12 种芯片才有 12 个，自建项目最多一个 `sdkconfig.defaults` |
| `sdkconfig.ci`、`pytest_*.py`、`README.md` | 乐鑫官方仓库的 CI 测试和文档，自建项目不需要 |
| `.clangd` / `.vscode` / `.devcontainer` | 编辑器/工具配置，与编译无关 |


## 十一、串口控灯：任务、状态机与闪烁函数

- `cmd_task` 收串口行；`process_command()` 解析后把命令结构体复制进 FreeRTOS 队列。
- `led_task` 是 LED 状态和 GPIO 输出的唯一拥有者：收到命令就更新模式；闪烁时等待间隔或新命令，避免空转，也能及时响应停止命令。
- `ledstate_scan()` 按当前模式选择动作：灭、常亮，或调用 `led_blink_step()`。
- `led_blink_step()` 只翻转一次并记录时间；任务负责决定何时再次调用。普通函数调用不会创建任务。
- STM32 类比：任务像持续运行的主循环，状态分支像模式选择，闪烁 step 函数像一次 GPIO 操作；FreeRTOS 队列负责任务间传递命令。
- `LED.state` 是工作模式，当前亮灭电平是另一信息；闪烁模式下当前电平可亮也可灭。


### 10.5 官方网络示例（`examples/protocols/`）对比与上手路径
| 文件夹 | 角色 | 技术 |
|--------|------|------|
| `http_request` | 客户端发 GET 到 example.com | **裸 POSIX socket**（DNS→connect→send→recv 全手动，看原理用） |
| `http_server` | ESP32 开网页当服务器 | esp_http_server 组件（含 8 个子示例：simple、captive_portal、file_serving、restful_server…） |
| `https_request` | HTTPS 客户端 | esp_http_client + TLS 证书（**实际干活用这个高层 API**） |
| `https_server` | HTTPS 服务器 | esp_https_server + TLS |
| `https_mbedtls` | TLS 原理教学演示 | mbedtls 低层 API（选学） |

上手路径：**http_request**（改 `WEB_SERVER`/`WEB_PATH`/请求串，试 POST）→ **http_server/simple**（网页点灯，串起 GPIO 练习）→ **https_request**（对比看证书配置）→ https_mbedtls 选学。

⚠️ 网络示例全部需要先 `idf.py menuconfig` → **Example Connection Configuration** → 填 WiFi SSID/密码，否则烧进去一直 DNS 解析失败。

### 10.6 复制示例项目的“三不带走” + menuconfig 操作（2026-11-21 踩坑实录）
- 从官方示例复制项目到自己的工作区时，这些**可再生产物不要带走**：`build/`、`managed_components/`、**`dependencies.lock`**。
- 实际踩坑：带着 lock 复制出来后，configure 报 `The "path" field in the manifest ... does not point to a directory`——lock 里记录的依赖路径（`../../common_components/...`）只在原示例树里成立，复制出来就断了。**解法：删掉 `dependencies.lock` 重新 configure**（`managed_components` 同理删了会自动重新下载）。
- `git rev-parse returned 'fatal: not a git repository'` 是无害警告，给项目 git init 后消失。
- menuconfig 蓝色界面按键：`↑↓` 移动、`回车` 进入、`ESC` 返回上级、`S` 保存、`Q` 退出；WiFi 填在 **Example Connection Configuration** 下。
- 我的烧录串口：**号会变**（板子重插后 COM13→COM14，CH340 常见现象）。烧录前以设备管理器“端口(COM 和 LPT)”里 `USB-SERIAL CH340` 显示的为准；命令行一秒查口：`powershell -Command "[System.IO.Ports.SerialPort]::GetPortNames()"`。报 `Could not open COMx ... FileNotFoundError` = 口号不对，报 `PermissionError` = 口被占用（有 monitor 没关）。

### 10.7 http_request_example_main.c 精读：TCP 客户端七步曲（2026-11-21）
程序全貌：**每 10 秒向 example.com 发一次 `GET /`，串口打印原始 HTTP 响应**。

**app_main 四步启动**（缺一不可）：`nvs_flash_init()`（NVS=掉电键值存储，WiFi 驱动要用）→ `esp_netif_init()`（网络接口层≈ETH+LwIP 初始化）→ `esp_event_loop_create_default()`（事件循环≈中断回调系统化）→ `example_connect()`（连 WiFi 阻塞到拿到 IP，来自 protocol_examples_common）→ `xTaskCreate(...,4096,...)` 栈单位是**字节**。

**REQUEST 就是发出的原始字节**：请求行 `GET / HTTP/1.0\r\n` + 头部（Host 必需，一台服务器托管多站）+ 空行结束。用 1.0 是刻意的——响应完服务器主动断开，read 循环才能自然结束。

**任务主体七步**（每步判错→清理→延时→continue 重试，STM32 goto-cleanup 同款）：
1. `getaddrinfo()` DNS 解析（res 是链表，用完 freeaddrinfo）
2. `socket()` 拿句柄 s（≈ UART 句柄地位）
3. `connect()` TCP 三次握手，失败看 errno
4. `write()` 发请求——此刻才变成网络字节
5. `setsockopt(SO_RCVTIMEO, 5s)` 保命：否则服务器卡住 read 永远阻塞
6. `read` 循环：缓冲 64 字节分多批收；返回值三态 >0 数据 / =0 对方关闭 / <0 错
7. `close()` + 倒计时 10 秒 → while(1) 重来

三个核心思维：**网络编程=文件读写思维**（句柄进句柄出）；**每步都会失败**必须防御；**POSIX socket API 通用**（lwIP/Linux 同套，STM32+网口也是它）。

练习阶梯：改 `WEB_SERVER`→httpbin.org、`WEB_PATH`→`/ip` 或 `/get?name=esp32`、加自定义头（响应 JSON 会回显）、HTTP/1.1+`Connection: close` 对比。⚠️ 裸 socket 只能 http，https 是 https_request 的领域。

### 10.8 组件解析原理：为什么工作区外代码能编译？（2026-11-21）
**心智模型：项目只是插件，ESP-IDF 是框架。** 编译器找代码的范围 ≠ VSCode 显示范围，实际三个来源：
1. **IDF 内置组件池** `IDF_PATH/components/`（200+：esp_wifi/nvs_flash/esp_event/freertos/lwip…）。MINIMAL_BUILD 只裁剪"最终链接什么"，不裁剪"能不能引用"。
2. **manifest 路径引用的外部组件**：`main/idf_component.yml` 里 `path: ${IDF_PATH}/examples/common_components/protocol_examples_common`——build 日志的 `NOTE: Using component placed at ...` 就是它工作的证据。
3. **工作区自己的组件**（目前只有 main）。

**main 组件特权**：`main/CMakeLists.txt` 一个 REQUIRES 都没写，却能 include 一切内置组件——ESP-IDF 规定 main 默认依赖所有组件。**自建其他组件没这待遇，必须写 REQUIRES。**

**F12 跳转原理**：clangd 读 `build/compile_commands.json`（含全部 -I 路径和组件源码条目，已验证 esp_event 有 140 条）。跳不过去 ≠ 数据缺失：先 build → Restart Language Server → 等索引进度跑完（首次索引几千个文件要几分钟）。

**兜底找定义**（永远管用）：组件规律 = `include/` 放声明、`src/` 放实现；`grep -rln "函数名" $IDF_PATH/components`。实测四个：`nvs_flash_init`→nvs_api.cpp（**C++**）、`esp_netif_init`→esp_netif_lwip.c、`esp_event_loop_create_default`→default_event_loop.c、`example_connect`→protocol_examples_common/connect.c（几百行 WiFi 连接+重连全在里面，值得精读）。

**示例配套文件定性**：`dependencies.lock`=依赖解析快照（git 保留；诡异报错可删重生成，上次踩坑见 10.6）；`pytest_*.py`=官方 CI 的**串口日志断言**脚本（`dut.expect` 逐行匹配 ESP_LOGI 输出——日志即测试基准）；`sdkconfig.ci`=CI 配置。自建项目全部不需要。

### 10.9 FreeRTOS 时间体系与看门狗（2026-11-21，答疑实录）
**tick 换算**：FreeRTOS 心跳是 tick 不是毫秒。本机 `CONFIG_FREERTOS_HZ=100` → 1 tick=10ms。`portTICK_PERIOD_MS` 是宏常量=1000/HZ=10，**跟着配置自动变**。固定搭配：`vTaskDelay(1000 / portTICK_PERIOD_MS)` 或 `vTaskDelay(pdMS_TO_TICKS(1000))`；裸写 `vTaskDelay(100)` 在改 HZ 后时长会走样。（STM32 上这宏一直存在，只是常配 1ms/tick 掩盖了它。）

**看门狗是自带的且默认开启**（sdkconfig 实测，从未手动配置过）：
- Task WDT：超时 5s，盯 **CPU0+CPU1 的 idle 任务**——idle 定期运行即自动喂狗，用户无感
- INT WDT：中断里卡超过 300ms 直接 panic 重启
- 哲学差异：STM32 IWDG 是 **opt-in**（手动开+手动喂），ESP-IDF 是 **opt-out**（默认兜底，作死才触发）
- 所以 `vTaskDelay` 不只是延时，是在**给 idle 让路**；busy-loop 会饿死 idle → 喂不了狗

触发时的经典日志（认准这两行）：
```
Task watchdog got triggered. The following tasks/users did not reset the watchdog in time:
  - IDLE (CPU 0)
Tasks currently running:  CPU 0: xxx_task   ← 凶手
```

🧪 作死实验：注释掉 while(1) 里的 vTaskDelay → 烧录 → 5 秒内必现报警 → 恢复。看门狗配置在 `idf.py menuconfig` → Task Watchdog Config。

### 10.10 组件化踩坑：IDF v6 驱动组件已拆分（2026-11-21）★ 实战教训
- 现象：自建组件 `components/led/` 里 `#include "driver/gpio.h"`，CMakeLists 写 `REQUIRES driver` → 编译报 `fatal error: driver/gpio.h: No such file or directory`。
- 根因：**IDF v5.3 起把老的大杂烩 `driver` 组件拆成 esp_driver_* 家族**；v6 里 `driver` 只剩 i2c/touch_sensor/twai 三个尾巴，GPIO 驱动已搬到 `esp_driver_gpio`。网上 v4/v5 教程的 `REQUIRES driver` 全部过时（学习原则第 2 条实证，我给的模板也中招 😅）。
- 修复：`REQUIRES esp_driver_gpio`；更规范写法 `PRIV_REQUIRES esp_driver_gpio`（led.h 不暴露 gpio 类型，无需传播给使用者）。
- 为什么 Step 2 时 main.c 里没事：main 自动依赖全部组件（含 esp_driver_gpio）；自建组件必须显式声明（呼应 10.8）。
- ★ 通用排查技能（以后所有 `xxx.h 找不到` 都用它）：
  1. `find <IDF_PATH>/components -name "xxx.h"` → 路径里含的组件名 → 写进 REQUIRES
  2. 编译报错里那一大串 `-I...` 就是编译器实际的头文件搜索路径清单，缺哪个组件一眼可见
- IDF v6.1.1 驱动组件名速查（写自建组件 REQUIRES 时对照，实测于本机）：
  `esp_driver_gpio` GPIO · `esp_driver_uart` 串口 · `esp_driver_spi` / `esp_driver_i2c` / `esp_driver_i2s` / `esp_driver_rmt` / `esp_driver_ledc` PWM · `esp_driver_mcpwm` · `esp_driver_gptimer` · `esp_driver_twai`（CAN）· `esp_driver_dma` · `esp_driver_pcnt` 脉冲计数 · `esp_driver_dac` / `esp_driver_sdmmc` 等；**注意例外：ADC 叫 `esp_adc`（无 driver 前缀），LCD 叫 `esp_lcd`**。

### 学习日志
- **2026-11-21**：blink 烧录成功（板载 LED，代码改 `GPIO_NUM_2`）；http_request 编译成功（798KB），已复制到 `src/http_request` 并补 `.clangd`。待办：填 WiFi → 烧录 http_request → 开 D1 自写 GPIO 练习。
- **2026-11-21（二）**：搞定环境激活——查明机器是 EIM 安装布局，弃用 export.bat，改用专属激活脚本（见 10.3）；http_request 复制到 src 后因 `dependencies.lock` 过期 configure 失败，删除后解决（见 10.6）。
- **2026-11-21（三）**：http_request 烧录成功，**WiFi 连通**（烧录时端口号已变 COM13→COM14）。随后精读其源码（要点沉淀在 10.7/10.8/10.9：TCP 七步曲、组件解析原理、tick 与看门狗）。**新开工 serial_cmd_led demo**（串口命令控灯：`led on/off`、`blink <ms>`、`status`），五步路线：①手写骨架 ②gpio_config 点灯 ③自定义 components/led 组件 ④UART 收命令 ⑤解析执行——Step 1 已布置，待 build 结果。
- **2026-11-21（四）**：serial_led_demo 五步走 **1-2 ✓**（手写骨架 + 自写 gpio_config 点灯，500ms 练习完成）。**Step 3 组件化**：踩坑 `REQUIRES driver` 找不到 gpio.h → 查明 v6 已拆分为 esp_driver_gpio，改 `REQUIRES esp_driver_gpio` 后 build 通过（.text 56KB，比 blink 的 131KB 更精简）——全过程沉淀在 10.10。待办：烧录验收 + F12 跨组件跳转 + Kconfig 加餐 → Step 4（UART 收命令）。

---

*最后更新：2026-11-21 · 进度：blink ✓ http_request ✓（WiFi 通）· serial_led_demo：Step 1-2 ✓，Step 3 组件化 build ✓（esp_driver_gpio 坑已修复，见 10.10）· 下一步：烧录验收 → Step 4 UART 收命令*
