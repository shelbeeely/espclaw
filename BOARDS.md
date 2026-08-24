# ESPClaw 板级配置指南

## 支持的开发板

### Seeed XIAO 系列（官方规格）

| 板子 | 芯片 | Flash | PSRAM | 特性 | 配置文件 |
|------|------|-------|-------|------|----------|
| XIAO ESP32C3 | C3 | 4MB | ❌ 无 | 基础版 | `sdkconfig.defaults.xiao_esp32c3` |
| XIAO ESP32C5 | C5 | 8MB | ✅ 8MB Quad | WiFi 6 | `sdkconfig.defaults.xiao_esp32c5` |
| XIAO ESP32C6 | C6 | 4MB | ❌ 无 | WiFi 6 | `sdkconfig.defaults.xiao_esp32c6` |
| **XIAO ESP32S3** | S3 | **8MB** | ✅ 8MB Octal | 标准版 | `sdkconfig.defaults.xiao_esp32s3` |
| **XIAO ESP32S3 Sense** | S3 | **8MB** | ✅ 8MB Octal | 摄像头+SD卡 | `sdkconfig.defaults.xiao_esp32s3_sense` |
| **XIAO ESP32S3 Plus** | S3 | **16MB** | ✅ 8MB Octal | 大容量 | `sdkconfig.defaults.xiao_esp32s3_plus` |

### 通用 ESP32 开发板

| 板子 | 芯片 | Flash | PSRAM | 配置文件 |
|------|------|-------|-------|----------|
| ESP32-C3 DevKit | C3 | 4MB | 无 | `sdkconfig.defaults.esp32c3` |
| ESP32-C5 DevKit | C5 | 4MB | 无 | `sdkconfig.defaults.esp32c5` |
| ESP32-S3 DevKit | S3 | 4MB | 无 | `sdkconfig.defaults.esp32s3` |

### Xteink X4 e-ink 阅读器（FreeInk SDK，⚠️ 未经实机验证）

| 板子 | 芯片 | Flash | 显示屏 | 配置文件 |
|------|------|-------|--------|----------|
| Xteink X4 | C3 | 16MB DIO | SSD1677 800x480 e-paper | `sdkconfig.defaults.xteink_x4` |

