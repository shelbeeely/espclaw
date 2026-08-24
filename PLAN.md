# ESPClaw 增量开发计划

## 项目定位

ESP-IDF 5.5 纯 C AI 助手固件，支持 ESP32-C3 / C5 / S3。
在 $2 级别的 MCU 上实现完整 AI Agent + 20 个工具 + 10 个通知通道 + 硬件控制。

## 核心规则

- **每一步都必须能编译 + 烧录 + 验证**
- 新模块逐个加入 CMakeLists.txt，不提前引用不存在的文件
- C3/C5 优先，S3 特性用 `#if ESPCLAW_HAS_xxx` 条件编译
- Channel 按需启用，节省 Flash/RAM

---

## 当前进度

- [x] Step 1 — 最小可编译固件
- [x] Step 2 — WiFi 连接
- [x] Step 3 — 串口交互
- [x] Step 4 — LLM 对话（Anthropic / OpenAI 兼容接口）
- [x] Step 5 — ReAct Agent（多轮对话 + 历史记录）
- [x] Step 6 — 工具系统（20 个工具）
- [x] Step 7 — 多通道系统（Serial + Telegram + MQTT 已验证）
- [x] Step 8 — 定时任务 + 速率限制 + Telegram 稳定性优化
- [x] Step 8.5 — ESP32-S3 支持（无 PSRAM 配置）
- [ ] Step 9 — 生产就绪（OTA + 启动保护）← 下一步
- [ ] Step 10 — S3 全功能（文件系统 + WebSocket，需 PSRAM）
- [x] Step 12 — Xteink X4 移植（FreeInk SDK 显示/按键/SD 卡/FreeInkUI 屏幕绘制/内置图标/堆诊断/BLE 键盘配对，⚠️ 未经实机验证）

**代码量：8,478 行 | 59 个源文件 | 固件 ~920KB**

---

## Step 1-4: 基础设施 (已完成)

- WiFi Manager / NVS Manager
- Message Bus + Serial Channel
- LLM Provider (Anthropic Messages API / OpenAI Chat Completions)
- 串口交互 + 本地命令 (`/help`, `/tools`, `/heap`, `/gpio`, `/reset`)

---

## Step 5-6: Agent + 工具系统 (已完成)

### ReAct Agent
- 多轮工具调用循环（最大 5 轮，无 PSRAM；10 轮，有 PSRAM）
- Session 管理（8 轮历史，无 PSRAM；24 轮，有 PSRAM）
- Context Builder（动态系统提示词 + 堆信息）
- 错误恢复（LLM 失败时自动清理历史）

### 20 个内置工具

| 分类 | 工具 | 数量 |
|------|------|------|
| GPIO | `gpio_write`, `gpio_read`, `gpio_read_all`, `delay` | 4 |
| 内存 | `memory_set`, `memory_get`, `memory_delete`, `memory_list` | 4 |
| 定时 | `cron_schedule`, `cron_list`, `cron_cancel`, `cron_cancel_all` | 4 |
| 时间 | `get_time`, `set_timezone` | 2 |
| 系统 | `get_diagnostics`, `get_version` | 2 |
| 人格 | `set_persona`, `get_persona` | 2 |
| 网络 | `wifi_scan`, `get_network_info` | 2 |

---

## Step 7: 多通道系统 (3 个已验证)

> Serial、Telegram 和 MQTT 已在 ESP32-C5/S3 上完整测试并稳定运行。
> 其他 7 个通道代码结构完整（可编译），但尚未在真实服务上验证，标记为开发中。

| 通道 | 类型 | 说明 | 状态 |
|------|------|------|------|
| Serial | 双向 | UART 串口控制台（默认启用）| ✅ 已验证 |
| Telegram | 双向 | Bot API 长轮询 + 发送 | ✅ 已验证 |
| MQTT | 双向 | IoT 标准协议 (Home Assistant / Node-RED) | ✅ 已验证 |
| 钉钉 | 单向 | Webhook + HMAC 签名 | 🔄 开发中 |
| Discord | 单向 | Webhook | 🔄 开发中 |
| Slack | 单向 | Incoming Webhook | 🔄 开发中 |
| 企业微信 | 单向 | 群机器人 Markdown | 🔄 开发中 |
| 飞书 | 单向 | 机器人 + 签名验证 | 🔄 开发中 |
| Pushplus | 单向 | 统一推送服务 | 🔄 开发中 |
| Bark | 单向 | iOS 推送通知 | 🔄 开发中 |

### MQTT 配置

```bash
idf.py menuconfig
# -> ESPClaw Configuration -> Channels
#    -> [*] Enable MQTT Channel
#    -> MQTT Broker URL: mqtt://broker.emqx.io
```

**Topic 格式：**
- 订阅: `espclaw/{client_id}/cmd`
- 发布: `espclaw/{client_id}/response`

架构特点：
- 条件编译 `CONFIG_ESPCLAW_CHANNEL_xxx`
- 统一接口 `channel_ops_t` vtable
- Serial 负责消息路由（outbound 按 source 分发）

---

## Step 8: 定时任务 + 速率限制 + 稳定性 (已完成)

### 8.1 速率限制
- 100 次/小时，1000 次/天
- NVS 持久化日计数
- 超限返回友好提示

### 8.2 定时任务
- 三种类型：periodic / daily / once
- 秒级精度（最小 10 秒）
- NTP 时间同步 + 时区支持
- NVS 持久化（重启恢复）

### 8.3 Telegram 稳定性优化（ESP32-C5 无 PSRAM）
已解决的问题：
- **堆损坏修复**：消除 `free()` 静态缓冲区导致的 MTVAL=0x1b2 崩溃
- **TLS 会话串行化**：全局 TLS 互斥锁，防止 Telegram 轮询与 LLM 同时建立 TLS 连接导致 OOM
- **静态缓冲区**：poll/send/output 全部改用静态分配，消除堆碎片化
- **工具 JSON 修复**：缓冲区从 4KB 扩大到 8KB，20 个工具描述不再截断
- **内存优化**：mbedTLS 动态缓冲 + WiFi 缓冲缩减 + 分区表最大化 factory

运行指标（ESP32-C5, 320KB SRAM, 无 PSRAM）：
- free_heap: ~110KB
- heap_min: ~38KB（Telegram + LLM 并发）
- 固件大小: ~920KB（4MB 分区剩余 78%）

---

## Step 8.5: ESP32-S3 支持 (已完成)

### 平台检测改进
- `platform.h` 现在根据 `CONFIG_SPIRAM` 动态检测 PSRAM
- 无 PSRAM 的 ESP32-S3 使用 MINIMAL 配置（与 C3/C5 相同）
- 有 PSRAM 的 ESP32-S3 解锁 FULL 配置

### 配置文件
- `sdkconfig.defaults.esp32s3` 默认配置为 4MB Flash，无 PSRAM
- 适用于普通 ESP32-S3 开发板

### 已修复的 ESP-IDF 5.5 兼容性问题
- MQTT `esp_tls_stack_err_name` → `esp_tls_stack_err` (API 变更)

### 内存配置对比

