/*
 * ESPClaw - components/xteink_x4/src/screen_json.cpp
 *
 * The runtime interpreter for FreeInk's "Generated Screens" JSON schema —
 * see screen_json.h's doc comment for the full picture, and
 * freeink-sdk/libs/ui/FreeInkUI/tools/gen_screen.py (read in full) for the
 * authoritative schema this file's parsing has to agree with.
 *
 * v1 supports 8 of gen_screen.py's ~19 component `type`s: header, list,
 * footer, button, spacer, textArea, popup, and one ESPClaw-specific
 * extension not in gen_screen.py's schema at all: "image" (shows a
 * raw-BW1 SD-card image via the same explicit-rect DrawTarget::bitmap()
 * path the old mini-DSL's IMAGE command used — no Screen<N> builder wraps
 * a bare standalone image). List items also accept an optional "icon"
 * string field (another ESPClaw extension; gen_screen.py's own ListItem
 * emission always leaves icon/iconAsset empty), resolved through the
 * existing icons_gen.h/kIconTable lookup the earlier icon-rendering work
 * built. `anchor` (top/bottom placement) is NOT supported in v1 — every
 * component renders in `children` order at its kind's default anchor
 * (Bottom for footer, Top for everything else, matching each Screen<N>
 * builder's own default) — keeps the parser considerably simpler; add it
 * later the same mechanical way gen_screen.py's anchor_expr()/anchor_arg()
 * do if real usage wants it.
 *
 * Two static ScreenState instances (staging/active), matching the
 * double-buffering discipline eink_bridge.cpp's old screen_spec_t used —
 * a parse only ever writes staging; commit is one struct assignment,
 * atomic from the 50ms render tick's point of view (screen_json_render()
 * runs on a different task and only ever reads g_active).
 */
#include "screen_json.h"
#include "json_util.h"
#include "hal_screen.h" /* EINK_IMAGE_MAX_BYTES */
#include "hal_sd.h"
#include <Icon.h>
#include <FreeInkUIIcon.h>
#include "icons_gen.h"

#include <cstring>
#include <cstdint>
#include <cstdio>

namespace espclaw {

using freeink::ui::ActionId;
using freeink::ui::NO_ACTION;

namespace {

/* ------------------------------------------------------------------------
 * Sizing. Static storage only (never stack-local for anything this size —
 * same discipline as the rest of this port). kChildBufLen/kItemBufLen sit
 * close to MAX_MESSAGE_LEN (the tool_input ceiling, config.h) since a
 * single component or list item could legitimately use most of that
 * budget; both are scratch, reused across children/items during one parse,
 * not multiplied per-component.
 * ------------------------------------------------------------------------ */
constexpr int kMaxComponents = 8;
constexpr int kMaxListItems = 8;
constexpr int kMaxFooterButtons = 4;
constexpr int kMaxActions = 12;
constexpr int kActionNameLen = 28;
constexpr int kLabelLen = 40;
constexpr int kTextLen = 220;
constexpr int kScreenIdLen = 40;
constexpr int kIconNameLen = 24;
constexpr int kImagePathLen = 80; /* resolved "/data/..." path, see resolve_sd_path() */
constexpr size_t kChildBufLen = 950;
constexpr size_t kItemBufLen = 350;

enum class Kind : uint8_t { Header, List, Footer, Button, Spacer, TextArea, Popup, Image };

struct ListItemStore {
    char label[kLabelLen];
    char subtitle[kLabelLen];
    char value[kLabelLen];
    char icon[kIconNameLen];
    int16_t actionValue;
    bool enabled;
    bool isHeader;
};

struct FooterButtonStore {
    char label[kLabelLen];
    ActionId action;
    int16_t value;
    bool enabled;
};

/*
 * One flat struct for every component kind rather than a tagged union: a
 * union of non-trivial members (char arrays are fine, but keeping every
 * kind's fields plainly named and always-initialized is simpler to read
 * and to zero-init safely) costs ~500 bytes/component here — at
 * kMaxComponents=8 that's ~4KB static, trivial on an SRAM-only C3 next to
 * the 8KB LLM_REQUEST_BUF_SIZE buffers already allocated.
 */
struct ComponentStore {
    Kind kind;

