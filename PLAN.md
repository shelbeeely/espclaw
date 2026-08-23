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
- [x] Step 12 — Xteink X4 移植（FreeInk SDK 显示/按键/SD 卡/FreeInkUI 屏幕绘制/内置图标，⚠️ 未经实机验证）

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

## Step 12: Xteink X4 移植 (已完成，⚠️ 未经实机验证)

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
