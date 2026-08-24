# ESPClaw

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![Language: C](https://img.shields.io/badge/Language-C-blue.svg)](main/)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-5.5-red.svg)](https://docs.espressif.com/projects/esp-idf/en/latest/)
[![Target](https://img.shields.io/badge/Target-Xteink%20X4%20(ESP32--C3)-green.svg)]()
[![Tools](https://img.shields.io/badge/Tools-27-orange.svg)]()
[![Channels](https://img.shields.io/badge/Channels-11-purple.svg)]()
[![Code](https://img.shields.io/badge/Code-8.5K%20lines-lightgrey.svg)]()

[中文文档](README.zh.md)

Pure C AI assistant firmware for the [Xteink X4](https://github.com/Free-Ink/freeink-sdk)
e-ink reader (ESP32-C3, 16MB flash, no PSRAM). Runs a ReAct agent with 27
tools and 11 notification channels — including an on-device e-ink screen
channel driven by the FreeInk SDK.

<p align="center">
  <img src="media/wechat_group.JPG" width="180" alt="WeChat Group QR Code">
</p>

## Demo

[Serial](https://github.com/user-attachments/assets/4ca20a3d-8336-4232-ae38-6b1f12aa64bc)

[chat](https://github.com/user-attachments/assets/6e035a13-102d-4a67-9170-0a83a2695f84)

### Persistent Memory

ESPClaw remembers user preferences across reboots via NVS storage:

<img src="media/memory.png" width="80%" alt="Memory demo - LLM remembers user name">

### MQTT Channel

ESPClaw supports bidirectional MQTT communication for IoT integration (Home Assistant, Node-RED, etc.):

<img src="media/espc5_mqtt.png" width="80%" alt="MQTT demo with MQTTX">

## Target

| Target | Cores | SRAM | PSRAM | Flash | Display |
|--------|-------|------|-------|-------|---------|
| Xteink X4 (ESP32-C3) | 1 | 400KB | No | 16MB DIO | SSD1677 800×480 e-paper |

See [BOARDS.md](BOARDS.md) for the full FreeInk SDK integration writeup —
pin assignments, SD card sharing, screen rendering, BLE keyboard pairing, and
current verification status (**compiled and build-verified, not yet
flash-tested on real hardware**).

## Quick Start

### Using Build Script (Recommended)

```bash
git submodule update --init --recursive   # fetch freeink-sdk + SdFat
./build.sh build   # compile only, confirm it builds
./build.sh flash   # flash once you have real hardware
```

### Manual Build

```bash
idf.py -D SDKCONFIG=sdkconfig.xteink_x4 -D SDKCONFIG_DEFAULTS=sdkconfig.defaults.xteink_x4 set-target esp32c3

# Configure
idf.py -D SDKCONFIG=sdkconfig.xteink_x4 menuconfig
# -> ESPClaw Configuration -> LLM Settings (API key, model, etc.)
# -> ESPClaw Configuration -> Channels -> Enable MQTT (optional)
# -> ESPClaw Configuration -> Channels -> Telegram (optional)

# Build, flash, and monitor
idf.py -D SDKCONFIG=sdkconfig.xteink_x4 build flash monitor
```

## LLM Configuration

Supports **any OpenAI-compatible API endpoint** plus official Anthropic API.

### Backends

| Backend | Wire Format | Default Endpoint |
|---------|-------------|-----------------|
| Anthropic | Messages API | `api.anthropic.com/v1/messages` |
| OpenAI | Chat Completions | `api.openai.com/v1/chat/completions` |
| OpenRouter | OpenAI-compatible | `openrouter.ai/api/v1/chat/completions` |
| Ollama | OpenAI-compatible | `localhost:11434/v1/chat/completions` |
| **Custom** | OpenAI-compatible | any URL you set |

Tested with: GPT-4o-mini, Claude 3 Haiku, GLM-4.5, DeepSeek, Qwen, etc.

### Custom LLM Example (GLM)

```bash
idf.py menuconfig
# -> ESPClaw Configuration -> LLM Settings
#    -> LLM Backend: Custom (OpenAI-compatible)
#    -> API Key: your_glm_api_key
#    -> Base URL: https://open.bigmodel.cn/api/paas/v4/chat/completions
#    -> Model name: glm-4-flash
```

## Features

### Built-in Tools (27)

| Category | Tools | Count |
|----------|-------|-------|
| GPIO | `gpio_write`, `gpio_read`, `gpio_read_all`, `delay` | 4 |
| Memory | `memory_set`, `memory_get`, `memory_delete`, `memory_list` | 4 |
| Cron | `cron_schedule`, `cron_list`, `cron_cancel`, `cron_cancel_all` | 4 |
| Time | `get_time`, `set_timezone` | 2 |
| System | `get_diagnostics`, `get_version` | 2 |
| Persona | `set_persona`, `get_persona` | 2 |
| Network | `wifi_scan`, `get_network_info` | 2 |
| SD card | `sd_write_file`, `sd_read_file`, `sd_list_files`, `sd_delete_file` | 4 |
| E-ink screen | `display_screen`, `update_screen`, `close_screen` | 3 |

`memory_*` is backed by the SD card instead of NVS (see
[BOARDS.md](BOARDS.md)) — larger values, real deletion, same tool names and
schemas everywhere else. `display_screen`/`update_screen`/`close_screen` let
the agent compose an entire screen — headers, navigable lists, footer
buttons, text, a built-in icon, an SD-card picture — in one call, using the
*same* JSON schema FreeInk's own offline "Generated Screens" tool
(`freeink-sdk`'s `gen_screen.py`, see
[docs/freeink-ui.md#generated-screens](https://github.com/Free-Ink/freeink-sdk/blob/main/docs/freeink-ui.md#generated-screens))
compiles into a fixed screen — except this board interprets it at *runtime*
(`board_components/xteink_x4/src/screen_json.cpp`), so the agent composes a new
screen every turn instead of picking among ones someone pre-compiled. List
navigation (UP/DOWN) and selection focus are handled entirely on-device by
FreeInk's own UI stack — only a CONFIRM/footer-button selection round-trips
back to the agent, as an inbound message naming whichever `action` the
screen declared. Icons (an ESPClaw-only schema extension, `"icon"` on a list
item) are a fixed set of 28 rasterized once offline from
[Lucide](https://github.com/lucide-icons/lucide) SVGs and compiled into
flash — no on-device SVG rendering. `get_diagnostics` reports richer heap
stats (largest free block, all-time low-water mark) via FreeInk's
`MemoryManager`, on top of raw free bytes. And `xteink_x4` can pair with an
external BLE keyboard (FreeInk's `BleKeyboardHost`, a NimBLE central — hold
BACK+CONFIRM together to enter pairing, a device-local flow, not an agent
tool) for the eink channel's first real free-text chat input path.

### Notification Channels (11)

> **Status:** Serial, Telegram, and MQTT are fully tested. Other channels are compiled and structurally complete but not yet verified on real hardware/services.

| Channel | Type | Protocol | Status |
|---------|------|----------|--------|
| Serial | Bidirectional | UART console (always on) | **Verified** |
| Telegram | Bidirectional | Bot API long polling | **Verified** |
| MQTT | Bidirectional | IoT standard (Home Assistant / Node-RED) | **Verified** |
| DingTalk | Outbound | Webhook + HMAC signature | WIP |
| Discord | Outbound | Webhook | WIP |
| Slack | Outbound | Incoming Webhook | WIP |
| WeCom | Outbound | Enterprise WeChat bot | WIP |
| Lark | Outbound | Feishu bot + signature | WIP |
| Pushplus | Outbound | Unified push service | WIP |
| Bark | Outbound | iOS push notification | WIP |
| E-ink | Bidirectional | On-device display + buttons + SD card + paired BLE keyboard via [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk) | WIP, unverified on hardware |

All channels are conditionally compiled via `CONFIG_ESPCLAW_CHANNEL_xxx`. See
[BOARDS.md](BOARDS.md) for how the e-ink channel is wired up and its current
verification status.

## MQTT Configuration

### Enable MQTT Channel

```bash
idf.py menuconfig
# -> ESPClaw Configuration -> Channels
#    -> [*] Enable MQTT Channel
#    -> MQTT Broker URL: mqtt://broker.emqx.io
#    -> MQTT Username: (leave empty for anonymous)
#    -> MQTT Password: (leave empty for anonymous)
```

### MQTT Topics

ESPClaw uses the following topic pattern:

| Direction | Topic Pattern |
|-----------|---------------|
| Subscribe (receive commands) | `espclaw/{client_id}/cmd` |
| Publish (send responses) | `espclaw/{client_id}/response` |

The `{client_id}` is auto-generated from MAC address, e.g., `espclaw_feffe2`.

### Test with MQTTX

1. Install MQTTX: `brew install --cask mqttx`
2. Connect to `mqtt://broker.emqx.io:1883`
3. Subscribe to: `espclaw/+/response` (or specific client ID)
4. Publish to: `espclaw/{client_id}/cmd` with message like "Hello"

### Test with Command Line

```bash
# Install mosquitto clients
brew install mosquitto

# Subscribe to ESP32 responses
mosquitto_sub -h broker.emqx.io -t "espclaw/+/response" -v

# Send command to ESP32 (replace {client_id} with actual ID from serial log)
mosquitto_pub -h broker.emqx.io -t "espclaw/espclaw_feffe2/cmd" -m "你好"
```

### Public MQTT Brokers

| Broker | URL | Notes |
|--------|-----|-------|
| EMQX | `mqtt://broker.emqx.io` | Recommended, no auth required |
| Mosquitto | `mqtt://test.mosquitto.org` | Alternative |
| HiveMQ | `mqtt://broker.hivemq.com` | Alternative |

For production, use your own MQTT broker or cloud service (AWS IoT, Azure IoT, etc.) with TLS (`mqtts://`).

### Scheduled Tasks

Natural language scheduling with second-level precision:
```
espclaw> remind me every 15 seconds to check
espclaw> remind me every day at 9am to stand up
espclaw> remind me in 30 minutes to check the oven
```

### Serial CLI

| Command | Description |
|---------|-------------|
| `/help` | Show available commands |
| `/tools` | List registered tools |
| `/heap` | Show free heap memory |
| `/gpio` | Show allowed GPIO pin range |
| `/reset` | Software reset |

## Architecture

```
+---------------------------------------------------------------------+
|                        Channels (conditional)                        |
|  Serial | Telegram | MQTT | DingTalk | Discord | Slack | ...       |
+-----------------------------+---------------------------------------+
                              |
                    +---------v---------+
                    |   Message Bus     | FreeRTOS Queue
                    |  inbound/outbound |
                    +---------+---------+
                              |
                    +---------v---------+
                    |   Agent Loop      | ReAct cycle
                    |  Session + Context|
                    +---------+---------+
                              |
        +---------------------+---------------------+
        |                     |                     |
+-------v-------+    +-------v--------+    +-------v------+
|    Provider   |    |  Tool Registry |    |   Service    |
|  Anthropic    |    |  27 tools      |    |  cron        |
|  OpenAI       |    |  GPIO/Memory/  |    |  ratelimit   |
|  Ollama       |    |  Cron/Network  |    |  wifi_mgr    |
+---------------+    +-------+--------+    +--------------+
                             |
                    +--------v--------+
                    |      HAL        | Safety guardrails
                    |  GPIO guardrail |
                    +-----------------+
```

### Code Stats

- **~9,400 lines** of pure C in `main/` (plus the FreeInk/Arduino C++ bridge
  in `board_components/xteink_x4/`)
- **0 dependencies** on third-party AI libraries
- Binary size: ~1.35MB (32% of the 2MB app partition free — see
  `partitions_16mb.csv`)

### File Structure

```
main/
├── main.c                    # Entry point
├── config.h                  # Compile-time constants
├── platform.h                # ESP32-C3 platform capabilities
├── messages.h                # Message queue types
├── agent/
│   ├── agent_loop.c          # ReAct loop + tool dispatch
│   ├── session.h/.c          # Conversation history
│   ├── context_builder.h/.c  # System prompt assembly
│   └── persona.h/.c          # AI personality system
├── channel/
│   ├── channel.h             # Channel vtable interface
│   ├── channel_serial.c      # Serial console
│   ├── channel_telegram.c    # Telegram Bot (long polling)
│   ├── telegram_helpers.h/.c # Telegram utility functions
│   ├── channel_mqtt.c        # MQTT IoT channel
│   ├── channel_dingtalk.c    # DingTalk webhook
│   ├── channel_discord.c     # Discord webhook
│   ├── channel_slack.c       # Slack webhook
│   ├── channel_wecom.c       # WeCom (Enterprise WeChat)
│   ├── channel_lark.c        # Lark/Feishu
│   ├── channel_pushplus.c    # Pushplus
│   └── channel_bark.c        # iOS push (Bark)
├── provider/
│   ├── provider.h            # Provider vtable
│   ├── provider_anthropic.c  # Anthropic Messages API
│   └── provider_openai.c     # OpenAI/OpenRouter/Ollama
├── tool/
│   ├── tool.h                # Tool interface
│   ├── tool_registry.h/.c    # Registration + dispatch
│   ├── builtin_tools.def     # X-macro tool table
│   ├── tool_gpio.c           # GPIO tools (4)
│   ├── tool_memory.c         # Memory tools (4)
│   ├── tool_cron.c           # Cron + Time tools (6)
│   ├── tool_system.c         # System tools (2)
│   ├── tool_persona.c        # Persona tools (2)
│   └── tool_network.c        # Network tools (2)
├── bus/
│   └── message_bus.h/.c      # Inbound/outbound queues
├── service/
│   ├── cron_service.h/.c     # Task scheduler
│   └── ratelimit.h/.c        # API rate limiting
├── mem/
│   ├── nvs_manager.h/.c      # NVS key-value storage
│   ├── kv_store.h            # memory_* storage seam (NVS vs SD-backed)
│   ├── kv_store_nvs.c        # fallback backend (if the e-ink channel is disabled)
│   └── kv_store_sd.c         # default on X4: one file per key on SD card
└── hal/
    └── hal_gpio.h/.c         # GPIO HAL + safety guardrails
```

`main/` also has `tool/tool_sd.c` (generic SD file tools) and
`agent/session_store_sd.h/.c` (conversation history persisted to
`/espclaw/session.jsonl`) — see [BOARDS.md](BOARDS.md). The FreeInk/Arduino
C++ bridge itself (display driver, input, battery, BLE keyboard, screen JSON
interpreter) lives in `board_components/xteink_x4/`, kept separate from
`main/`'s pure-C code — see its own `CMakeLists.txt` for why.

### Troubleshooting

**WiFi Connection Failed (reason=201):**

1. **Stale NVS config** - Old WiFi credentials in NVS override new settings
   ```bash
   idf.py -D SDKCONFIG=sdkconfig.xteink_x4 erase-flash
   ```

2. **5GHz network** - ESP32 only supports 2.4GHz, ensure your router has 2.4GHz band

3. **SSID not visible** - Verify network name is correct (case-sensitive)

**Quick test:** Use your phone's hotspot (enable "Maximize Compatibility" on iPhone) to verify the code works.

## Development Plan

See [PLAN.md](PLAN.md) for the incremental roadmap.

## License

MIT