    /* Header */
    char title[kLabelLen];
    char subtitle[kLabelLen];
    char rightLabel[kLabelLen];

    /* List: [listStart, listStart+listCount) into ScreenState::listItems */
    int listStart;
    int listCount;
    int16_t selectedIndex;
    ActionId listAction;

    /* Footer: [footerStart, footerStart+footerCount) into footerButtons */
    int footerStart;
    int footerCount;

    /* Button */
    char buttonLabel[kLabelLen];
    ActionId buttonAction;
    int16_t buttonValue;

    /* Spacer */
    int16_t spacerHeight;

    /* TextArea's text, or Popup's message — same field, mutually exclusive
     * by kind */
    char text[kTextLen];

    /* Image (ESPClaw extension) */
    char imagePath[kImagePathLen];
    int16_t imageX, imageY, imageW, imageH;
};

struct ScreenState {
    bool active = false;
    char screenId[kScreenIdLen] = {0};

    int componentCount = 0;
    ComponentStore components[kMaxComponents]{};

    int listItemCount = 0;
    ListItemStore listItems[kMaxListItems]{};

    int footerCount = 0;
    FooterButtonStore footerButtons[kMaxFooterButtons]{};

    int actionCount = 0;
    char actionNames[kMaxActions][kActionNameLen] = {{0}};
};

ScreenState g_staging;
ScreenState g_active;

char g_childBuf[kChildBufLen];
char g_itemBuf[kItemBufLen];

uint8_t g_imageBuf[EINK_IMAGE_MAX_BYTES];

/* ------------------------------------------------------------------------
 * Icon lookup (moved here from eink_bridge.cpp — this is now the only
 * consumer). Generated once offline from real Lucide SVGs; see
 * icons_gen.h's own doc comment. Table entries cross-checked against
 * icons_gen.h's actual generated identifiers when this was first built.
 * ------------------------------------------------------------------------ */
struct IconEntry {
    const char *name;
    uint8_t size;
    const freeink::Icon *icon;
};

const IconEntry kIconTable[] = {
    {"battery", 16, &icon_battery_16},
    {"battery", 24, &icon_battery_24},
    {"battery_charging", 16, &icon_battery_charging_16},
    {"battery_charging", 24, &icon_battery_charging_24},
    {"wifi", 16, &icon_wifi_16},
    {"wifi", 24, &icon_wifi_24},
    {"wifi_off", 16, &icon_wifi_off_16},
    {"wifi_off", 24, &icon_wifi_off_24},
    {"bell", 16, &icon_bell_16},
    {"bell", 24, &icon_bell_24},
    {"bell_off", 16, &icon_bell_off_16},
    {"bell_off", 24, &icon_bell_off_24},
    {"check", 16, &icon_check_16},
    {"check", 24, &icon_check_24},
    {"close", 16, &icon_close_16},
    {"close", 24, &icon_close_24},
    {"chevron_left", 16, &icon_chevron_left_16},
    {"chevron_left", 24, &icon_chevron_left_24},
    {"chevron_right", 16, &icon_chevron_right_16},
    {"chevron_right", 24, &icon_chevron_right_24},
    {"chevron_up", 16, &icon_chevron_up_16},
    {"chevron_up", 24, &icon_chevron_up_24},
    {"chevron_down", 16, &icon_chevron_down_16},
    {"chevron_down", 24, &icon_chevron_down_24},
    {"settings", 16, &icon_settings_16},
    {"settings", 24, &icon_settings_24},
    {"book", 16, &icon_book_16},
    {"book", 24, &icon_book_24},
    {"book_open", 16, &icon_book_open_16},
    {"book_open", 24, &icon_book_open_24},
    {"clock", 16, &icon_clock_16},
    {"clock", 24, &icon_clock_24},
    {"message", 16, &icon_message_16},
    {"message", 24, &icon_message_24},
    {"mail", 16, &icon_mail_16},
    {"mail", 24, &icon_mail_24},
    {"sun", 16, &icon_sun_16},
    {"sun", 24, &icon_sun_24},
    {"moon", 16, &icon_moon_16},
    {"moon", 24, &icon_moon_24},
    {"sd", 16, &icon_sd_16},
    {"sd", 24, &icon_sd_24},
    {"image", 16, &icon_image_16},
    {"image", 24, &icon_image_24},
    {"alert", 16, &icon_alert_16},
    {"alert", 24, &icon_alert_24},
    {"success", 16, &icon_success_16},
    {"success", 24, &icon_success_24},
    {"warning", 16, &icon_warning_16},
    {"warning", 24, &icon_warning_24},
    {"info", 16, &icon_info_16},
    {"info", 24, &icon_info_24},
    {"thermometer", 16, &icon_thermometer_16},
    {"thermometer", 24, &icon_thermometer_24},
    {"signal", 16, &icon_signal_16},
    {"signal", 24, &icon_signal_24},
};
constexpr size_t kIconTableLen = sizeof(kIconTable) / sizeof(kIconTable[0]);

const freeink::Icon *find_icon(const char *name, uint8_t size)
{
    if (!name || !name[0]) return nullptr;
    for (size_t i = 0; i < kIconTableLen; i++) {
        if (kIconTable[i].size == size && strcmp(kIconTable[i].name, name) == 0) {
            return kIconTable[i].icon;
        }
    }
    return nullptr;
}

/* ------------------------------------------------------------------------
 * JSON field helpers, scoped to one already-extracted, NUL-terminated
 * object substring (never the whole children_json — see parse_children()).
 * ------------------------------------------------------------------------ */

void get_str(const char *obj, const char *key, char *out, size_t sz)
{
    if (!json_get_str(obj, key, out, sz)) out[0] = '\0';
}

/* Same as get_str, but also accepts a bare JSON number (gen_screen.py's
 * cstr() stringifies whatever's there, so the schema tolerates a list
 * item's "value" being either a string or a number). */
void get_str_or_num(const char *obj, const char *key, char *out, size_t sz)
{
    if (json_get_str(obj, key, out, sz)) return;
    int v;
    if (json_get_int(obj, key, &v)) {
        snprintf(out, sz, "%d", v);
        return;
    }
    out[0] = '\0';
}

int get_int(const char *obj, const char *key, int def)
{
    int v;
    return json_get_int(obj, key, &v) ? v : def;
}

/*
 * json_get_int() (main/util/json_util.c) uses strtol() and can't parse a
 * literal JSON `true`/`false` token — the rest of this codebase's tool
 * schemas sidestep that by using 0/1 integers instead, but gen_screen.py's
 * real schema uses actual JSON booleans, so this local (not shared, not
 * added to json_util.c) scanner handles just that one case.
 */
bool get_bool(const char *obj, const char *key, bool def)
{
    char needle[40];
    snprintf(needle, sizeof(needle), "\"%s\"", key);
    const char *p = strstr(obj, needle);
    if (!p) return def;
    p += strlen(needle);
    while (*p == ' ' || *p == '\t') p++;
    if (*p != ':') return def;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    if (strncmp(p, "true", 4) == 0) return true;
    if (strncmp(p, "false", 5) == 0) return false;
    return def;
}

ActionId intern_action(ScreenState &s, const char *name)
{
    if (!name || !name[0]) return NO_ACTION;
    for (int i = 0; i < s.actionCount; i++) {
        if (strcmp(s.actionNames[i], name) == 0) return static_cast<ActionId>(i + 1);
    }
    if (s.actionCount >= kMaxActions) return NO_ACTION; /* overflow; caller checks name[0] to distinguish from "no action given" */
    strncpy(s.actionNames[s.actionCount], name, kActionNameLen - 1);
    s.actionNames[s.actionCount][kActionNameLen - 1] = '\0';
    s.actionCount++;
    return static_cast<ActionId>(s.actionCount);
}

/* Resolves an "action"-shaped field into an ActionId, distinguishing "no
 * action key present" (returns NO_ACTION, *ok=true) from "action table
 * full" (returns NO_ACTION, *ok=false). */
ActionId parse_action_field(ScreenState &s, const char *obj, const char *key, bool *ok)
{
    char name[kActionNameLen];
    get_str(obj, key, name, sizeof(name));
    *ok = true;
    if (!name[0]) return NO_ACTION;
    ActionId id = intern_action(s, name);
    if (id == NO_ACTION) *ok = false; /* overflow */
    return id;
}

/* ------------------------------------------------------------------------
 * Per-component-kind parsing. Each takes the child's own NUL-terminated
 * object substring (g_childBuf) and fills `c`. Returns false only on a
 * hard failure (table overflow, a required field missing) — an absent
 * optional field just falls back to its default, matching gen_screen.py's
 * own `if child.get(...) is not None` pattern.
 * ------------------------------------------------------------------------ */

bool parse_header(ScreenState &, const char *obj, ComponentStore &c)
{
    get_str(obj, "title", c.title, sizeof(c.title));
    get_str(obj, "subtitle", c.subtitle, sizeof(c.subtitle));
    get_str(obj, "rightLabel", c.rightLabel, sizeof(c.rightLabel));
    return true;
}

bool parse_button(ScreenState &s, const char *obj, ComponentStore &c)
{
    get_str(obj, "label", c.buttonLabel, sizeof(c.buttonLabel));
    c.buttonValue = static_cast<int16_t>(get_int(obj, "value", 0));
    bool ok;
    c.buttonAction = parse_action_field(s, obj, "action", &ok);
    return ok;
}

bool parse_spacer(ScreenState &, const char *obj, ComponentStore &c)
{
    c.spacerHeight = static_cast<int16_t>(get_int(obj, "height", 0));
    return true;
}

bool parse_text_area(ScreenState &, const char *obj, ComponentStore &c)
{
    get_str(obj, "text", c.text, sizeof(c.text));
    return true;
}

bool parse_popup(ScreenState &, const char *obj, ComponentStore &c)
{
    get_str(obj, "message", c.text, sizeof(c.text));
    return true;
}

/*
 * Sandboxes/resolves the "image" component's `path` field to an absolute
 * /data path — mirrors main/tool/tool_sd.c's sd_tool_resolve_path() (same
 * two rejections, same "/data" root/main/config.h's SD_TOOL_ROOT)
 * DUPLICATED here rather than shared: this component (xteink_x4) can't
 * reach into main/'s tool_sd.c or config.h for it, since main already
 * REQUIRES xteink_x4 and ESP-IDF rejects a circular REQUIRES the other way
 * (same reasoning as this component's CMakeLists.txt comment about
 * json_util.h — that one only needed a header, this one is
 * security-sensitive so it gets its own inline check instead of trusting
 * whatever the JSON handed hal_sd_read_file()). Keep both in sync if
 * either changes.
 */
bool resolve_sd_path(const char *user_path, char *out, size_t out_sz)
{
    if (!user_path || !user_path[0]) return false;
    if (strstr(user_path, "..") != nullptr) return false;
    if (strchr(user_path, '\\') != nullptr) return false;
    const char *rel = (user_path[0] == '/') ? user_path + 1 : user_path;
    int n = snprintf(out, out_sz, "/data/%s", rel);
    return n > 0 && static_cast<size_t>(n) < out_sz;
}

bool parse_image(ScreenState &, const char *obj, ComponentStore &c)
{
    char rawPath[kImagePathLen];
    get_str(obj, "path", rawPath, sizeof(rawPath));
    if (!resolve_sd_path(rawPath, c.imagePath, sizeof(c.imagePath))) return false;
    c.imageX = static_cast<int16_t>(get_int(obj, "x", 0));
    c.imageY = static_cast<int16_t>(get_int(obj, "y", 0));
    c.imageW = static_cast<int16_t>(get_int(obj, "w", 0));
    c.imageH = static_cast<int16_t>(get_int(obj, "h", 0));
    return true;
}

bool parse_footer(ScreenState &s, const char *obj, ComponentStore &c)
{
    c.footerStart = s.footerCount;
    c.footerCount = 0;
    const char *buttonsArr = json_get_object(obj, "buttons");
    if (!buttonsArr) return true; /* footer with no buttons: allowed, draws nothing */

    for (int i = 0;; i++) {
        size_t len;
        const char *elem = json_array_element(buttonsArr, i, &len);
        if (!elem) break;
        if (s.footerCount >= kMaxFooterButtons) return false;
        if (len >= kItemBufLen) len = kItemBufLen - 1;
        memcpy(g_itemBuf, elem, len);
        g_itemBuf[len] = '\0';

        FooterButtonStore &b = s.footerButtons[s.footerCount];
        get_str(g_itemBuf, "label", b.label, sizeof(b.label));
        b.value = static_cast<int16_t>(get_int(g_itemBuf, "value", 0));
        b.enabled = get_bool(g_itemBuf, "enabled", true);
        bool ok;
        b.action = parse_action_field(s, g_itemBuf, "action", &ok);
        if (!ok) return false;

        s.footerCount++;
        c.footerCount++;
    }
    return true;
}

bool parse_list(ScreenState &s, const char *obj, ComponentStore &c)
{
    c.listStart = s.listItemCount;
    c.listCount = 0;
    c.selectedIndex = static_cast<int16_t>(get_int(obj, "selectedIndex", -1));
    bool ok;
    c.listAction = parse_action_field(s, obj, "action", &ok);
    if (!ok) return false;

    const char *itemsArr = json_get_object(obj, "items");
    if (!itemsArr) return true; /* list with no items: allowed, draws nothing */

    for (int i = 0;; i++) {
        size_t len;
        const char *elem = json_array_element(itemsArr, i, &len);
        if (!elem) break;
        if (s.listItemCount >= kMaxListItems) return false;
        if (len >= kItemBufLen) len = kItemBufLen - 1;
        memcpy(g_itemBuf, elem, len);
        g_itemBuf[len] = '\0';

        ListItemStore &it = s.listItems[s.listItemCount];
        get_str(g_itemBuf, "label", it.label, sizeof(it.label));
        get_str(g_itemBuf, "subtitle", it.subtitle, sizeof(it.subtitle));
        get_str_or_num(g_itemBuf, "value", it.value, sizeof(it.value));
        get_str(g_itemBuf, "icon", it.icon, sizeof(it.icon));
        /* gen_screen.py: item.get("actionValue", item.get("valueId", 0)) */
        it.actionValue = static_cast<int16_t>(get_int(g_itemBuf, "actionValue", get_int(g_itemBuf, "valueId", 0)));
        it.enabled = get_bool(g_itemBuf, "enabled", true);
        it.isHeader = get_bool(g_itemBuf, "isHeader", false);

        s.listItemCount++;
        c.listCount++;
    }
    return true;
}

bool parse_children(ScreenState &s, const char *children_json)
{
    /* json_array_element() returning NULL at index 0 is ambiguous between
     * "not an array" and "a valid empty array" — check the array marker
     * itself first so malformed input is a hard failure, not a silently
     * blank screen. */
    const char *p = children_json;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p != '[') return false;