| 配置项 | 无 PSRAM (C3/C5/S3) | 有 PSRAM (S3) |
|--------|---------------------|---------------|
| LLM 请求缓冲 | 8KB | 32KB |
| 会话历史 | 8KB | 32KB |
| 最大对话轮数 | 8 | 24 |
| 最大工具调用 | 5 | 10 |
| TLS In Buffer | 16KB | 32KB |
| TLS Out Buffer | 4KB | 16KB |

---

## Step 9: 生产就绪 (计划中)

### 9.1 启动保护
- `service/boot_guard.h/.c`
- 记录启动次数到 NVS
- 连续崩溃 >4 次进入安全模式（仅串口，不启动网络）

### 9.2 OTA 升级
- `service/ota.h/.c`
- 双分区 A/B 切换
- HTTPS 固件下载 + 版本验证 + 回滚保护

### 9.3 安全加固
- NVS 加密存储敏感数据
- API key 运行时注入（不硬编码）

---

## Step 10: S3 全功能 (计划中，需要 PSRAM)

### 10.1 文件系统 (S3 + PSRAM only)
- LittleFS: SOUL.md / USER.md / MEMORY.md
- 会话持久化

### 10.2 WebSocket Gateway (S3 + PSRAM only)
- 本地 WebSocket 服务 (port 18789)
- 配合 Web UI

### 10.3 心跳服务 (S3 + PSRAM only)
- 定期检查 HEARTBEAT.md
- 自主执行预设任务

---

## 未来方向 (可选)

| 方向 | 说明 |
|------|------|
| I2C 工具 | 数字传感器 (SHT30/BME280) |
| PWM 工具 | 调光/调速 (LED/电机/舵机) |
| ADC 工具 | 模拟传感器 (光敏/温度/电量) |
| Servo 工具 | 舵机控制 |
| OneWire 工具 | DS18B20 温度传感器 |
| 网络搜索 | Perplexity API / Brave Search |
| 自定义工具 | LLM 通过自然语言创建新工具 |
| 本地 AI | ESP-SR 唤醒词 (S3) |

---

## 竞品对比

| 维度 | ESPClaw | zclaw | mimiclaw | zeroclaw |
|------|---------|-------|----------|----------|
| **定位** | 平衡最优 | 极限体积 | S3 全功能 | 服务器框架 |
| **芯片** | C3/C5/S3 | ESP32 | S3 only | x86/ARM |
| **成本** | $2 | $2 | $5 | $50+ |
| **语言** | C | C | C | Rust |
| **代码量** | 8.5K 行 | ~5K 行 | ~8K 行 | ~15K 行 |
| **工具数** | 20 | 12 | 8 | 75+ |
| **通道数** | 10 | 2 | 2 | 25+ |
| **PSRAM** | 不需要 | 不需要 | 需要 8MB | 需要 512MB+ |
| **GPIO 安全** | ✅ | ✅ | ❌ | ❌ |
| **企业通道** | ✅ | ❌ | ❌ | ✅ |
| **Telegram 双向** | ✅ | ✅ | ✅ | ✅ |
| **MQTT 双向** | ✅ | ❌ | ❌ | ✅ |
| **定时任务** | ✅ | ✅ | ✅ | ✅ |
| **速率限制** | ✅ | ✅ | ❌ | ✅ |
| **人格切换** | ✅ | ✅ | ❌ | ❌ |
| **OTA** | 📋 | ✅ | ✅ | ❌ |
| **文件系统** | 📋 (S3+PSRAM) | ❌ | ✅ | ✅ |
| **驱动插件** | 📋 | ❌ | ❌ | ❌ |

> **ESPClaw 核心价值**: 在 $2 的 ESP32-C3/C5 上实现完整 AI Agent + 20 个工具 + 10 个通知通道 + 硬件控制，无需 PSRAM。同类项目需要 ESP32-S3 ($5) 或云服务器才能实现同等功能。

---

## Step 12: Xteink X4 移植 (已完成，编译验证通过，⚠️ 未经实机验证)

### 12.1 目标

