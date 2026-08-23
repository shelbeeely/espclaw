/*
 * ESPClaw - channel/channel_eink.c
 * Xteink X4 e-ink display channel.
 *
 * Renders the agent's outbound replies on the e-paper panel (eink_post(),
 * called from channel_serial.c's router, same pattern as telegram_post() /
 * mqtt_post()) and turns the CONFIRM button into a fixed status query, BACK
 * into a manual display sleep. LEFT/RIGHT/UP/DOWN/POWER are read but unused
 * for now (see PLAN.md).
 *
 * Backed by the FreeInk SDK via components/xteink_x4/hal_eink.h — see that
 * header for hardware details and the "not yet flash-tested" caveat.
 */
#include "channel/channel.h"
#include "bus/message_bus.h"
#include "messages.h"
#include "config.h"
#include "platform.h"
#include "hal_eink.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "eink";
static message_bus_t *s_bus = NULL;
static bool s_display_ok = false;

static void eink_button_task(void *arg)
{
    while (1) {
        eink_button_t btn = hal_eink_poll_button();
        switch (btn) {
        case EINK_BTN_CONFIRM: {
            inbound_msg_t msg = {0};
            strncpy(msg.text, "What's the current status?", sizeof(msg.text) - 1);
            msg.source = MSG_SOURCE_EINK;
            msg.chat_id = 0;
            message_bus_post_inbound(s_bus, &msg, pdMS_TO_TICKS(100));
            break;
        }
        case EINK_BTN_BACK:
            ESP_LOGI(TAG, "BACK pressed — sleeping display");
            hal_eink_sleep();
            break;
        default:
            break;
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

    xTaskCreate(eink_button_task, "eink_btn", CHANNEL_TASK_STACK_SIZE, NULL,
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