Xteink X4 是一台基于 ESP32-C3 的电子纸阅读器硬件。ESPClaw 通过
[FreeInk SDK](https://github.com/Free-Ink/freeink-sdk)（一个硬件无关的电子纸固件
SDK）驱动其 SSD1677/UC8179 显示屏、ADC 电阻梯形按键、电池 ADC 和 **SD 卡**，并
新增了一个 `eink` 通道：agent 的回复会渲染到屏幕上，CONFIRM 键触发一次状态查
询，BACK 键让屏幕休眠。agent 还可以用 `display_screen`/`update_screen`/
`close_screen` 三个工具自己设计整屏内容（列表、按钮、图标、SD 卡图片等），
见下文"屏幕绘制能力"。

**架构说明**：FreeInk SDK 是基于 Arduino-ESP32 核心的 C++ 库，而 ESPClaw 主体
是纯 C 的原生 ESP-IDF 项目。集成方式是：

- `third_party/freeink-sdk` — FreeInk SDK 的 git 子模块。
- `third_party/SdFat` — FreeInk 的 `SDCardManager` 依赖的外部 Arduino 库
  [greiman/SdFat](https://github.com/greiman/SdFat)（MIT 协议），FreeInk 自己
  的仓库里不包含它，单独作为子模块引入。两个子模块首次构建前都需要
  `git submodule update --init --recursive`。
- `board_components/xteink_x4/` — ESPClaw 自己编写的桥接组件：用 CMake 把 FreeInk 的
  `BoardConfig` / `FreeInkDisplay` / `InputManager` / `BatteryMonitor` /
  `XteinkDetect` / `SDCardManager` 库（加上 SdFat）包装成 ESP-IDF 组件（上游只
  提供 PlatformIO 的 `library.json`，没有 CMakeLists.txt），并通过 IDF
  Component Manager 依赖 `espressif/arduino-esp32` 组件。对外只暴露两个纯 C
  头文件 `hal_eink.h`/`hal_sd.h`，`main/` 里的代码只需要包含这两个头文件，完
  全不需要知道背后是 C++ / Arduino。
- 这个组件目录**只有在** `./build.sh xteink_x4`（即 `-D
  ESPCLAW_BOARD=xteink_x4`）时才会被顶层 `CMakeLists.txt` 的
  `EXTRA_COMPONENT_DIRS` 发现；其他所有板子的构建完全看不到它，也不会拉取
  Arduino-ESP32/SdFat 依赖，固件体积和依赖树都不受影响。
- 屏幕绘制走 FreeInk 自己的 UI 库 `FreeInkUI`（含内置 Noto Sans 字体，零配
  置即可用）+ `FreeInkApp`（屏幕切换/输入路由的运行时）——见下文"屏幕绘制
  能力"。ESPClaw 早期手搓的 5x7 位图字体已删除，被 `FreeInkUI` 自带字体取
  代。
- **SD 卡为什么必须走 FreeInk 的 `SDCardManager`，而不是 ESP-IDF 原生的
  `esp_vfs_fat_sdspi_mount()`**：X4 的 SD 卡和显示屏共用同一条 SPI 总线
  （`BoardConfig.h` 里 SD 的 `sclk`/`mosi` 是 `PIN_UNASSIGNED`，复用显示屏的
  SCLK8/MOSI10，只有 MISO7/CS12 是 SD 独有的）。ESP-IDF 原生驱动会在同一个物
  理 SPI 外设上再初始化一条独立总线，和显示屏的 Arduino `SPIClass` 冲突；
  `SDCardManager` + SdFat 的默认 Arduino SPI 驱动则复用同一个 `SPI` 对象，并
  且 `SDCardManager::begin()` 自己会在探测 SD 卡前把显示屏的 CS 拉高——这正是
  FreeInk 为这种共享总线场景设计的。

**新增的存储能力**（同样只在 `xteink_x4` 上生效，其它板子行为完全不变）：

- `memory_set`/`memory_get`/`memory_delete`/`memory_list` 四个工具在这块板
  子上改为写 SD 卡（`/espclaw/mem/<key>.kv`，一个 key 一个文件），不再用
  NVS：突破了 NVS 15 字符 key / 512 字节 value 的上限（SD 上限见
  `SD_KV_MAX_VALUE_LEN`，`config.h`），而且 `memory_delete` 是真删除文件，
  不再是 NVS 那种"写空字符串"的假删除。其它板子的 `memory_*` 工具行为
  100% 不变（见 `main/mem/kv_store.h` 这层薄的存储后端接口）。
- 新增 4 个通用文件工具：`sd_write_file`/`sd_read_file`/`sd_list_files`/
  `sd_delete_file`，全部限制在 `/data` 目录下（拒绝 `..`、反斜杠等路径穿越，
  和内存存储、会话历史所在的 `/espclaw/` 目录完全隔离）。
- 对话历史（原来纯内存、重启即丢）现在也会持久化到
  `/espclaw/session.jsonl`，每次消息后整体重写（历史条数本来就有限，
  `MAX_HISTORY_TURNS`），重启时自动回放。

**屏幕绘制能力**（`display_screen`/`update_screen`/`close_screen`，2025 年
第二版设计，取代了早期一次性的 `eink_draw_screen`/`eink_show_image` 迷你
DSL）：

- `board_components/xteink_x4/` 打包了 FreeInk 的 `FreeInkUI`（沉浸式/立即模式
  UI 组件库，零外部依赖，直接从 `third_party/freeink-sdk` glob 编译）和
  `FreeInkApp`（屏幕运行时，定义在 `FreeInkUI` 内部的 `FreeInkApp.h` 里，
  不是单独的库）。
- **核心设计**：`children` 参数用的是 FreeInk 自己的"生成式屏幕"（Generated
  Screens）JSON схема——也就是 `freeink-sdk` 自带的离线代码生成器
  `libs/ui/FreeInkUI/tools/gen_screen.py`
  （[docs/freeink-ui.md#generated-screens](https://github.com/Free-Ink/freeink-sdk/blob/main/docs/freeink-ui.md#generated-screens)）
  编译进固定 C++ 屏幕函数所用的**同一套** schema。ESPClaw **没有**用这个
  生成器本身——它是设计时/离线用的 Python 工具，编译出的是一屏写死不变的
  界面，"firmware carries no JSON parser or GUI-builder runtime" 是它文档
  里的原话。ESPClaw 反而写了一个新组件
  `board_components/xteink_x4/src/screen_json.cpp`，在**运行时**解释同一套
  schema，直接调用 `FreeInkUI` 真正的 `Screen<N>` 组件方法
  （`header()`/`list()`/`footer()`/`button()`/`textArea()`/`popup()`/
  `spacer()`），而不是离线生成代码——这样 agent 才能每轮对话都设计一屏新
  内容，而不是从人工预编译好的几屏里挑一个。v1 只支持这套 schema 里 8 种
  组件类型（`header`/`list`/`footer`/`button`/`spacer`/`textArea`/
  `popup`，加一个 ESPClaw 自己扩展的 `image`——上游 schema 没有独立的整图
  组件，只有 `bookCard` 的封面图那种阅读器专用场景），具体解析逻辑和取舍
  理由见 `screen_json.cpp` 顶部注释。
- **交互完全在设备本地完成，几乎不占用工具调用配额**：读了
  `FreeInkUICore.h` 的 `InteractionBuffer::routeAgainst()` 源码确认，
  UP/DOWN（对应 `focusNext`/`focusPrev`）只是本地移动焦点、**不产生任何
  `ActionEvent`**，焦点索引本身存在 `FreeInkApp` 自己长期持有的
  `InteractionBuffer` 里、跨帧保留；只有按下 CONFIRM 确认当前聚焦的列表项
  /footer 按钮/普通按钮时，`FreeInkApp::render()` 才会**直接返回**那个
  `ActionEvent`（`action` + `value`）——不需要像早期设计设想的那样注册
  `FreeInkApp::on()` handler。`hal_screen_tick()`
  （`eink_bridge.cpp`）每帧检查这个返回值，命中就把 JSON 里那个 `action`
  字符串（不是裸数字，`screen_json.cpp` 自己维护一张运行时的名字表）通过
  `channel_eink.c` 新增的 `eink_on_screen_action()` 当作一条 inbound
  message 发给 agent：`"[eink] screen '<id>': action=<name> value=<n>"`。
  v1 的组件都没注册 `InputBack`，所以 BACK 键在 JSON 屏幕上是
  `hal_screen_tick()` 直接读 `InputSnapshot.back` 处理的（关闭当前屏幕，
  回到普通消息视图），和主视图上 CONFIRM 问状态/BACK 休眠这两个全局快捷键
  是同一套读取方式。
- **图标**（列表项可选的 `"icon"` 字段，schema 本身没有这个字段，是
  ESPClaw 自己加的）沿用早先那次图标工作的成果：`board_components/xteink_x4/`
  打包 FreeInk 的 `Icons` 库（`libs/assets/Icons/include/Icon.h`，头文件
  里的 `freeink::Icon` 结构体定义），真正的位图数据由
  `board_components/xteink_x4/src/icons_gen.h` 提供（离线用 `gen_icons.py` 从真
  实 Lucide SVG 生成，28 个图标 × 16px/24px，56 个常量，ESPClaw 自己的构
  建从不跑 Python），查找表 `kIconTable[]`/`find_icon()` 现在挪进了
  `screen_json.cpp`（原来在 `eink_bridge.cpp`，只有这一处用了才搬过去）。
  完整名单见 `hal_screen.h` 的 `EINK_ICON_NAMES`，也原样出现在
  `display_screen` 的工具说明里。
- **`image` 组件的路径安全**：`path` 字段解析时会做和
  `main/tool/tool_sd.c` 的 `sd_tool_resolve_path()` 完全一样的两条检查
  （拒绝 `..`、拒绝反斜杠）再拼上 `/data/` 前缀——这段逻辑是在
  `screen_json.cpp` 里**单独重写**的一份，不是共享调用：`xteink_x4` 组件
  没法反向 `REQUIRES main`（`main` 已经 `REQUIRES xteink_x4`，ESP-IDF 不
  允许两个组件互相 `REQUIRES`），所以拿不到 `tool_sd.c` 那份实现，两边各
  自维护、改一处记得改另一处。图片格式还是 ESPClaw 自定义的极简原始格式
  （非 JPEG/PNG）：`u16 width, u16 height`（小端）后面跟按行、MSB 优先、
  置位=墨色（黑）打包的 1bpp 数据——和 `FreeInkDisplay` 自己原始帧缓冲区
  "置位=白"的约定相反的极性，只影响准备图片素材的人。
- **跨组件访问 `main/util/json_util.c` 的 JSON 解析辅助函数**：同样受
  "不能反向 `REQUIRES main`" 的限制，但这次不是安全敏感代码，也没必要复制
  一份——`xteink_x4/CMakeLists.txt` 直接给 `screen_json.cpp` 加了一条指向
  `main/util` 的原始 `PRIV_INCLUDE_DIRS`（`json_util.c` 编译进
  `libmain.a`，最终链接阶段两个组件的目标文件本来就会链在一起，只是编译期
  需要看到头文件）。新增了一个 `json_array_element()`（在已有的
  `json_get_str`/`json_get_int`/`json_get_object`/`json_copy_object` 之
  上，取 JSON 数组第 N 个元素的子串）——`screen_json.cpp` 解析 `children`/
  `items`/`buttons` 这些数组字段全靠它，`json_util.h` 也顺手补了
  `extern "C"` 包裹（原来只被纯 C 文件包含过，没这个包裹会导致 C++ 那边按
  错误的（mangled）符号名去链接）。
- **工具调用 JSON 载荷上限从 256 字节提到了 `MAX_MESSAGE_LEN`**
  （`main/agent/agent_loop.c`，C3 上是 1024 字节）：这是个全局、不限于
  eink 的修复——原来 `agent_loop.c` 给每次工具调用的 `input` 分配的是写死
  的 `malloc(256)`，早前那版 `eink_draw_screen` 的 `elements` 字段虽然自
  己开了 2048 字节的缓冲区，实际到手前就已经被这个 256 字节上限悄悄截断
  了。改成 `MAX_MESSAGE_LEN` 是因为 `tool_input` 反正也会原样存进
  `conversation_msg_t.content`（同样是 `MAX_MESSAGE_LEN`），改大不会有下
  游截断，`display_screen` 的 JSON 载荷也终于有实际可用的空间（一屏标题+
  几行列表+两个 footer 按钮，紧凑地写勉强能塞进 1000 字节左右，工具说明里
  也这么提醒 agent）。

**其余 FreeInk 库的取舍**：用户要求"把 FreeInk SDK 都用上"，逐个读了剩下没
接的库的真实源码后，只接了这块板子**真的有对应硬件**的两个，其余的要么需要
`BoardConfig.h` 里 `XTEINK_X4` profile 明确标了没有的硬件（`NO_TOUCH`/
`NO_FRONTLIGHT`/`NO_AUDIO`/`NO_LEDS`/`NO_MIC`/`NO_SENSORS`/`NO_SDMMC`/
`NO_GAUGE`——触摸、暖光、音频、LED、麦克风、RTC/IMU/温湿度传感器、原生
SDMMC、电量计都没有），要么和 ESPClaw 自己的设计冲突或没有实际收益
（`PowerManager` 的深度睡眠会丢失 WiFi/TCP 状态，和常驻在线的设计冲突；
`UsbMassStorage` 需要 C3 没有的原生 USB-OTG 外设；`SecureNet` 解决的是
PlatformIO 预编译 mbedTLS 阉割 TLS 1.3 的问题，ESPClaw 用的是源码编译的
ESP-IDF 原生 `esp_http_client`，不受影响；`FreeInkBook`/`ContentProtection`
是 EPUB 阅读器和图书 DRM，和聊天 agent 固件没有交集；`RecoveryBoot`/
`NearbyTransfer`/`ImageToneMapper` 机制上可行但要么需要一套 ESPClaw 没有的
配套基础设施——单独的恢复固件镜像、对端设备——要么解决的不是真正的瓶颈）：

- **`MemoryManager`**（`board_components/xteink_x4/include/hal_memory.h`）——库自
  己的头文件写明"不涉及任何具体板子"，纯粹是 ESP-IDF 堆分配器上的一层报告/
  回收封装。接进了 `get_diagnostics` 工具：原来只报 `esp_get_free_heap_size()`
  一个数字，现在还报最大连续空闲块（碎片化程度的信号——空闲字节数够但分配
  仍然失败，就是这个数字太小）和开机以来的历史最低空闲字节数（能看出曾经
  发生过、后来又回收掉的内存压力）。`MemoryManager` 自带的缓存回收注册表/
  定长 arena/具名任务栈复用槽位这些更重的功能这次**没有**接，因为要收益就
  得把 WiFi/MQTT/TLS 这些现有任务的栈分配方式全部改一遍，改动和风险都远大
  于"多读三个堆统计数字"，目前也没有迹象表明真的遇到了碎片化问题。
- **`BleKeyboardHost`**（`board_components/xteink_x4/include/hal_ble_keyboard.h`，
  `main/channel/ble_pairing.{h,c}`）——C3 有真正的 BLE 5.0 radio（只是没有
  经典蓝牙），这个库是配对/连接外部 BLE HID 键盘的 NimBLE central。这填上
  了 eink 通道一直以来的一个真实空白：屏幕只能显示、按钮只能翻菜单，从设备
  本身完全没法打字给 agent。配对入口是**长按 BACK+CONFIRM 组合键**（不是新
  增 agent 工具——延续了 `display_screen` 那轮"工具数量要少"的方向，配对这
  种低频、一次性的操作没必要占一次 LLM 往返），配对界面复用
  `display_screen` 同一套 JSON 屏幕机制渲染（一个 `list` 展示扫描到的设备），
  但选中列表项触发的 `action` 会先经过 `ble_pairing_handle_action()`
  （`main/channel/channel_eink.c` 的 `eink_on_screen_action()` 里）拦下来处
  理，不会转发给 agent。配对成功后，键盘上敲的每一行文字（回车结束一行）
  就是一条真正的聊天消息，走的是和 `eink_on_confirm()` 完全一样的
  `message_bus_post_inbound()` 路径。依赖上有一个坑：FreeInk 自己的
  `library.json` 写的是 PlatformIO 包名 `h2zero/NimBLE-Arduino`，但
  `idf_component.yml` 走的是 ESP-IDF Component Registry，两边不是同一个命
  名空间——通过 `components.espressif.com` 的接口实测确认了对应的注册表包
  是 `h2zero/esp-nimble-cpp`（同一个作者、同一套 `NimBLEDevice.h` API，只
  是打包给两套不同构建系统），而且 `espressif/arduino-esp32` 组件本身**不
  会**自动带上它，所以是真正需要新增、不是重复的依赖。BLE 和 WiFi 共用 C3
  唯一的 2.4GHz radio（时分复用共存），扫描/配对期间会占用一部分本该给
  WiFi 的时间片，这是芯片本身的限制，代码里点出来了，没有（也没法）"修
  掉"。

**⚠️ 编译验证通过，未经实机验证**：引脚定义（SCLK8/MOSI10/CS21/DC4/RST5/
BUSY6、SD MISO7/CS12、ADC 按键、电池 ADC0、16MB DIO Flash）直接取自 FreeInk
SDK 的 `BoardConfig.h`（`XTEINK_X4` profile）与其 `platformio.sample.ini`，
SD 卡部分对照了 `SDCardManager.cpp` 的真实实现（包括"SD 必须先于显示屏初始
化"这个反直觉的共享总线细节），集成过程也对照了 Arduino-ESP32 官方的
"Arduino as an ESP-IDF component" 文档。`./build.sh xteink_x4 build`
（ESP-IDF release/v5.5）已经真实跑通并产出 `espclaw.bin`（见 PLAN.md
Step 12.9 记录的五个真实构建期 bug 和修法），但这个开发环境没有真实的
Xteink X4 硬件，仍然没有烧录/点亮验证过。请把它当作和项目里其它"能编译但未
在真机验证"的通道（DingTalk/Discord/Slack 等）同等对待，在真机上测试前留意
观察实际表现。

由于 X4 的全部 GPIO 都已分配给显示屏/按键/电池/SD/USB，`xteink_x4` 的
sdkconfig 默认**关闭了通用 `gpio_write`/`gpio_read` 工具**（`GPIO_MIN_PIN` >
`GPIO_MAX_PIN`，见 `sdkconfig.defaults.xteink_x4` 注释）；如果你的机器有额外
引出的焊盘，可以在 `sdkconfig.user` 里覆盖。

```bash
git submodule update --init --recursive   # 拉取 freeink-sdk + SdFat
./build.sh xteink_x4 build   # 先只编译，确认能过
./build.sh xteink_x4 flash   # 确认硬件在手后再烧录
```

## 快速开始

### 使用构建脚本（推荐）

```bash
# XIAO ESP32S3 Plus (16MB Flash + 8MB Octal PSRAM) - 推荐，功能最全
./build.sh xiao_s3_plus flash

# XIAO ESP32S3 Sense (8MB Flash + 8MB PSRAM + SD卡 + 摄像头)
./build.sh xiao_s3_sense flash

# XIAO ESP32S3 标准版 (8MB Flash + 8MB PSRAM)
./build.sh xiao_s3 flash

# XIAO ESP32C5 (8MB Flash + 8MB Quad PSRAM, WiFi 6)
./build.sh xiao_c5 flash

# XIAO ESP32C6 (4MB Flash, WiFi 6)
./build.sh xiao_c6 flash

# XIAO ESP32C3 (4MB Flash, 无 PSRAM)
./build.sh xiao_c3 flash
```

### 手动构建

```bash
# 清理旧配置
rm -rf sdkconfig build

# 使用 XIAO S3 配置
cp sdkconfig.defaults.xiao_esp32s3 sdkconfig.defaults

# 编译烧录
idf.py set-target esp32s3
idf.py -p /dev/ttyACM0 build flash monitor
```

## 配置差异

### 内存配置对比

| 配置项 | 无 PSRAM (C3/C6) | Quad PSRAM (C5) | Octal PSRAM (S3) |
|--------|------------------|-----------------|------------------|
| LLM 缓冲 | 8 KB | 32 KB | 32 KB |
| 会话历史 | 8 KB | 32 KB | 32 KB |
| 对话轮数 | 8 | 24 | 24 |
| 工具调用 | 5 | 10 | 10 |
| TLS In/Out | 16/4 KB | 32/16 KB | 32/16 KB |
| OTA | ❌ | ✅ | ✅ |
| LittleFS | ❌ | ✅ | ✅ (16MB Plus) |

### PSRAM 类型说明

| 芯片 | PSRAM 模式 | 速度 | 说明 |
|------|-----------|------|------|
| C5 | Quad SPI (STR) | 40MHz | 仅支持 Quad 模式 |
| S3 | Octal SPI (DDR) | 80MHz | F4R8/F8R8 配置 |

### XIAO ESP32S3 系列对比

| 型号 | Flash | PSRAM | SD卡 | 摄像头 | 推荐场景 |
|------|-------|-------|------|--------|----------|
| **标准版** | 8MB | 8MB Octal | ❌ | ❌ | 基础使用 |
| **Sense** | 8MB | 8MB Octal | ✅ | ✅ | 图像/存储 |
| **Plus** | 16MB | 8MB Octal | ❌ | ❌ | OTA + 文件系统 |

**推荐：XIAO ESP32S3 Plus** - 16MB Flash 支持完整的 OTA + LittleFS 功能。

## 自定义配置

如果你有其他开发板，可以基于现有配置修改：

```bash
# 复制最接近的配置
cp sdkconfig.defaults.xiao_esp32s3 sdkconfig.defaults.myboard

# 编辑配置
idf.py menuconfig

# 编译
idf.py set-target esp32s3
idf.py build
```

### 常见配置项

```ini
# Flash 大小
CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y   # 或 8MB, 16MB

# PSRAM (如果有)
CONFIG_SPIRAM=y
CONFIG_SPIRAM_MODE_QUAD=y          # C5 用 Quad
CONFIG_SPIRAM_MODE_OCT=y           # S3 用 Octal

# 分区表
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions_4mb.csv"    # 无 OTA
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions_8mb_ota.csv" # 有 OTA
```

## 参考资料

- [ESP32-S3 Flash/PSRAM 配置指南](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/flash_psram_config.html)
- [ESP32-C5 外部 RAM 指南](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c5/api-guides/external-ram.html)
- [XIAO ESP32C5 官方文档](https://wiki.seeedstudio.com/xiao_esp32c5_getting_started/)
- [XIAO ESP32C6 官方文档](https://wiki.seeedstudio.com/xiao_esp32c6_getting_started/)
