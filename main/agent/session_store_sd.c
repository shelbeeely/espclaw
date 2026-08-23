/*
 * ESPClaw - agent/session_store_sd.c
 * SD-card persistence for the conversation history ring buffer
 * (xteink_x4 only, hooked from session.c under CONFIG_ESPCLAW_CHANNEL_EINK).
 *
 * Format: one flat JSON object per line (JSONL), field-for-field mirroring
 * conversation_msg_t — deliberately flat rather than a JSON array, since
 * json_util.c's json_get_str/json_get_int are first-occurrence-in-string
 * extractors with no array awareness; a flat per-line format lets replay
 * reuse those exact helpers with no new parser.
 *
 * The whole ring buffer (bounded at MAX_HISTORY_TURNS turns) is rewritten
 * on every mutation — simple and safely bounded, no rotation needed.
 */
#include "session_store_sd.h"
#include "hal_sd.h"
#include "util/text_buffer.h"
#include "util/json_util.h"
#include "config.h"
#include <string.h>
#include <stdio.h>

#define SESSION_SD_PATH "/espclaw/session.jsonl"

/* Generous-but-bounded: MAX_MESSAGE_LEN per turn plus escaping/JSON
 * overhead, not stack-local (see tool_memory.c's static-buffer rationale —
 * same 8KB-agent-task-stack precondition applies here). Under-sizing this
 * is safe (text_buffer_append_fmt truncates rather than corrupting memory)
 * — it would just drop the tail of history, never crash. */
#define SESSION_SD_BUF_SIZE ((MAX_HISTORY_TURNS) * (MAX_MESSAGE_LEN + 200) + 64)
#define SESSION_SD_ESC_SIZE (MAX_MESSAGE_LEN * 2 + 64)

/* Same escaping rules as session.c's private json_escape() (kept as a
 * separate copy rather than a shared symbol, so this file stays fully
 * isolated and session.h's public API is untouched). Truncates rather
 * than overflowing if `out` is too small. */
static void json_escape_line(const char *src, char *out, size_t out_sz)
{
    size_t pos = 0;
    for (; *src && pos + 6 < out_sz; src++) {
        unsigned char c = (unsigned char)*src;
        switch (c) {
        case '"':  out[pos++] = '\\'; out[pos++] = '"';  break;
        case '\\': out[pos++] = '\\'; out[pos++] = '\\'; break;
        case '\n': out[pos++] = '\\'; out[pos++] = 'n';  break;
        case '\r': out[pos++] = '\\'; out[pos++] = 'r';  break;
        case '\t': out[pos++] = '\\'; out[pos++] = 't';  break;
        default:
            if (c < 0x20) {
                pos += (size_t)snprintf(out + pos, out_sz - pos, "\\u%04x", c);
            } else {
                out[pos++] = (char)c;
            }
        }
    }
    out[pos] = '\0';
}

void session_store_sd_persist(const session_t *s)
{
    if (!hal_sd_ready()) return;

    static char buf[SESSION_SD_BUF_SIZE];
    static char esc[SESSION_SD_ESC_SIZE];

    text_buffer_t tb;
    text_buffer_init(&tb, buf, sizeof(buf));

    for (int i = 0; i < s->count; i++) {
        int idx = (s->head + i) % MAX_HISTORY_TURNS;
        const conversation_msg_t *m = &s->turns[idx];

        json_escape_line(m->content, esc, sizeof(esc));
        text_buffer_append_fmt(&tb,
            "{\"role\":\"%s\",\"content\":\"%s\",\"is_tool_use\":%d,"
            "\"is_tool_result\":%d,\"tool_id\":\"%s\",\"tool_name\":\"%s\"}\n",
            m->role, esc, m->is_tool_use ? 1 : 0, m->is_tool_result ? 1 : 0,
            m->tool_id, m->tool_name);
    }

    hal_sd_write_file(SESSION_SD_PATH, buf, text_buffer_len(&tb));
}

void session_store_sd_replay(session_t *s)
{
    if (!hal_sd_ready()) return;

    static char buf[SESSION_SD_BUF_SIZE];
    int n = hal_sd_read_file(SESSION_SD_PATH, buf, sizeof(buf));
    if (n <= 0) return;

    char *line = buf;
    while (line && *line && s->count < MAX_HISTORY_TURNS) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = '\0';

        if (*line) {
            conversation_msg_t *m = &s->turns[s->count];
            memset(m, 0, sizeof(*m));

            json_get_str(line, "role", m->role, sizeof(m->role));
            json_get_str(line, "content", m->content, sizeof(m->content));
            json_get_str(line, "tool_id", m->tool_id, sizeof(m->tool_id));
            json_get_str(line, "tool_name", m->tool_name, sizeof(m->tool_name));

            int iv = 0;
            json_get_int(line, "is_tool_use", &iv);
            m->is_tool_use = (iv != 0);
            iv = 0;
            json_get_int(line, "is_tool_result", &iv);
            m->is_tool_result = (iv != 0);

            s->count++;
        }

        line = nl ? nl + 1 : NULL;
    }
    s->head = 0;
}