让 ESPClaw 跑在 [Xteink X4](https://github.com/Free-Ink/freeink-sdk) 电子纸
阅读器（ESP32-C3 + SSD1677 800x480）上，屏幕/按键/电池由
[FreeInk SDK](https://github.com/Free-Ink/freeink-sdk) 驱动。

### 12.2 架构

FreeInk SDK 是 C++ / Arduino-ESP32 核心的库，而 ESPClaw 是纯 C 的原生
ESP-IDF 项目——两者构建体系完全不同（FreeInk 只提供 PlatformIO
`library.json`，没有任何 ESP-IDF `CMakeLists.txt`）。采用的桥接方案：

- `third_party/freeink-sdk`：FreeInk SDK 的 git 子模块。
- `components/xteink_x4/`：ESPClaw 自己编写的 ESP-IDF 组件，把
  `BoardConfig`/`FreeInkDisplay`/`InputManager`/`BatteryMonitor`/
  `XteinkDetect` 包装成组件，并通过 IDF Component Manager 依赖官方
  `espressif/arduino-esp32`（遵循其 "Arduino as an ESP-IDF component" 文档：
  `CONFIG_AUTOSTART_ARDUINO=n` + 自己在 `app_main()` 里调用
  `initArduino()`）。对 `main/` 只暴露一个纯 C 头文件 `hal_eink.h`。
  该组件目录只在 `-D ESPCLAW_BOARD=xteink_x4` 时被顶层 CMakeLists.txt
  发现，不影响其它任何板子的构建/依赖/体积。
- `main/channel/channel_eink.c`：新增 `eink` 通道（`MSG_SOURCE_EINK`）。
  agent 回复渲染到屏幕（ESPClaw 自带的极简 5x7 位图字体，直接写
  `FreeInkDisplay` 的 1bpp 帧缓冲，未使用更重的 `FreeInkUI` 阅读器组件库）；
  CONFIRM 键触发状态查询，BACK 键休眠屏幕。
- GPIO 安全：X4 的全部引脚都已分配给显示屏/按键/电池/SD/USB，
  `sdkconfig.defaults.xteink_x4` 默认关闭了通用 `gpio_write`/`gpio_read` 工具
  的引脚范围。

### 12.3 已知限制

- **未经实机验证**：这个开发环境没有 ESP-IDF 工具链、也没有真实的 Xteink X4
  硬件，所有集成都是对照 FreeInk SDK 与 arduino-esp32 的真实源码手工核对
  API（引脚定义、`FreeInkDisplay`/`InputManager`/`BatteryMonitor`/
  `SDCardManager` 方法签名、官方 ESP-IDF-as-component 文档），但没有实际跑过
  `idf.py build`。
- 只对接了 FreeInk 的显示/按键/电池/SD 卡/UI 能力，没有引入触摸（X4 本身无
  触摸屏硬件）/ 前光等其余 FreeInk 库。
- 未处理 OTA/深度睡眠电源策略与 e-ink 刷新节奏的协同（当前每条消息都用
  `FULL_REFRESH`，简单但较慢）。

### 12.4 SD 卡存储 (已完成，⚠️ 未经实机验证)

给了 ESPClaw 更多 X4 硬件访问能力：`memory_*` 工具、通用文件工具、对话历史
持久化都改用 SD 卡，而不是只停留在显示屏/按键。

**关键发现**：X4 的 SD 卡和显示屏共用同一条物理 SPI 总线（`BoardConfig.h`：
SD 的 `sclk`/`mosi` 未赋值，复用显示屏的 SCLK8/MOSI10）。这排除了用 ESP-IDF
原生 `esp_vfs_fat_sdspi_mount()` 的方案（会在同一个外设上开出第二条冲突的
总线），必须走 FreeInk 自己的 `SDCardManager`（+ 它依赖的外部库
`greiman/SdFat`，单独作为 `third_party/SdFat` 子模块引入）——`SDCardManager`
就是为这种共享总线场景设计的，`begin()` 自己会在探测卡片前拉高显示屏的
CS，且要求**先于**显示屏初始化（和最初的直觉相反，源码注释里写明了）。

**改动范围**：
- `components/xteink_x4/`：新增 `hal_sd.h`/`sd_bridge.cpp`，把
  `SDCardManager` 包装成纯 C 接口，同上加入 `SDCardManager` + SdFat 的源码
  glob。
- `main/mem/kv_store.h`：新增的窄存储后端接口（4 个函数，`get/set/delete/
  list`），`tool_memory.c` 通过它间接调用存储，而不是直接调 NVS。
  `kv_store_nvs.c`（其它所有板子）是从旧代码原样搬出来的实现，行为字节级
  不变（包括 NVS 那个"假删除"）；`kv_store_sd.c`（仅 X4）改成 SD 卡文件。
- `main/agent/session_store_sd.h`/`.c`（仅 X4）：把对话历史环形缓冲区整体
  序列化成一行一个 JSON 对象（JSONL）写到 `/espclaw/session.jsonl`，每次
  `session_append*`/`session_pop_last`/`session_clear` 后整体重写，
  `session_init()` 时回放。`session.h` 的公开 API 完全没变。
- `main/tool/tool_sd.c`（仅 X4）：新增 4 个通用文件工具，路径限制在
  `/data` 目录下，仿照 `hal_gpio_is_allowed()` 的"直接拒绝，不做静默改写"
  风格做路径校验。
- 所有新增/放大的缓冲区在 X4 分支上都用 `static`（而不是栈上数组）——X4 是
  ESP32-C3，agent task 栈只有 8KB，这个项目已经因为同类问题栽过一次跟头
  （Step 8.3 的 Telegram 静态缓冲区修复），这里延用同样的前提（同一时刻只
  有一个 agent task 处理一条消息）。

### 12.5 屏幕绘制能力：FreeInkUI + FreeInkApp (已完成，⚠️ 未经实机验证)

让 agent 能真正"设计"屏幕内容，而不是只有固定的标题+正文一种布局；同时支
持显示 SD 卡上的图片。用户明确要求尽量用 FreeInk 自己的 UI 栈：`FreeInkUI`
负责绘制，`FreeInkApp`（其实就在 `FreeInkUI` 内部的 `FreeInkApp.h` 里，不
是独立的库）负责屏幕切换和输入路由。

**关键约束（决定了整个设计）**：
1. `FreeInkUI` 的 `DrawTarget` 有真正的通用绘图原语（`fill`/`stroke`/
   `line`/`text`/`bitmap`，通过 `screen.target()` 拿到），还自带一套内置
   字体（Noto Sans），于是 ESPClaw 早期手搓的 5x7 字体/自绘文字换行代码整
   个删掉了，不再需要。
2. `FreeInkApp` 的 `ScreenFn` 是**普通函数指针**（`void(*)(Screen&,void*)`，
   不能带闭包），而屏幕内容是运行时/agent 决定的——所以只能有一个（或极少
   数）C++ 渲染函数，从一个 `void*` 状态结构里读数据画。另外
   `agent_loop.c` 每轮最多 `MAX_TOOL_ROUNDS`（X4 上是 5）次工具调用、每次
   只处理一个 `tool_use`——工具一个原语一个的设计（画字、画框各一个工具）
   4 次调用就用完了，根本不够"设计一屏"，所以改成一个工具描述一整屏。
3. `FreeInkApp::on()` 的动作分发只会发给**当前聚焦**的可交互元素
   （`InteractionBuffer::routeAgainst()`），agent 用原始绘图原语画出来的屏
   幕不会注册任何可交互元素，所以 CONFIRM/BACK 永远走不到 `on()`。这两个
   全局快捷键改成直接查 `hal_screen_tick()` 里的 `InputSnapshot`，
   `FreeInkApp` 还是负责屏幕切换/重绘。

**改动范围**：
- `components/xteink_x4/CMakeLists.txt`：加一条 `FreeInkUI/src/*.cpp` 的
  glob + 一条 include 目录（`FreeInkUI` 零依赖、无内部条件编译宏，比
  `FreeInkDisplay` 好接得多）。
- `components/xteink_x4/include/hal_screen.h`（新增）：
  `hal_screen_begin/add_text/add_rect/add_line/add_image/commit` +
  `hal_screen_tick()`。实现在 `eink_bridge.cpp` 里（复用已有的
  `s_display`/`s_input`），不单开 `.cpp`。
- **朝向坑**：X4 面板原生 800x480 横屏，但 `DisplayTarget` 的 4 参构造函数
  只要宽>高就自动转成竖屏坐标系——不注意会导致画的东西在实机上转 90°。这
  里显式用 5 参构造传 `Orientation::LandscapeCounterClockwise`（读
  `plot()` 源码确认这是恒等映射），坐标系保持和面板物理像素一致。
- `main/tool/tool_eink_draw.c`（新增）：`eink_draw_screen`（`elements` 字
  段是换行分隔的迷你 DSL，不是 JSON数组——`json_util.c` 没有数组解析能力）
  + `eink_show_image`（SD 卡上的自定义原始 BW1 图片，非 JPEG/PNG）。
- `main/channel/channel_eink.c`：按键轮询任务改名 `eink_render_task`，改调
  `hal_screen_tick()`；新增 `eink_on_confirm()` 给 C++ 那边的全局热键调用。
- `hal_eink_poll_button()`、手搓字体 `eink_font5x7.c`/`.h` 全部删除。
- `hal_eink_show()` 签名不变（`channel_eink.c` 的 `eink_post()` 零改动），
  内部改成走一个专门的、内容更长（不受 `EINK_SCREEN_TEXT_MAX_LEN` 96 字节
  限制）的 `message_screen_fn`，和 agent 画的通用 spec 分开。

### 12.6 内置图标：Lucide + FreeInk 的 Icons 库 (已完成，⚠️ 未经实机验证)

用户问"能不能渲染字体和图标"——字体在 12.5 已经靠 `FreeInkUI` 自带的 Noto
Sans 解决了，图标是单独一块：FreeInk 有专门的 `Icons` 库
（`libs/assets/Icons`），但它只是一个头文件里的 `freeink::Icon` 结构体定
义，真正的位图数据要靠 `tools/gen_icons.py` 从 Lucide 的 SVG **离线**栅格化
出来（需要 `rsvg-convert` + Pillow，这套工具链不该也不能出现在 ESPClaw 固
件的 `idf.py build` 里）。

同一位用户还问了 FreeInk 文档里的 ["Generated Screens"]
(https://github.com/Free-Ink/freeink-sdk/blob/main/docs/freeink-ui.md#generated-screens)
（`tools/gen_screen.py`）有没有在用——**没有，而且不应该用**：读了
`docs/freeink-ui.md` 里那一节原文，`gen_screen.py` 是把一份人工写好的
JSON 组件描述**离线编译**成一份固定的、静态的 C++ 屏幕函数，文档原话是
"firmware carries no JSON parser or GUI-builder runtime"——即，设计好的是
一屏**写死不变**的界面。这和 ESPClaw 需要的东西（agent 每次对话运行时决定
画什么）正好相反；12.5 里自己写的换行分隔迷你 DSL + `tool_eink_draw.c` 解
释器就是这个"运行时动态"用例该有的对应物，`gen_screen.py` 更适合以后要做
一屏人工设计、真正带交互控件的固定菜单（比如一个正经的设置页）时再用，不
是当前场景。

**做法**：和 `gen_screen.py` 一样离线跑一次 `gen_icons.py`（这次是真的
`rsvg-convert`/Pillow 环境，从真实的 Lucide SVG 源码跑出来的，不是编出来
的位图数据），选了 28 个界面常用图标（电池/WiFi/铃铛/勾选/关闭/四向箭头/
设置/书本/时钟/消息/邮件/日夜/SD卡/图片/提醒类/温度计/信号），16px 和
24px 各一份（共 56 个 `freeink::Icon` 常量），生成结果原样提交为
`components/xteink_x4/src/icons_gen.h`——ESPClaw 自己的构建从始至终不跑
Python，只是把这份已经生成好的静态数据编译进 flash。

**改动范围**：
- `components/xteink_x4/CMakeLists.txt`：新增一条 `PRIV_INCLUDE_DIRS`
  （`libs/assets/Icons/include`，纯头文件，不需要 `.cpp` glob）。
- `components/xteink_x4/src/icons_gen.h`（新增，生成产物，勿手改）+
  `components/xteink_x4/src/eink_bridge.cpp`：新增 `ELEM_ICON` 元素类型、
  按 (name, size) 线性查找的 `kIconTable[56]` 静态表、`hal_screen_add_icon()`
  实现，渲染时用 `FreeInkUIIcon.h` 的 `bitmapFromIcon()` 把 `freeink::Icon`
  转成 `DrawTarget::bitmap()` 认得的 `BitmapRef`（`Mask1` 格式——注意这和
  `IMAGE` 用的 `BW1` 位极性刚好相反：`Mask1` 置位=透明、清零=画黑，`BW1`
  置位=墨色；两边分别在 `DrawTarget::bitmap()` 的对应 `BitmapFormat` 分支里
  处理，不会混）。
- `components/xteink_x4/include/hal_screen.h`：新增 `hal_screen_add_icon()`
  + `EINK_ICON_NAMES`/`EINK_ICON_SIZES` 宏（图标名单单一数据源，工具schema
  和 mini-DSL 文档都引用它，不会各写各的漂移）。
- `main/tool/tool_eink_draw.c`：mini-DSL 新增 `ICON x,y,size,name` 指令。
- `main/tool/builtin_tools.def`：`eink_draw_screen` 的工具描述里加上
  `ICON` 语法说明，图标名单直接用 `EINK_ICON_NAMES` 宏展开，不重复维护。

### 12.7 工具收敛为 display_screen/update_screen/close_screen，改用 FreeInk 官方 schema (已完成，⚠️ 未经实机验证)

用户明确要求：不要把 eink 工具面朝组件粒度继续拆下去（"我不会让模型手动调
二十个组件级工具"），而是收敛成三个——`display_screen`/`update_screen`/
`close_screen`——并且 `display_screen` 直接吃 FreeInk 官方"Generated
Screens"的 JSON schema（`gen_screen.py` 编译进固定 C++ 那一套）。12.5/12.6
的 mini-DSL（`TEXT`/`RECT`/`LINE`/`IMAGE`/`ICON`）和对应的
`eink_draw_screen`/`eink_show_image` 工具被这一节**取代**，不是并存——工具
数反而从 2 个减到... 净增 1 个（2→3），但换来的是真正的交互式列表/按钮
（12.5/12.6 的原始绘图指令做不到）。12.5/12.6 保留在上面作为设计演变的历
史记录。

**关键发现（读了 `gen_screen.py` 全文和 `FreeInkApp.h`/`FreeInkUICore.h`
的真实源码后确认）**：
1. `gen_screen.py` 本身就是这套 schema 的权威规格——它的 `emit_*` 系列函
   数逐字段说明了 JSON 怎么映射到 `Screen<N>` 的 builder 方法调用
   （`header()`/`list()`/`footer()`/`button()`/`textArea()`/`popup()`/
   `spacer()` 等）。ESPClaw 要做的不是发明新 schema，而是给这套 schema 写
   一个**运行时解释器**（新文件
   `components/xteink_x4/src/screen_json.cpp`），直接调 `Screen` 的 builder
   而不是像 `gen_screen.py` 那样离线生成 C++ 源码——这样 agent 才能每轮对
   话设计一屏新内容，不是从预编译好的几屏里选。
2. `FreeInkApp::render(input)`（`FreeInkApp.h:762`）**直接返回**命中的
   `ActionEvent`，不需要 `on()` handler 注册。`InteractionBuffer::
   routeAgainst()`（`FreeInkUICore.h:1243`）确认 UP/DOWN
   （`focusNext`/`focusPrev`）只是本地移动焦点、不产生 `ActionEvent`，焦
   点索引本身存在 `FreeInkApp` 自己持有的 `InteractionBuffer` 里跨帧保
   留——意味着**列表导航完全免费，不占用一次工具调用/一次网络往返**，只
   有 CONFIRM 命中一个 focused 交互元素才会真正产生一次要转发给 agent 的
   事件。这直接推翻了更早一版"给 X4 加个固定 C 端菜单系统"的设想（那版考
   虑过自建 screen stack + hal_menu_push/pop）——现在 agent 自己用
   `display_screen` 就能设计出任何菜单/列表，不需要额外的固定 C 端菜单代
   码。
3. `main/agent/agent_loop.c`（`agent_task()`）给每次工具调用的 `input`
   分配的是写死的 `malloc(256)`（同时传给 `try_dispatch_tool()` 的第三个
   长度参数也是字面量 256）——这是个**全局**的、不限于 eink 的既有限制：
   12.5 版 `eink_draw_screen` 的 `elements` 字段虽然自己开了 2048 字节缓
   冲区，实际送到 `tool_eink_draw_screen()` 手上前早就被这 256 字节截断
   了。改成 `MAX_MESSAGE_LEN`（`config.h`，C3 上 1024）——`tool_input` 反
   正会原样存进 `session_append_tool_use()` → `conversation_msg_t.content`
   （也是 `MAX_MESSAGE_LEN`），改大不会引入下游截断。这一步是
   `display_screen` 的 JSON 载荷有实际可用空间的前提条件。

**改动范围**：
- `main/agent/agent_loop.c`：`tool_input` 的 `malloc(256)` 和调用点的字
  面量 256 都改成 `MAX_MESSAGE_LEN`。
- `main/util/json_util.{c,h}`：新增 `json_array_element()`（在已有的
  `json_get_object`/`json_copy_object` 之上，取 JSON 数组第 N 个元素的
  子串——`json_get_str`/`json_get_int` 只会找"某个 key 在整个字符串里第
  一次出现的位置"，没有数组能力，这是唯一缺的一块，不用引入 cJSON）；
  `json_util.h` 补了 `#ifdef __cplusplus extern "C" {}` 包裹（原来只被纯
  C 文件 include 过，没这层包裹会导致 `screen_json.cpp` 按 C++ 修饰名去
  链接，链接失败）。
- `components/xteink_x4/src/screen_json.h`/`.cpp`（新增）：解释器本体。
  v1 只支持 schema 里 8 种组件：`header`/`list`/`footer`/`button`/
  `spacer`/`textArea`/`popup`，加一个 ESPClaw 自己扩展的 `image`
  （schema 本身没有独立整图组件；`bookCard` 的封面图是阅读器专用场景，不
  通用）；列表项还支持一个 ESPClaw 扩展字段 `icon`（复用 12.6 的
  `icons_gen.h`/`kIconTable`，从 `eink_bridge.cpp` 搬到这里，因为现在只
  有这里用）。解析成一份紧凑的中间结构（`ScreenState`：定长的
  `ComponentStore`/`ListItemStore`/`FooterButtonStore` 数组 + 一张运行时
  维护的 action 名字表，字符串名 ↔ `ActionId` 数字的映射自己 intern，不
  依赖 `gen_screen.py` 那份离线映射），staging/active 双缓冲、整体
  struct 赋值提交，和 12.5 版 `screen_spec_t` 的纪律完全一样。渲染函数
  （`FreeInkApp` 的 `ScreenFn`）每帧只是把 `ComponentStore` 数组重新喂给
  真正的 `Screen<N>` builder，不重新解析 JSON。`image` 组件的 `path` 单
  独实现了一遍 `main/tool/tool_sd.c` 的 `sd_tool_resolve_path()`
  同款两条检查（拒绝 `..`、反斜杠）+ `/data/` 前缀拼接——没法共享调用，见
  下面的跨组件访问说明。
- `components/xteink_x4/src/eink_app_types.h`（新增）：`eink_bridge.cpp`
  和 `screen_json.cpp` 共用的唯一一处 `FreeInkApp<MaxInteractions,
  MaxHandlers>` 具体化（`kMaxInteractions` 从 8 提到 16，给一个 5 行列表
  + 2 个 footer 按钮 + 富余留够空间；`InteractionBuffer::overflowed()`
  超限时优雅降级，不会写坏内存）。
- `components/xteink_x4/include/hal_screen.h`：`hal_screen_begin/
  add_text/add_rect/add_line/add_image/add_icon/commit` 整体替换成三个
  函数，和三个工具一一对应：`hal_screen_display(screen_id, children_json,
  full_refresh)` / `hal_screen_update(children_json, full_refresh)` /
  `hal_screen_close()`。`EINK_IMAGE_MAX_BYTES` 从 `main/config.h` 搬到这
  里（只有 `screen_json.cpp` 用，且 `xteink_x4` 反正够不到
  `main/config.h`）。
- `components/xteink_x4/src/eink_bridge.cpp`：删掉整套 `ELEM_*`/
  `screen_spec_t`/`draw_elements`/`agent_screen_fn`/`find_icon`/
  `kIconTable`（12.5/12.6 的旧实现）；`hal_screen_tick()` 改成检查
  `screen_json_active()`——非 JSON 屏幕时保留原来 CONFIRM 问状态/BACK 休
  眠这两个全局快捷键，JSON 屏幕激活时改成检查 `render()` 的返回值，命中
  就把 action 名字（不是数字）转发给 agent，BACK 直接关闭当前屏幕。
- `main/channel/channel_eink.c`：新增 `eink_on_screen_action(screen_id,
  action_name, value)`，和已有的 `eink_on_confirm()` 一样通过
  `message_bus_post_inbound()` 转发一条 inbound message。
- `main/tool/tool_eink_draw.c`：整体重写为 `tool_eink_display_screen`/
  `tool_eink_update_screen`/`tool_eink_close_screen` 三个 handler——只负
  责把 `children` 数组从 tool 的 `input_json` 里原样抠出来（`json_get_
  object`+`json_copy_object`，和抠 `elements` 字段的老套路一样），不自己
  理解 schema，转手交给 `hal_screen_display`/`hal_screen_update`。
- `main/tool/builtin_tools.def`：`eink_draw_screen`/`eink_show_image` 两
  条换成 `display_screen`/`update_screen`/`close_screen` 三条，工具描述
  里把 v1 支持的组件类型和字段整个列出来（agent 不用去翻
  `gen_screen.py`），并提醒 payload 要控制在 ~1000 字节以内。

**跨组件访问的两处限制（都因为 `main` 已经 `REQUIRES xteink_x4`，ESP-IDF
不允许反向 `REQUIRES` 造成循环依赖）**：
- `screen_json.cpp` 需要 `main/util/json_util.h` 的字段抽取函数：给
  `xteink_x4/CMakeLists.txt` 加了一条指向 `main/util` 的原始
  `PRIV_INCLUDE_DIRS`（不是 `REQUIRES`）——`json_util.c` 编译进
  `libmain.a`，最终链接阶段两个组件的目标文件本来就会链在一起，只是编译
  期需要看到头文件，不需要正式的组件依赖声明。
- `screen_json.cpp` 的 `image` 组件需要和 `tool_sd.c` 一样的路径安全检
  查：这段是安全敏感代码，没有走"加个 include 路径"的捷径，而是在
  `screen_json.cpp` 里单独重写了一份等价实现（同样两条检查 + `/data/`
  前缀），并在注释里标注"改一处记得改另一处"。

### 12.8 补齐 X4 真正有硬件对应的 FreeInk 库：MemoryManager + BleKeyboardHost (已完成，⚠️ 未经实机验证)

用户要求"把整个 FreeInk SDK 都用上"。逐个读了剩下没接的库（`PowerManager`/
`UsbMassStorage`/`SecureNet`/`FreeInkBook`/`ContentProtection`/
`RecoveryBoot`/`NearbyTransfer`/`ImageToneMapper`/`MemoryManager`/
`BleKeyboardHost`）的真实源码/`library.json` 后确认：多数要么需要
`BoardConfig.h` 里 `XTEINK_X4` profile 明确标记没有的硬件（`NO_TOUCH`/
`NO_FRONTLIGHT`/`NO_AUDIO`/`NO_LEDS`/`NO_MIC`/`NO_SENSORS`/`NO_SDMMC`/
`NO_GAUGE`），要么和 ESPClaw 自身设计冲突（`PowerManager` 的 MCU 深度睡眠
会丢 WiFi/TCP 状态）或收益不成立（`UsbMassStorage` 需要 C3 没有的 USB-OTG；
`SecureNet` 解决的是 ESPClaw 用的原生 ESP-IDF TLS 栈根本没有的问题；
`FreeInkBook`/`ContentProtection` 是电子书阅读器/DRM，和聊天 agent 固件没
有交集；`RecoveryBoot`/`NearbyTransfer`/`ImageToneMapper` 机制可行但缺配套
基础设施——见 BOARDS.md 对应小节的详细列表）。真正落地的只有两个：

**`MemoryManager`**：库自己的头注释就是"nothing here is board-specific"，
纯软件的堆报告/回收封装。新增
`components/xteink_x4/include/hal_memory.h` + `src/memory_bridge.cpp`，只
暴露三个只读函数（`hal_memory_free_bytes/largest_free_block/
min_free_ever`，全部读 `MemPool::Internal`——X4 没有 PSRAM，读那个池永远是
0，没有暴露）。`main/tool/tool_system.c` 的 `get_diagnostics` 在
`CONFIG_ESPCLAW_CHANNEL_EINK` 下改用这三个数字，取代只报
`esp_get_free_heap_size()` 一个数——长期在线、跑 WiFi/TLS/LLM 负载的设备，
堆碎片化（而不是单纯堆耗尽）才是真正常见的失效模式，最大连续空闲块和历史
最低空闲字节数是原来那一个数字看不出来的。`MemoryManager` 自带的缓存回收
注册表、定长 arena、具名任务栈复用槽位这几个更重的功能这次没接——要收益
就得把 WiFi/MQTT/TLS 现有任务的栈分配方式全部改一遍，改动/风险和"多读三
个数字"完全不是一个量级，目前也没有实际证据表明遇到了碎片化问题，等真的
需要再加。

**`BleKeyboardHost`**：C3 有真正的 BLE 5.0 radio（只是没有经典蓝牙），这
是一个 NimBLE central，配对外部 BLE HID 键盘并翻译出按键事件。这填上了
eink 通道一直存在的空白：屏幕只能显示回复，按钮只能翻 agent 画的菜单
（`display_screen`），设备本身完全没有输入自由文本给 agent 的办法。

- 依赖解析（真正核实过，不是猜的）：FreeInk 自己的 `library.json` 写的是
  PlatformIO 包名 `h2zero/NimBLE-Arduino`，但 `idf_component.yml` 走的是
  ESP-IDF Component Registry，两边命名空间不通用。用
  `components.espressif.com` 的接口实测（`curl`）确认了 ESP-IDF 侧对应
  的真实、在维护的包是 `h2zero/esp-nimble-cpp`（同一作者、同一套
  `NimBLEDevice.h` API，只是打包给两套不同构建系统），并且确认
  `espressif/arduino-esp32` 组件本身**不会**自动带上它——所以这是真正需
  要新增、不是重复的依赖，加进了 `components/xteink_x4/idf_component.yml`
  和 `CMakeLists.txt` 的 `REQUIRES`。`BleKeyboardHost` 本身是"能力开
  关"设计（`FREEINK_CAP_BLE_HID_HOST`，`BoardConfig.h` 里默认 0，不开就链
  接空桩、不拉任何 BLE 代码），`xteink_x4/CMakeLists.txt` 里
  `target_compile_definitions` 显式设成 1。
- `components/xteink_x4/include/hal_ble_keyboard.h` + `src/
  ble_keyboard_bridge.cpp`：初始化、扫描控制、扫描结果查询、连接/断开、
  以及最关键的 `hal_ble_keyboard_poll(line_out, line_sz)`——每 50ms 调一
  次（和 `hal_screen_tick()` 同一个 tick），内部把 `BleKeyboardHost::
  popKey()` 吐出的按键攒成一行，回车键触发时返回 true 并把整行交出来。
  行缓冲区、退格处理都在这一个函数里，库本身只按键发事件。
- **配对是设备本地手势，不是新工具**：延续 `display_screen` 那轮"工具数
  量要少"的方向——配对是低频、一次性操作，没必要占一次 LLM 往返。新增
  `main/channel/ble_pairing.{h,c}`，一个 IDLE→SCANNING→SHOWING_RESULTS→
  CONNECTING→MESSAGE 的状态机：长按 BACK+CONFIRM 组合键触发
  （`eink_bridge.cpp` 的 `hal_screen_tick()` 里用 `InputManager::
  isPressed()` 做电平检测，不是 `InputSnapshot` 那种边沿检测，因为"同时
  按住"这个条件本来就不是边沿；同时要把这两个键各自的全局热键行为在组合
  键按住的这一帧里抑制掉，否则会同时触发"问状态"和"休眠"）。配对界面复
  用 `display_screen` 同一套 JSON 屏幕机制渲染（`hal_screen_display`/
  `hal_screen_update` 是普通 C 函数，agent 工具和这里的 C 代码都能直接
  调），但列表选中触发的 `action` 会在 `channel_eink.c` 的
  `eink_on_screen_action()` 里先经过 `ble_pairing_handle_action()` 拦
  截——如果是配对流程自己的选择（`screen_id=="ble_pair"`），直接处理，
  不转发给 agent；BLE 设备名来自不可信的广播数据，拼 JSON 字符串前做了转
  义（转义 `"`/`\`，丢弃控制字符），避免奇怪的设备名打断 JSON 结构。
- 配对成功后，`eink_render_task`（`channel_eink.c`）每个 tick 调
  `hal_ble_keyboard_poll()`，拿到完整一行就走
  `message_bus_post_inbound()`——和 `eink_on_confirm()` 完全一样的路
  径——这是 eink 通道第一次有了真正的自由文本输入。
- BLE 和 WiFi 共用 C3 唯一的 2.4GHz radio（时分复用共存），扫描/配对期间
  会挤占本该给 WiFi 的时间片——这是芯片本身的限制，代码注释里点明了，不
  去（也没法）"修掉"。

### 12.9 装上真正的 ESP-IDF 工具链，第一次真编译（已完成）

这个环境此前从未装过 ESP-IDF——12.1-12.8 的每一行代码都是"读真实源码后
推理写出来的"，从未被编译器验证过。这一节装上 `release/v5.5`（intersect
`main/idf_component.yml` 的 `>=5.5.0,<5.6.0` 和
`board_components/xteink_x4/idf_component.yml` 的 `>=5.3,<6.2`），第一次
跑 `./build.sh xteink_x4 build`，挖出了五个真实的、此前假设错误的构建期
bug——按发现顺序：

1. **`main/CMakeLists.txt` 的 `REQUIRES` 判断在错误的阶段读了错误的变
   量。** ESP-IDF 用一个独立的、沙盒化的 `cmake -P
   tools/cmake/scripts/component_get_requirements.cmake` 子进程计算每个
   组件的 `REQUIRES`/`PRIV_REQUIRES`——这个子进程在 sdkconfig 加载**之
   前**跑，且不继承父进程的 `-D` 缓存变量（`CONFIG_ESPCLAW_CHANNEL_EINK`
   和 `-D ESPCLAW_BOARD=xteink_x4` 两者都读不到，都是空字符串）。用
   `message(STATUS ...)` 调试打印配合真实 `idf.py reconfigure` confirm：
   OS 环境变量（`execute_process()` 默认继承父 shell 环境）能穿透这个沙
   盒。修法：`main/CMakeLists.txt` 和
   `board_components/xteink_x4/CMakeLists.txt`（它自己的
   `if(NOT CONFIG_ESPCLAW_CHANNEL_EINK) return()` 早退守卫也是同一个
   坑——早退导致它在早期扩展阶段"从未注册"，下游报
   `component not registered` 而不是缺头文件）都改用
   `if("$ENV{ESPCLAW_BOARD}" STREQUAL "xteink_x4")`；`build.sh` 加一行
   真正的 `export ESPCLAW_BOARD=xteink_x4`（此前只有 `-D`，从未真正
   `export` 过）。
2. **`espressif/esp-modbus` 编译失败：`CONFIG_LWIP_IPV6_NUM_ADDRESSES`
   未声明、`mdns_query_aaaa` 隐式声明。** 根因：`arduino-esp32` 的
   `idf_component.yml` 无条件 `REQUIRES espressif/esp-modbus`（没有
   `rules` 可以跳过），而 esp-modbus 的 `mb_ports/tcp/*.c`
   在其 CMakeLists.txt 里无条件编译（不看
   `CONFIG_FMB_COMM_MODE_TCP_EN`），调用的 `mdns_query_aaaa()` 在
   `mdns.h` 里是 `#if CONFIG_LWIP_IPV6` 包起来的——而 ESPClaw 每块板子
   （包括 xteink_x4）的 sdkconfig.defaults 都写死 `CONFIG_LWIP_IPV6=n`
   省资源。ESPClaw 从不用 Modbus，但只要挂了 `arduino-esp32` 就甩不掉
   这个传递依赖，只能在 `sdkconfig.defaults.xteink_x4` 里为这一块板子单
   独打开 `CONFIG_LWIP_IPV6=y`。
3. **`h2zero/esp-nimble-cpp` 编译失败：`syscfg/syscfg.h` 找不到。**
   根因：`esp-nimble-cpp` 的 CMakeLists.txt `REQUIRES bt`（ESP-IDF 自带
   的蓝牙组件），而 `components/bt/CMakeLists.txt` 整个函数体包在
   `if(CONFIG_IDF_DOC_BUILD OR CONFIG_BT_ENABLED)` 里——`CONFIG_BT_ENABLED`
   没开的话，`bt` 组件不发布任何 `INCLUDE_DIRS`（包括
   `host/nimble` 下含 `syscfg.h` 的那些目录），跟哪个板子无关，纯粹是
   蓝牙栈没打开。修法：`sdkconfig.defaults.xteink_x4` 加
   `CONFIG_BT_ENABLED=y` + `CONFIG_BT_NIMBLE_ENABLED=y`（选 NimBLE-only
   host，C3 只有 BLE，不需要 Bluedroid 的双模）。
4. **`FreeInkUIIcon.h`（third_party 里 FreeInk 自己的头，改不了）和自己
   的 `icons_gen.h` 都因为 `// ... \` 跨行注释触发 `-Werror=comment`。**
   两处都是给 `gen_icons.py` 示例命令加的续行——GCC 把它当"多行注释"警
   告，这个项目把 `-Wall` 提到 `-Werror`。给
   `board_components/xteink_x4/CMakeLists.txt` 的
   `target_compile_options` 加 `-Wno-error=comment`，只影响这一个组件。
5. **`app partition is too small`：`espclaw.bin` 0x15a400 字节，塞进
   0x100000 的默认 factory 分区。** 根因和上面几条不一样——不是别的组
   件的问题，是 ESPClaw **自己**的配置：`sdkconfig.defaults.xteink_x4`
   只写了 `CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions_16mb.csv"`，
   没写 `CONFIG_PARTITION_TABLE_CUSTOM=y`——这个 Kconfig `choice` 默认选
   `PARTITION_TABLE_SINGLE_APP`（1MB factory），单写
   `_FILENAME` 是死代码，`partitions_16mb.csv`（16MB flash、两个 2MB
   OTA 分区）从头到尾没被真正用过。加上 `CONFIG_PARTITION_TABLE_CUSTOM=y`
   后确认生效：`espclaw.bin` 装进 2MB 的 `ota_0` 分区，剩 32% 空间。

修完这五条，`./build.sh xteink_x4 build` 第一次真正跑通：`idf.py build`
退出码 0，生成 `espclaw.bin`（1,418,240 字节）。

**修 1 还带出第六个、影响面更大的 bug**：`board_components/xteink_x4`
当时还叫 `components/xteink_x4`。用这套 `$ENV{ESPCLAW_BOARD}` 修法重新
全量编译后，`xiao_c3`/`c3` 两块板子跟着炸了（`esp32-arduino requires
CONFIG_FREERTOS_HZ=1000`——`arduino-esp32` 混进了跟 e-ink 毫无关系的板
子）。根因：ESP-IDF 自己的 `tools/cmake/project.cmake`
第 479 行 `__project_component_dir("${CMAKE_CURRENT_LIST_DIR}/components"
...)`——项目根目录下叫 `components` 的目录，**不管 `EXTRA_COMPONENT_DIRS`
写不写，每块板子都会被无条件扫描**。12.2 节写的"该组件目录只在
`-D ESPCLAW_BOARD=xteink_x4` 时被顶层 CMakeLists.txt 发现"从一开始就是
错的——IDF Component Manager 读 `idf_component.yml`（在任何
CMakeLists.txt 代码跑之前，Kconfig/ENV 守卫完全拦不住）这一步，对每块板
子都把 `board_components/xteink_x4/idf_component.yml`（当时还叫
`components/`）声明的 `arduino-esp32`/`esp-nimble-cpp` 解析并写进项目根
目录的 `dependencies.lock`，此后不管哪块板子构建都会去满足这份 lock。
唯一让 `EXTRA_COMPONENT_DIRS` 真正生效为"仅有的发现路径"的办法，是把目
录整个改名（`git mv components board_components`），避开 ESP-IDF 保留
的默认目录名——改完之后 `xiao_c3`/`c3` 的构建日志会打印
`Deleting 31 unused components`（含 `espressif__arduino-esp32`），证实
lock 文件被正确裁剪，两块板子和 `xteink_x4` 一起重新编译通过。

**结论**：`xteink_x4` 现在是**编译器验证过**的——`idf.py build` 真跑通、
真产出 `.bin`；`xiao_c3`/`c3` 重新编译确认未受影响。仍然**没有在真实硬
件上烧录/点亮过**，12.1-12.8 里每一条 "⚠️ 未经实机验证" 的性质没变，只
是"未经实机验证"和"从未被编译器看过"从今天起是两件不同的事了。

### 12.10 移除所有非 Xteink X4 的板级支持（已完成）

用户明确要求："remove support for anything that isn't the xteink x4. this
firmware is specific to that device"——ESPClaw 从"多板通用 agent 固件"
收窄为"Xteink X4 专用固件"。FreeInk SDK 本身硬件无关，未来要支持别的
FreeInk 设备时再重新引入多板结构，但现在只有一块真实硬件目标。

删除的文件：9 个非 X4 的 `sdkconfig.defaults.*`（xiao_esp32c3/c5/c6、
xiao_esp32s3/sense/plus、esp32c3/c5/s3）+ 裸 `sdkconfig.defaults`（XIAO
S3 遗留默认值）、已跟踪的 `sdkconfig.xiao_c3`/`sdkconfig.xiao_s3`、
`partitions_4mb.csv`/`partitions_8mb_ota.csv`（只有非 X4 板子用）。

简化的构建/CMake 逻辑——12.9 里那套"$ENV{ESPCLAW_BOARD} 才能穿透 ESP-IDF
早期扩展沙盒"的复杂手法，存在的唯一理由是要在多板之间隔离；board 只剩一
块之后，这层隔离本身就不再需要了：

- `build.sh` 去掉整个板子 `case` 分支和 `$1` 板名参数，直接写死
  `esp32c3` / `sdkconfig.defaults.xteink_x4`；不再 `export`/`-D`
  `ESPCLAW_BOARD`。
- 顶层 `CMakeLists.txt`：`EXTRA_COMPONENT_DIRS` 无条件设为
  `board_components`，去掉 `if(ESPCLAW_BOARD STREQUAL "xteink_x4")`。
- `main/CMakeLists.txt`：`REQUIRES` 无条件带上 `xteink_x4`，去掉整段
  `$ENV{ESPCLAW_BOARD}` 判断和配套注释。
- `board_components/xteink_x4/CMakeLists.txt`：去掉
  `if(NOT "$ENV{ESPCLAW_BOARD}" STREQUAL "xteink_x4") return()` 早退
  守卫——这个组件现在永远是构建的一部分，没有"其它板子"需要防它泄漏。

代码层面的简化（`main/platform.h`/`main/config.h`）：这两个文件原本按
`ESP32S3`/`ESP32C3`/`ESP32C5` 三路分支，S3 分支的
`ESPCLAW_HAS_WEBSOCKET`/`_HTTP_PROXY`/`_FILE_TOOLS`/`_LITTLEFS`/
`_HEARTBEAT`（先 grep 确认过，除了自己的宏定义外，`main/` 里没有任何代码
真正读它们——从来没实现过，只是预留的旗标）连带 `WS_PORT`/
`HEARTBEAT_INTERVAL_MS` 一起删掉；`platform.h` 收窄成单一 ESP32-C3、
无 PSRAM 分支（`#error` 兜底非 C3 目标）；`config.h` 里按
`ESPCLAW_HAS_PSRAM` 分叉的所有 buffer/stack size 常量收窄成 C3 那一档
数值（反正 `ESPCLAW_HAS_PSRAM` 现在恒为 0）。`CONFIG_ESPCLAW_CHANNEL_EINK`
这层 Kconfig 开关本身没动——这是板内的通道开关，不是板间隔离，用户没有
要求拿掉在 X4 上关闭 eink 通道的能力。

文档：`README.md`/`README.zh.md`/`BOARDS.md` 全部改写为 X4-only——去掉
多板对比表、`xiao_*`/`c3`/`c5`/`s3` 系列构建示例、PSRAM 档位对比表；
`README.zh.md` 此前从未同步过 X4 的工作（甚至没有 eink 通道/工具的记
录），这次一并补上，和英文版对齐。工具数从"20 个，X4 上 +7"改成统一
"27 个"，通道数从 10 改成 11（因为现在只有一种板子，不再需要区分"基础
20 个"和"X4 额外 7 个"）。

验证：`rm -rf build sdkconfig.xteink_x4 && ./build.sh build` 全新编译，
确认简化后的 CMake 逻辑仍然产出 `espclaw.bin`，`idf.py build` 退出码 0。

---

## Step 11: 驱动插件系统 (计划中)

### 11.1 设计目标

实现**运行时按需启用驱动**，无需重新编译即可支持新传感器。

### 11.2 架构设计

```
固件结构:
┌─────────────────────────────────────────────────────────┐
│                    固件 (~1MB)                           │
│  ┌──────────┬──────────┬──────────┬──────────┐         │
│  │ 核心系统  │ 驱动库   │ 工具系统  │ 配置管理  │         │
│  │ (200KB)  │ (100KB)  │ (50KB)   │ (10KB)    │         │
│  └──────────┴──────────┴──────────┴──────────┘         │
│                                                         │
│  预装驱动库:                                             │
│  温度: DS18B20, DHT11, DHT22, BME280, BMP280            │
│  控制: Servo, PWM, Relay                                 │
│  通信: I2C-Generic, SPI-Generic, UART-Generic, ADC      │
└─────────────────────────────────────────────────────────┘
```

### 11.3 代码结构

```c
// driver_registry.h
typedef struct {
    const char *name;           // "ds18b20"
    const char *description;    // "DS18B20温度传感器"
    const char *interface;      // "onewire", "i2c", "gpio", "pwm"
    int (*init)(int pin, void *config);
    int (*read)(float *value);
    int (*write)(float value);
    bool enabled;
} driver_t;

// 驱动注册表（编译时包含，运行时启用）
static driver_t driver_registry[] = {
    { "ds18b20", "DS18B20温度传感器", "onewire", ... },
    { "dht11", "DHT11温湿度", "gpio", ... },
    { "bme280", "BME280环境传感器", "i2c", ... },
    { "servo", "舵机控制", "pwm", ... },
    // ... 更多驱动
};
```

### 11.4 工作流程

```
用户: "我接了一个 DS18B20 到 GPIO 4"
    ↓
LLM: 调用 driver_enable("ds18b20", 4, NULL)
    ↓
系统: 初始化驱动 → 注册对应工具 → 保存配置到 NVS
    ↓
后续: 自动加载配置，无需重新配置
```

### 11.5 预装驱动列表

| 驱动 | 接口 | 占用 | 说明 |
|------|------|------|------|
| DS18B20 | OneWire | ~2KB | 温度传感器 |
| DHT11/DHT22 | GPIO | ~3KB | 温湿度 |
| BME280 | I2C | ~5KB | 环境传感器 |
| BMP280 | I2C | ~4KB | 气压传感器 |
| Servo | PWM | ~2KB | 舵机控制 |
| PWM | GPIO | ~1KB | LED/电机调速 |
| Relay | GPIO | ~0.5KB | 继电器 |
| ADC | GPIO | ~1KB | 模拟输入 |
| I2C-Generic | I2C | ~2KB | 通用 I2C |
| UART-Generic | UART | ~1KB | 通用串口 |

**预计总占用: ~25KB Flash**

### 11.6 配置持久化

```json
// NVS 存储的驱动配置
{
  "drivers": {
    "ds18b20": {
      "enabled": true,
      "pin": 4,
      "config": {}
    },
    "bme280": {
      "enabled": true,
      "i2c_addr": 0x76,
      "sda_pin": 8,
      "scl_pin": 9
    }
  }
}
```

### 11.7 优势

1. **无需重编译** - 驱动已预装，只需配置
2. **运行时启用** - 通过对话即可激活
3. **配置持久化** - 重启后自动恢复
4. **安全可靠** - 不涉及动态代码加载
5. **LLM 友好** - 自然语言即可控制硬件
