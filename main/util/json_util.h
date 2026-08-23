/*
 * ESPClaw - util/json_util.h
 * Lightweight JSON field extraction without cJSON (saves ~20KB on C3).
 * Step 6: used by tool registry to extract tool_use fields from LLM response.
 */
#ifndef JSON_UTIL_H
#define JSON_UTIL_H

#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Extract a string field value from JSON object (first occurrence).
 * e.g. json_get_str("{\"name\":\"gpio_write\"}", "name", buf, sizeof(buf))
 * Returns true on success. Output is NUL-terminated and JSON-unescaped.
 */
bool json_get_str(const char *json, const char *key, char *out, size_t out_sz);

/*
 * Extract an integer field value from JSON object.
 * Returns true on success.
 */
bool json_get_int(const char *json, const char *key, int *out);

/*
 * Find the start of a JSON object or array for the given key.
 * Returns pointer into json, or NULL if not found.
 * e.g. key="input" would return pointer to "{\"pin\":2,\"state\":1}"
 */
const char *json_get_object(const char *json, const char *key);

/*
 * Copy a complete JSON object/array from src into dst.
 * Properly handles nested structures and escaped strings.
 * Returns characters copied (excl. NUL), or -1 on error.
 * Use this instead of json_get_object when you need a standalone copy.
 */
int json_copy_object(const char *src, char *dst, size_t dst_sz);

/*
 * Unescape a JSON string in-place (modifies buf).
 * Converts \" → ", \n → newline, \\ → \, etc.
 */
void json_unescape(char *buf);

/*
 * Returns a pointer to the start of the Nth (0-based) top-level element of
 * a JSON array string (as returned by json_get_object()/json_copy_object(),
 * or any pointer whose first non-space character is '['), and writes its
 * byte length to *len_out. Elements may themselves be objects/arrays/
 * strings containing commas/brackets — only top-level depth is counted, the
 * same brace/bracket/string tracking json_copy_object() uses. Returns NULL
 * (and does not touch *len_out) if array_json isn't an array or index is
 * out of range.
 */
const char *json_array_element(const char *array_json, int index, size_t *len_out);

#ifdef __cplusplus
}
#endif

#endif /* JSON_UTIL_H */