    s.componentCount = 0;
    s.listItemCount = 0;
    s.footerCount = 0;
    s.actionCount = 0;

    for (int i = 0;; i++) {
        size_t len;
        const char *elem = json_array_element(children_json, i, &len);
        if (!elem) break;
        if (s.componentCount >= kMaxComponents) return false;
        if (len >= kChildBufLen) len = kChildBufLen - 1;
        memcpy(g_childBuf, elem, len);
        g_childBuf[len] = '\0';

        char type[16];
        get_str(g_childBuf, "type", type, sizeof(type));

        ComponentStore &c = s.components[s.componentCount];
        c = ComponentStore{};
        bool ok;
        if (strcmp(type, "header") == 0) {
            c.kind = Kind::Header;
            ok = parse_header(s, g_childBuf, c);
        } else if (strcmp(type, "list") == 0) {
            c.kind = Kind::List;
            ok = parse_list(s, g_childBuf, c);
        } else if (strcmp(type, "footer") == 0) {
            c.kind = Kind::Footer;
            ok = parse_footer(s, g_childBuf, c);
        } else if (strcmp(type, "button") == 0) {
            c.kind = Kind::Button;
            ok = parse_button(s, g_childBuf, c);
        } else if (strcmp(type, "spacer") == 0) {
            c.kind = Kind::Spacer;
            ok = parse_spacer(s, g_childBuf, c);
        } else if (strcmp(type, "textArea") == 0) {
            c.kind = Kind::TextArea;
            ok = parse_text_area(s, g_childBuf, c);
        } else if (strcmp(type, "popup") == 0) {
            c.kind = Kind::Popup;
            ok = parse_popup(s, g_childBuf, c);
        } else if (strcmp(type, "image") == 0) {
            c.kind = Kind::Image;
            ok = parse_image(s, g_childBuf, c);
        } else {
            return false; /* unsupported component type (v1's deliberate subset) */
        }
        if (!ok) return false;
        s.componentCount++;
    }
    return true;
}

/* ------------------------------------------------------------------------
 * Rendering (the ScreenFn) and the "image" component's raw-primitive draw.
 * ------------------------------------------------------------------------ */

bool load_image_header(const char *path, uint16_t *w, uint16_t *h)
{
    uint8_t hdr[5];
    int n = hal_sd_read_file(path, reinterpret_cast<char *>(hdr), sizeof(hdr));
    if (n < 4) return false;
    *w = static_cast<uint16_t>(hdr[0] | (hdr[1] << 8));
    *h = static_cast<uint16_t>(hdr[2] | (hdr[3] << 8));
    return true;
}

const uint8_t *load_image_pixels(const char *path, uint16_t expect_w, uint16_t expect_h)
{
    int n = hal_sd_read_file(path, reinterpret_cast<char *>(g_imageBuf), sizeof(g_imageBuf));
    if (n < 4) return nullptr;
    uint16_t w = static_cast<uint16_t>(g_imageBuf[0] | (g_imageBuf[1] << 8));
    uint16_t h = static_cast<uint16_t>(g_imageBuf[2] | (g_imageBuf[3] << 8));
    if (w != expect_w || h != expect_h) return nullptr;
    size_t row_bytes = static_cast<size_t>(w + 7) / 8;
    size_t need = 4 + row_bytes * h;
    if (need > static_cast<size_t>(n)) return nullptr;
    return g_imageBuf + 4;
}

bool image_in_bounds(const ScreenT &screen, int16_t x, int16_t y, int16_t w, int16_t h)
{
    const freeink::ui::DeviceContext &dc = screen.device();
    if (w <= 0 || h <= 0) return false;
    if (x < 0 || y < 0) return false;
    if (x + w > dc.width || y + h > dc.height) return false;
    return true;
}

void draw_image(ScreenT &screen, const ComponentStore &c)
{
    uint16_t iw = 0, ih = 0;
    if (!load_image_header(c.imagePath, &iw, &ih)) return;
    int16_t w = c.imageW > 0 ? c.imageW : static_cast<int16_t>(iw);
    int16_t h = c.imageH > 0 ? c.imageH : static_cast<int16_t>(ih);
    if (!image_in_bounds(screen, c.imageX, c.imageY, w, h)) return;
    const uint8_t *pixels = load_image_pixels(c.imagePath, iw, ih);
    if (!pixels) return;
    freeink::ui::BitmapRef bmp{pixels, iw, ih, freeink::ui::BitmapFormat::BW1, /*progmem=*/false};
    freeink::ui::Rect rect{c.imageX, c.imageY, w, h};
    screen.target().bitmap(rect, bmp, freeink::ui::BitmapMode::Contain);
}

} // namespace

