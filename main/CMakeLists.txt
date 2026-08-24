# ESPClaw main component
# Add sources incrementally as modules are implemented.
#
# Channel sources are conditionally compiled based on Kconfig options.
# Only enabled channels are included to save flash and RAM.

set(SRCS
    "main.c"
    "mem/nvs_manager.c"
    "net/wifi_manager.c"
    "bus/message_bus.c"
    "util/text_buffer.c"
    "channel/channel_registry.c"
    # LLM provider
    "provider/llm_auth.c"
    "provider/provider_registry.c"
    "provider/provider_anthropic.c"
    "provider/provider_openai.c"
    # Agent loop
    "agent/agent_loop.c"
    # ReAct agent modules
    "agent/session.c"
    "agent/context_builder.c"
    "agent/persona.c"
    # Tool system
    "util/json_util.c"
    "hal/hal_gpio.c"
    "tool/tool_registry.c"
    # Services
    "service/cron_service.c"
    # Utilities
    "util/ratelimit.c"
)

# =========================================================================
# Conditionally add channel sources based on Kconfig
# =========================================================================

# --- Bidirectional channels ---
if(CONFIG_ESPCLAW_CHANNEL_SERIAL)
    list(APPEND SRCS "channel/channel_serial.c")
    message(STATUS "ESPClaw: Serial channel enabled")
endif()

if(CONFIG_ESPCLAW_CHANNEL_TELEGRAM)
    list(APPEND SRCS "channel/channel_telegram.c")
    list(APPEND SRCS "channel/telegram_helpers.c")
    message(STATUS "ESPClaw: Telegram channel enabled")
endif()

# --- One-way notification channels (webhook-based) ---
if(CONFIG_ESPCLAW_CHANNEL_DINGTALK)
    list(APPEND SRCS "channel/channel_dingtalk.c")
    message(STATUS "ESPClaw: DingTalk channel enabled")
endif()

if(CONFIG_ESPCLAW_CHANNEL_DISCORD)
    list(APPEND SRCS "channel/channel_discord.c")
    message(STATUS "ESPClaw: Discord channel enabled")
endif()

if(CONFIG_ESPCLAW_CHANNEL_SLACK)
    list(APPEND SRCS "channel/channel_slack.c")
    message(STATUS "ESPClaw: Slack channel enabled")
endif()

if(CONFIG_ESPCLAW_CHANNEL_WECOM)
    list(APPEND SRCS "channel/channel_wecom.c")
    message(STATUS "ESPClaw: WeCom channel enabled")
endif()

if(CONFIG_ESPCLAW_CHANNEL_LARK)
    list(APPEND SRCS "channel/channel_lark.c")
    message(STATUS "ESPClaw: Lark/Feishu channel enabled")
endif()

if(CONFIG_ESPCLAW_CHANNEL_PUSHPLUS)
    list(APPEND SRCS "channel/channel_pushplus.c")
    message(STATUS "ESPClaw: Pushplus channel enabled")
endif()

if(CONFIG_ESPCLAW_CHANNEL_BARK)
    list(APPEND SRCS "channel/channel_bark.c")
    message(STATUS "ESPClaw: Bark channel enabled")
endif()

if(CONFIG_ESPCLAW_CHANNEL_MQTT)
    list(APPEND SRCS "channel/channel_mqtt.c")
    message(STATUS "ESPClaw: MQTT channel enabled")
endif()

if(CONFIG_ESPCLAW_CHANNEL_EINK)
    list(APPEND SRCS "channel/channel_eink.c")
    list(APPEND SRCS "channel/ble_pairing.c")
    list(APPEND SRCS "mem/kv_store_sd.c")
    list(APPEND SRCS "agent/session_store_sd.c")
    message(STATUS "ESPClaw: Xteink X4 e-ink channel enabled")
else()
    list(APPEND SRCS "mem/kv_store_nvs.c")
endif()

# Only pull in the FreeInk/Arduino bridge component when building the
# xteink_x4 board. On every other board this component isn't even
# discovered by CMake (see the top-level CMakeLists.txt's
# EXTRA_COMPONENT_DIRS gate), so REQUIRES-ing it unconditionally would
# break every other build with "component xteink_x4 not found".
#
# Gated on $ENV{ESPCLAW_BOARD} — an OS environment variable, deliberately
# NOT the `-D ESPCLAW_BOARD=...` CMake cache variable of the same name,
# and NOT CONFIG_ESPCLAW_CHANNEL_EINK. ESP-IDF computes every component's
# REQUIRES/PRIV_REQUIRES in a separate, sandboxed `cmake -P` process
# (tools/cmake/scripts/component_get_requirements.cmake) that runs BEFORE
# sdkconfig is loaded and receives none of the parent build's `-D` cache
# variables — only a small fixed set of ESP-IDF's own registered "build
# properties" (confirmed empirically: a real build discovered xteink_x4
# via EXTRA_COMPONENT_DIRS but never linked it into main, because neither
# `CONFIG_ESPCLAW_CHANNEL_EINK` nor a plain `${ESPCLAW_BOARD}` -D variable
# resolved to anything inside that sandboxed pass — both came back empty
# even though the SAME variables correctly resolved moments later, in the
# normal pass that builds the SRCS list above). What DOES survive into
# that sandboxed process is the OS environment: `execute_process()`
# inherits the parent shell's environment unless told not to, so
# build.sh's `export ESPCLAW_BOARD=...` (not just `-D`) makes
# `$ENV{ESPCLAW_BOARD}` visible even there — confirmed the same way,
# by printing it from inside that exact sandboxed pass.
set(ESPCLAW_EXTRA_REQUIRES "")
if("$ENV{ESPCLAW_BOARD}" STREQUAL "xteink_x4")
    list(APPEND ESPCLAW_EXTRA_REQUIRES xteink_x4)
endif()

idf_component_register(
    SRCS ${SRCS}
    INCLUDE_DIRS "."
    REQUIRES
        nvs_flash esp_event esp_timer esp_netif
        esp_wifi driver
        esp_http_client esp-tls mbedtls
        mqtt json
        ${ESPCLAW_EXTRA_REQUIRES}
)
