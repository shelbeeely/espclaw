/*
 * ESPClaw - channel/channel_eink.c
 * Xteink X4 e-ink display channel.
 *
 * Renders the agent's outbound replies on the e-paper panel (eink_post(),
 * called from channel_serial.c's router, same pattern as telegram_post() /
 * mqtt_post()). On the plain message view, CONFIRM (a global hotkey, not
 * routed through any on-screen component — see eink_bridge.cpp's doc
 * comment for why) triggers a fixed status query; BACK sleeps the display;
 * holding BACK+CONFIRM together opens BLE-keyboard pairing (ble_pairing.c
 * — a device-local UI, not an agent tool). When the agent has composed a
 * screen via display_screen/update_screen (main/tool/tool_eink_draw.c), a
 * fired list/footer/button action instead comes back through
 * eink_on_screen_action() below (which first offers it to ble_pairing.c,
 * in case it's a pairing-flow selection rather than something for the
 * agent), and BACK closes that screen back to this plain view.
 *
 * Backed by the FreeInk SDK via board_components/xteink_x4/hal_eink.h and
 * hal_screen.h — see those headers for hardware details and the "not yet
 * flash-tested" caveat.
 */
#include "channel/channel.h"
#include "bus/message_bus.h"
#include "messages.h"
#include "config.h"
#include "platform.h"
#include "hal_eink.h"
#include "hal_screen.h"
#include "hal_ble_keyboard.h"
#include "ble_pairing.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "eink";
static message_bus_t *s_bus = NULL;
static bool s_display_ok = false;

/* Called from hal_screen_tick() (board_components/xteink_x4/src/eink_bridge.cpp)
 * on the CONFIRM global hotkey — kept in this plain-C file since it touches
 * message_bus_post_inbound()/s_bus. */
void eink_on_confirm(void)
{
    inbound_msg_t msg = {0};
    strncpy(msg.text, "What's the current status?", sizeof(msg.text) - 1);
    msg.source = MSG_SOURCE_EINK;
    msg.chat_id = 0;
    message_bus_post_inbound(s_bus, &msg, pdMS_TO_TICKS(100));
}

/* Called from hal_screen_tick() when a display_screen/update_screen-composed
 * screen fires a list selection, footer button, or button press — action_name
 * is resolved from the ActionId FreeInkApp::render() returned back to the
 * JSON's own "action" string (screen_json.cpp), so the agent sees the same
 * name it chose, not an opaque number. screen_id is whatever `screen` value
 * display_screen was last called with (may be ""). */
void eink_on_screen_action(const char *screen_id, const char *action_name, int value)
{
    if (ble_pairing_handle_action(screen_id, action_name, value)) return;

    inbound_msg_t msg = {0};
    if (screen_id && screen_id[0]) {
        snprintf(msg.text, sizeof(msg.text), "[eink] screen '%s': action=%s value=%d", screen_id, action_name, value);
    } else {
        snprintf(msg.text, sizeof(msg.text), "[eink] action=%s value=%d", action_name, value);
    }
    msg.source = MSG_SOURCE_EINK;
    msg.chat_id = 0;
    message_bus_post_inbound(s_bus, &msg, pdMS_TO_TICKS(100));
}

static void eink_render_task(void *arg)
{
    static char ble_line[CHANNEL_RX_BUF_SIZE];
    while (1) {
        hal_screen_tick();
        ble_pairing_tick();
        /* A paired BLE keyboard's typed lines are real chat input — the
         * only free-text path this channel has (button navigation only
         * fires named `action`s, never arbitrary text). Post it the same
         * way eink_on_confirm()/eink_on_screen_action() do. */
        if (hal_ble_keyboard_poll(ble_line, sizeof(ble_line))) {
            inbound_msg_t msg = {0};
            strncpy(msg.text, ble_line, sizeof(msg.text) - 1);
            msg.source = MSG_SOURCE_EINK;
            msg.chat_id = 0;
            message_bus_post_inbound(s_bus, &msg, pdMS_TO_TICKS(100));
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void eink_post(const char *text)
{
    if (!s_display_ok || !text) return;
    /* Always FULL_REFRESH: simplest correct behavior. Ghosting-free at the
     * cost of a slower (~1-2s) refresh per message; a future revision could
     * use FAST_REFRESH with a periodic full-refresh cadence instead. */
    hal_eink_show("ESPClaw", text, true);
}

static esp_err_t eink_start(message_bus_t *bus)
{
    s_bus = bus;

    s_display_ok = hal_eink_init();
    if (!s_display_ok) {
        ESP_LOGW(TAG, "Display init failed — e-ink channel disabled, continuing without it");
        return ESP_OK;
    }

    hal_eink_show("ESPClaw", "Ready. Press CONFIRM to ask for status.", true);

    if (!hal_ble_keyboard_init()) {
        ESP_LOGW(TAG, "BLE keyboard init failed — pairing/typed input unavailable, display still works");
    }

    xTaskCreate(eink_render_task, "eink_render", EINK_RENDER_TASK_STACK_SIZE, NULL,
                CHANNEL_TASK_PRIORITY, NULL);

    ESP_LOGI(TAG, "E-ink display channel started");
    return ESP_OK;
}

static bool eink_is_available(void)
{
    return true;
}

const channel_ops_t eink_channel_ops = {
    .name = "eink",
    .start = eink_start,
    .is_available = eink_is_available,
};
