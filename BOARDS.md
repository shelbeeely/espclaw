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
询，BACK 键让屏幕休眠。agent 还可以用 `eink_draw_screen`/`eink_show_image`
工具自己设计屏幕内容或显示 SD 卡上的图片（见下文"屏幕绘制能力"）。

**架构说明**：FreeInk SDK 是基于 Arduino-ESP32 核心的 C++ 库，而 ESPClaw 主体
是纯 C 的原生 ESP-IDF 项目。集成方式是：

- `third_party/freeink-sdk` — FreeInk SDK 的 git 子模块。
- `third_party/SdFat` — FreeInk 的 `SDCardManager` 依赖的外部 Arduino 库
  [greiman/SdFat](https://github.com/greiman/SdFat)（MIT 协议），FreeInk 自己
  的仓库里不包含它，单独作为子模块引入。两个子模块首次构建前都需要
  `git submodule update --init --recursive`。
- `components/xteink_x4/` — ESPClaw 自己编写的桥接组件：用 CMake 把 FreeInk 的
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

**屏幕绘制能力**：

- `components/xteink_x4/` 现在还打包了 FreeInk 的 `FreeInkUI`（沉浸式/立即
  模式 UI 组件库，零外部依赖）——直接从 `third_party/freeink-sdk` 里 glob
  编译，不需要额外子模块。`FreeInkApp`（屏幕运行时：切屏、重绘、`invalidate()`
  刷新提示）就定义在 `FreeInkUI` 内部的 `FreeInkApp.h` 里，不是单独的库。
- 新增 `components/xteink_x4/include/hal_screen.h`：agent 通过
  `hal_screen_begin/add_text/add_rect/add_line/add_image/commit` 这几个纯 C
  函数一点点搭一屏内容，由**一个** C++ `ScreenFn`（`FreeInkApp` 的屏幕渲染
  函数是普通函数指针，不能带闭包）读取这份数据每帧重绘——`main/` 那边完全
  不知道背后是 C++。
- 对应的 agent 工具：`eink_draw_screen`（一次调用描述一整屏：可选标题 +
  `elements` 字段——**不是 JSON**，是一行一条指令的迷你 DSL，
  `TEXT x,y,w,h,bold,text` / `RECT x,y,w,h,filled` / `LINE x0,y0,x1,y1` /
  `IMAGE x,y,path` / `ICON x,y,size,name`——因为 `json_util.c` 没有 JSON 数组
  解析能力，而 `agent_loop.c` 每轮最多 5 次工具调用，一个原语一个工具根本画
  不完一屏）和 `eink_show_image`（在 SD 卡上放一张自制的原始 BW1 格式图片，
  直接显示，不支持 JPEG/PNG 解码）。坐标系是面板原生 800x480 横屏
  （`FreeInkUI` 的 `DisplayTarget` 默认会把宽>高的面板自动转成竖屏坐标系，
  这里显式传了 `Orientation::LandscapeCounterClockwise` 关掉这个自动旋转，
  否则画的东西在实机上会转向 90°）。
- **内置图标**（`ICON x,y,size,name`）：`components/xteink_x4/` 还打包了
  FreeInk 的 `Icons` 库（`libs/assets/Icons/include/Icon.h`，只是一个头文件
  里的 `freeink::Icon` 结构体定义，零 C++ 依赖）。真正的图标位图数据不是在
  ESPClaw 构建时生成的——`gen_icons.py` 需要 `rsvg-convert` + Pillow 把
  [Lucide](https://github.com/lucide-icons/lucide)（ISC 协议）的 SVG 栅格化成
  1bpp 位图，这类工具链不该出现在固件构建里。所以这一步离线做了一次：用真
  实的 Lucide SVG 跑了一遍 `gen_icons.py`，把生成结果提交为
  `components/xteink_x4/src/icons_gen.h`（28 个图标 × 16px/24px 两种尺寸，
  共 56 个 `freeink::Icon` 常量），ESPClaw 自己的构建只是把这份已经生成好的
  静态数据编译进 flash，不需要 Python/SVG 工具链。`eink_bridge.cpp` 里一张
  `kIconTable[]` 静态表按 (name, size) 查找，渲染时通过 `FreeInkUIIcon.h` 的
  `bitmapFromIcon()` 转成 `DrawTarget::bitmap()` 认得的 `Mask1` 格式（这是
  `Icon` 自己的位极性约定：置位=透明/不画，清零=画黑，和上面 `IMAGE` 用的
  `BW1`——置位=墨色——刚好相反，两边分别在各自的 `BitmapFormat` 分支里正确
  处理，不会混淆）。完整图标名单见
  `components/xteink_x4/include/hal_screen.h` 的 `EINK_ICON_NAMES`（也会原样
  出现在 `eink_draw_screen` 的工具说明里，agent 不用查文档）：电池/充电、
  WiFi/WiFi 断开、铃铛/静音、勾选、关闭、四个方向的箭头、设置、书本（含展
  开）、时钟、消息、邮件、太阳/月亮、SD 卡、图片、提醒/成功/警告/信息、温
  度计、信号，共 28 个。
- CONFIRM/BACK 这两个全局快捷键**没有**走 `FreeInkApp::on()` 的动作分发：
  agent 用原始绘图指令画出来的屏幕不会注册任何可交互元素，
  `InteractionBuffer::routeAgainst()` 因此永远找不到目标可以分发——所以这
  两个键改成直接读 `InputSnapshot.confirm`/`.back`，`FreeInkApp` 仍然负责
  屏幕切换/重绘，`on()` 也留着，方便以后哪个屏幕加了真正可交互的组件。
- 图片格式是 ESPClaw 自定义的极简原始格式（非 JPEG/PNG，这块开发环境不引入
  图像解码器）：`u16 width, u16 height`（小端）后面跟按行、MSB 优先、置位
  =墨色（黑）打包的 1bpp 数据——注意这和 `FreeInkDisplay` 自己原始帧缓冲区
  "置位=白"的约定是**相反**的极性，只影响准备图片素材的人，ESPClaw 自己两
  边都没搞反。

**⚠️ 未经实机验证**：引脚定义（SCLK8/MOSI10/CS21/DC4/RST5/BUSY6、SD
MISO7/CS12、ADC 按键、电池 ADC0、16MB DIO Flash）直接取自 FreeInk SDK 的
`BoardConfig.h`（`XTEINK_X4` profile）与其 `platformio.sample.ini`，SD 卡部
分对照了 `SDCardManager.cpp` 的真实实现（包括"SD 必须先于显示屏初始化"这个
反直觉的共享总线细节），集成过程也对照了 Arduino-ESP32 官方的 "Arduino as an
ESP-IDF component" 文档，但这个开发环境没有真实的 Xteink X4 硬件、也没有
ESP-IDF 工具链可以实际编译烧录验证。请把它当作和项目里其它"能编译但未在真机
验证"的通道（DingTalk/Discord/Slack 等）同等对待——**烧录前请先自行
`idf.py build` 确认能编译**，并在真机上测试。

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
