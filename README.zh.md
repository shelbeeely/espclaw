# ESPClaw

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![语言: C](https://img.shields.io/badge/语言-C-blue.svg)](main/)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-5.5-red.svg)](https://docs.espressif.com/projects/esp-idf/en/latest/)
[![目标芯片](https://img.shields.io/badge/目标-Xteink%20X4%20(ESP32--C3)-green.svg)]()
[![工具](https://img.shields.io/badge/工具-27个-orange.svg)]()
[![通道](https://img.shields.io/badge/通道-11个-purple.svg)]()
[![代码量](https://img.shields.io/badge/代码-8.5K行-lightgrey.svg)]()

[English](README.md)

基于 ESP-IDF 5.5 的纯 C AI 助手固件，专为 [Xteink X4](https://github.com/Free-Ink/freeink-sdk)
电子纸阅读器打造（ESP32-C3，16MB Flash，无 PSRAM）。运行一个 ReAct Agent，
27 个工具 + 11 个通知通道——其中包括一个由 FreeInk SDK 驱动的设备端电子纸
屏幕通道。

<p align="center">
  <img src="media/wechat_group.JPG" width="180" alt="微信群二维码">
</p>

## 演示

<video src="https://github.com/tianrking/espclaw/raw/main/media/esp32c5.mp4" width="100%" controls></video>

### 持久记忆

ESPClaw 通过 NVS 存储在重启后仍能记住用户偏好：

<img src="media/memory.png" width="80%" alt="Memory demo - LLM 记住用户名">

### MQTT 通道

ESPClaw 支持双向 MQTT 通信，可对接 Home Assistant、Node-RED 等 IoT 平台：

<img src="media/espc5_mqtt.png" width="80%" alt="MQTT demo 与 MQTTX 交互">

## 目标硬件

| 目标 | 核心数 | SRAM | PSRAM | Flash | 显示屏 |
|------|--------|------|-------|-------|--------|
| Xteink X4 (ESP32-C3) | 1 | 400KB | 无 | 16MB DIO | SSD1677 800×480 电子纸 |

完整的 FreeInk SDK 集成说明（引脚分配、SD 卡共享总线、屏幕渲染、BLE 键盘配对，
以及当前的验证状态）见 [BOARDS.md](BOARDS.md)。**编译已通过验证，尚未在真机
上烧录测试。**

## 快速开始

### 使用构建脚本（推荐）

```bash
git submodule update --init --recursive   # 拉取 freeink-sdk + SdFat
./build.sh build   # 先只编译，确认能过
./build.sh flash   # 确认硬件在手后再烧录
```

### 手动构建

```bash
idf.py -D SDKCONFIG=sdkconfig.xteink_x4 -D SDKCONFIG_DEFAULTS=sdkconfig.defaults.xteink_x4 set-target esp32c3

# 配置
idf.py -D SDKCONFIG=sdkconfig.xteink_x4 menuconfig
# -> ESPClaw Configuration -> LLM Settings（API Key、模型等）
# -> ESPClaw Configuration -> Channels -> Enable MQTT（可选）
# -> ESPClaw Configuration -> Channels -> Telegram（可选）

# 编译、烧录、监控
idf.py -D SDKCONFIG=sdkconfig.xteink_x4 build flash monitor
```

## LLM 配置

支持**任何 OpenAI 兼容的 API 端点**以及官方 Anthropic API。

### 支持的后端

| 后端 | 协议格式 | 默认端点 |
|------|----------|---------|
| Anthropic | Messages API | `api.anthropic.com/v1/messages` |
| OpenAI | Chat Completions | `api.openai.com/v1/chat/completions` |
| OpenRouter | OpenAI 兼容 | `openrouter.ai/api/v1/chat/completions` |
| Ollama | OpenAI 兼容 | `localhost:11434/v1/chat/completions` |
| **Custom** | OpenAI 兼容 | 任意 URL |

已测试：GPT-4o-mini、Claude 3 Haiku、GLM-4.5、DeepSeek、Qwen 等。

### 自定义 LLM 示例（GLM 智谱）

```bash
idf.py menuconfig
# -> ESPClaw Configuration -> LLM Settings
#    -> LLM Backend: Custom (OpenAI-compatible)
#    -> API Key: your_glm_api_key
#    -> Base URL: https://open.bigmodel.cn/api/paas/v4/chat/completions
#    -> Model name: glm-4-flash
```

## 功能特性

### 内置工具（27 个）

| 分类 | 工具 | 数量 |
|------|------|------|
| GPIO | `gpio_write`, `gpio_read`, `gpio_read_all`, `delay` | 4 |
| 内存 | `memory_set`, `memory_get`, `memory_delete`, `memory_list` | 4 |
| 定时 | `cron_schedule`, `cron_list`, `cron_cancel`, `cron_cancel_all` | 4 |
| 时间 | `get_time`, `set_timezone` | 2 |
| 系统 | `get_diagnostics`, `get_version` | 2 |
| 人格 | `set_persona`, `get_persona` | 2 |
| 网络 | `wifi_scan`, `get_network_info` | 2 |
| SD 卡 | `sd_write_file`, `sd_read_file`, `sd_list_files`, `sd_delete_file` | 4 |
| 电子纸屏幕 | `display_screen`, `update_screen`, `close_screen` | 3 |

`memory_*` 由 SD 卡而不是 NVS 存储（见 [BOARDS.md](BOARDS.md)）——更大的
value 上限、真正的删除，工具名和 schema 跟其它情况完全一样。
`display_screen`/`update_screen`/`close_screen` 让 agent 一次调用就设计出
一整屏内容——标题、可导航的列表、底部按钮、文字、内置图标、SD 卡图片——用的
是 FreeInk 自己离线的"Generated Screens"工具（`freeink-sdk` 的
`gen_screen.py`）编译进固定屏幕所用的**同一套** JSON schema，只不过这块板
子是在**运行时**解释它（`board_components/xteink_x4/src/screen_json.cpp`），
所以 agent 每轮对话都能设计一屏新内容，而不是从预编译好的几屏里挑一个。
列表导航（上/下）和选中焦点完全在设备本地由 FreeInk 自己的 UI 栈处理——只有
按下 CONFIRM/底部按钮选中时才会回传给 agent，作为一条声明了 `action` 的
inbound 消息。图标（ESPClaw 自己扩展的 schema 字段，列表项上的 `"icon"`）
是离线一次性从 [Lucide](https://github.com/lucide-icons/lucide) SVG 生成
的 28 个固定图标，编译进 Flash——设备上不做 SVG 渲染。`get_diagnostics`
通过 FreeInk 的 `MemoryManager` 上报更丰富的堆统计（最大连续空闲块、开机
以来的历史最低空闲字节数），在原始空闲字节数之上。X4 还能和外部 BLE 键盘
配对（FreeInk 的 `BleKeyboardHost`，一个 NimBLE central——长按 BACK+CONFIRM
进入配对，一个设备本地流程，不是 agent 工具），这是 eink 通道第一条真正的
自由文本聊天输入路径。

### 通知通道（11 个）

> **状态说明：** Serial、Telegram 和 MQTT 已完整测试并稳定运行。其他通道代码结构完整，但尚未在真实服务/硬件上验证。

| 通道 | 类型 | 协议 | 状态 |
|------|------|------|------|
| Serial | 双向 | UART 串口控制台（默认启用）| **已验证** |
| Telegram | 双向 | Bot API 长轮询 | **已验证** |
| MQTT | 双向 | IoT 标准协议（Home Assistant / Node-RED）| **已验证** |
| 钉钉 | 单向发送 | Webhook + HMAC 签名 | 开发中 |
| Discord | 单向发送 | Webhook | 开发中 |
| Slack | 单向发送 | Incoming Webhook | 开发中 |
| 企业微信 | 单向发送 | 群机器人 Webhook | 开发中 |
| 飞书 | 单向发送 | 机器人 + 签名验证 | 开发中 |
| Pushplus | 单向发送 | 统一推送服务 | 开发中 |
| Bark | 单向发送 | iOS 推送通知 | 开发中 |
| 电子纸 | 双向 | 设备端屏幕 + 按键 + SD 卡 + 配对 BLE 键盘，基于 [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk) | 开发中，未经实机验证 |

所有通道通过 `CONFIG_ESPCLAW_CHANNEL_xxx` 条件编译按需启用。电子纸通道的
接入方式和当前验证状态见 [BOARDS.md](BOARDS.md)。

## MQTT 配置

### 启用 MQTT 通道

```bash
idf.py menuconfig
# -> ESPClaw Configuration -> Channels
#    -> [*] Enable MQTT Channel
#    -> MQTT Broker URL: mqtt://broker.emqx.io
#    -> MQTT Username:（匿名访问留空）
#    -> MQTT Password:（匿名访问留空）
```

### MQTT Topic 格式

ESPClaw 使用以下 topic 模式：

| 方向 | Topic 模式 |
|------|------------|
| 订阅（接收命令）| `espclaw/{client_id}/cmd` |
| 发布（发送响应）| `espclaw/{client_id}/response` |

`{client_id}` 从 MAC 地址自动生成，例如 `espclaw_feffe2`。

### 使用 MQTTX 测试

1. 安装 MQTTX: `brew install --cask mqttx`
2. 连接到 `mqtt://broker.emqx.io:1883`
3. 订阅: `espclaw/+/response`（或具体 client ID）
4. 发送到: `espclaw/{client_id}/cmd`，消息内容如 "你好"

### 使用命令行测试

```bash
# 安装 mosquitto 客户端
brew install mosquitto

# 订阅 ESP32 的响应
mosquitto_sub -h broker.emqx.io -t "espclaw/+/response" -v

# 发送命令到 ESP32（{client_id} 从串口日志中查看）
mosquitto_pub -h broker.emqx.io -t "espclaw/espclaw_feffe2/cmd" -m "你好"
```

### 公共 MQTT Broker

| Broker | URL | 说明 |
|--------|-----|------|
| EMQX | `mqtt://broker.emqx.io` | 推荐，无需认证 |
| Mosquitto | `mqtt://test.mosquitto.org` | 备选 |
| HiveMQ | `mqtt://broker.hivemq.com` | 备选 |

生产环境建议使用自建 MQTT Broker 或云服务（AWS IoT、Azure IoT 等），并启用 TLS（`mqtts://`）。

### 定时任务

支持自然语言创建定时任务，秒级精度：
```
espclaw> 每15秒提醒我检查
espclaw> 每天早上9点提醒我站起来
espclaw> 30分钟后提醒我查看烤箱
```

### 串口命令

| 命令 | 说明 |
|------|------|
| `/help` | 显示可用命令 |
| `/tools` | 列出已注册工具 |
| `/heap` | 显示剩余堆内存 |
| `/gpio` | 显示允许的 GPIO 引脚范围 |
| `/reset` | 软件重启 |

## 架构概述

```
+---------------------------------------------------------------------+
|                        Channels (条件编译)                             |
|  Serial | Telegram | MQTT | 钉钉 | Discord | Slack | 电子纸 | ...    |
+-----------------------------+---------------------------------------+
                              |
                    +---------v---------+
                    |   Message Bus     | FreeRTOS Queue
                    |  inbound/outbound |
                    +---------+---------+
                              |
                    +---------v---------+
                    |   Agent Loop      | ReAct 循环
                    |  Session + Context|
                    +---------+---------+
                              |
        +---------------------+---------------------+
        |                     |                     |
+-------v-------+    +-------v--------+    +-------v------+
|    Provider   |    |  Tool Registry |    |   Service    |
|  Anthropic    |    |  27 个工具     |    |  cron        |
|  OpenAI       |    |  GPIO/Memory/  |    |  ratelimit   |
|  Ollama       |    |  Cron/Network  |    |  wifi_mgr    |
+---------------+    +-------+--------+    +--------------+
                             |
                    +--------v--------+
                    |      HAL        | 安全护栏
                    |  GPIO 白名单    |
                    +-----------------+
```

### 代码统计

- **约 9,400 行**纯 C 代码（`main/`），另外 `board_components/xteink_x4/`
  是 FreeInk/Arduino 的 C++ 桥接代码
- **零依赖**第三方 AI 库
- 固件大小：~1.35MB（2MB app 分区剩余 32%，见 `partitions_16mb.csv`）

### 文件结构

```
main/
├── main.c                    # 入口
├── config.h                  # 编译时常量
├── platform.h                # ESP32-C3 平台能力定义
├── messages.h                # 消息队列类型
├── agent/
│   ├── agent_loop.c          # ReAct 循环 + 工具调度
│   ├── session.h/.c          # 对话历史
│   ├── context_builder.h/.c  # 系统提示词组装
│   ├── persona.h/.c          # AI 人格系统
│   └── session_store_sd.h/.c # 对话历史持久化到 SD 卡
├── channel/
│   ├── channel.h             # Channel vtable 接口
│   ├── channel_serial.c      # 串口控制台
│   ├── channel_telegram.c    # Telegram Bot（长轮询）
│   ├── telegram_helpers.h/.c # Telegram 工具函数
│   ├── channel_mqtt.c        # MQTT IoT 通道
│   ├── channel_dingtalk.c    # 钉钉 Webhook
│   ├── channel_discord.c     # Discord Webhook
│   ├── channel_slack.c       # Slack Webhook
│   ├── channel_wecom.c       # 企业微信
│   ├── channel_lark.c        # 飞书
│   ├── channel_pushplus.c    # Pushplus
│   ├── channel_bark.c        # iOS 推送 (Bark)
│   ├── channel_eink.c        # 电子纸通道
│   └── ble_pairing.h/.c      # BLE 键盘配对流程
├── provider/
│   ├── provider.h            # Provider vtable
│   ├── provider_anthropic.c  # Anthropic Messages API
│   └── provider_openai.c     # OpenAI/OpenRouter/Ollama
├── tool/
│   ├── tool.h                # Tool 接口
│   ├── tool_registry.h/.c    # 注册 + 调度
│   ├── builtin_tools.def     # X-macro 工具表
│   ├── tool_gpio.c           # GPIO 工具 (4)
│   ├── tool_memory.c         # 内存工具 (4)
│   ├── tool_cron.c           # 定时 + 时间工具 (6)
│   ├── tool_system.c         # 系统工具 (2)
│   ├── tool_persona.c        # 人格工具 (2)
│   ├── tool_network.c        # 网络工具 (2)
│   ├── tool_sd.c              # SD 卡文件工具 (4)
│   └── tool_eink_draw.c       # 电子纸屏幕工具 (3)
├── bus/
│   └── message_bus.h/.c      # 入站/出站队列
├── service/
│   ├── cron_service.h/.c     # 任务调度器
│   └── ratelimit.h/.c        # API 速率限制
├── mem/
│   ├── nvs_manager.h/.c      # NVS 键值存储
│   ├── kv_store.h            # memory_* 存储接口（NVS / SD 两种后端）
│   ├── kv_store_nvs.c        # 备用后端（电子纸通道被关闭时）
│   └── kv_store_sd.c         # X4 默认后端：一个 key 一个 SD 卡文件
└── hal/
    └── hal_gpio.h/.c         # GPIO HAL + 安全护栏
```

FreeInk/Arduino 的 C++ 桥接代码（显示驱动、按键、电池、BLE 键盘、屏幕 JSON
解释器）单独放在 `board_components/xteink_x4/`，和 `main/` 的纯 C 代码分开——
原因见该目录自己的 `CMakeLists.txt`。

## WiFi 与故障排查

**WiFi 连接失败 (reason=201)：**

1. **旧配置干扰** - NVS 中保存的旧 WiFi 配置会覆盖新设置
   ```bash
   idf.py -D SDKCONFIG=sdkconfig.xteink_x4 erase-flash
   ```

2. **5GHz 网络** - ESP32 只支持 2.4GHz，确认路由器有 2.4GHz 频段

3. **SSID 不可见** - 确认网络名称正确（区分大小写）

**测试建议：** 用手机热点（开启"最大兼容性"模式）验证代码是否正常工作。

## 开发计划

详见 [PLAN.md](PLAN.md)，包含完整的增量开发路线图。

## License

MIT