bool screen_json_apply(const char *screen_id, const char *children_json, bool is_update)
{
    if (!children_json) return false;
    if (is_update && !g_active.active) return false;

    if (!parse_children(g_staging, children_json)) return false;

    g_staging.active = true;
    if (is_update) {
        strncpy(g_staging.screenId, g_active.screenId, sizeof(g_staging.screenId) - 1);
        g_staging.screenId[sizeof(g_staging.screenId) - 1] = '\0';
    } else if (screen_id && screen_id[0]) {
        strncpy(g_staging.screenId, screen_id, sizeof(g_staging.screenId) - 1);
        g_staging.screenId[sizeof(g_staging.screenId) - 1] = '\0';
    } else {
        g_staging.screenId[0] = '\0';
    }

    g_active = g_staging; /* one struct copy: staging never partially visible */
    return true;
}

bool screen_json_active() { return g_active.active; }

const char *screen_json_id() { return g_active.screenId; }

void screen_json_clear() { g_active = ScreenState{}; }

const char *screen_json_action_name(freeink::ui::ActionId id)
{
    if (id == NO_ACTION || id > static_cast<ActionId>(g_active.actionCount)) return nullptr;
    return g_active.actionNames[id - 1];
}

void screen_json_render(ScreenT &screen, void *)
{
    /* Rebuilt fresh from g_active every render call (~50ms cadence); safe
     * as file-static scratch since nothing retains a pointer into these
     * past the Screen::list()/footer() call that consumes them. */
    static freeink::ui::ListItem realItems[kMaxListItems];
    static freeink::ui::FooterAction realFooter[kMaxFooterButtons];

    for (int i = 0; i < g_active.componentCount; i++) {
        const ComponentStore &c = g_active.components[i];
        switch (c.kind) {
        case Kind::Header:
            screen.header(c.title[0] ? c.title : nullptr, c.subtitle[0] ? c.subtitle : nullptr,
                          c.rightLabel[0] ? c.rightLabel : nullptr);
            break;

        case Kind::List: {
            int n = c.listCount;
            if (n > kMaxListItems) n = kMaxListItems; /* defensive; parse already enforces this */
            for (int j = 0; j < n; j++) {
                const ListItemStore &src = g_active.listItems[c.listStart + j];
                freeink::ui::ListItem &dst = realItems[j];
                dst = freeink::ui::ListItem{};
                dst.label = src.label[0] ? src.label : nullptr;
                dst.subtitle = src.subtitle[0] ? src.subtitle : nullptr;
                dst.value = src.value[0] ? src.value : nullptr;
                dst.actionValue = src.actionValue;
                dst.enabled = src.enabled;
                dst.isHeader = src.isHeader;
                if (src.icon[0]) {
                    /* 16px only: list rows are the smaller of the two
                     * generated sizes (icons_gen.h has 16/24), and rows are
                     * themselves close to that height. */
                    const freeink::Icon *icon = find_icon(src.icon, 16);
                    if (icon) dst.icon = freeink::ui::bitmapFromIcon(*icon);
                }
            }
            freeink::ui::ListProps props{};
            props.items = realItems;
            props.count = static_cast<uint16_t>(n);
            props.selectedIndex = c.selectedIndex;
            props.action = c.listAction;
            screen.list(props);
            break;
        }

        case Kind::Footer: {
            int n = c.footerCount;
            if (n > kMaxFooterButtons) n = kMaxFooterButtons;
            for (int j = 0; j < n; j++) {
                const FooterButtonStore &src = g_active.footerButtons[c.footerStart + j];
                realFooter[j] = freeink::ui::FooterAction{src.label[0] ? src.label : nullptr, src.action, src.value,
                                                           freeink::ui::StateNormal, src.enabled};
            }
            /* Screen::footer() reserves footerHeight of layout space even
             * for a 0-count call (its emptiness check runs after take()) —
             * skip the call entirely for an empty footer instead of eating
             * that space for nothing. */
            if (n > 0) screen.footer(realFooter, static_cast<uint8_t>(n));
            break;
        }

        case Kind::Button:
            screen.button(c.buttonLabel[0] ? c.buttonLabel : nullptr, c.buttonAction, c.buttonValue);
            break;

        case Kind::Spacer:
            screen.spacer(c.spacerHeight);
            break;

        case Kind::TextArea: {
            freeink::ui::TextAreaProps props{};
            props.text = c.text;
            props.showCaret = false;
            screen.textArea(props);
            break;
        }

        case Kind::Popup:
            screen.popup(c.text);
            break;

        case Kind::Image:
            draw_image(screen, c);
            break;
        }
    }
}

} // namespace espclaw
