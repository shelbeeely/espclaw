/*
 * ESPClaw - agent/session_store_sd.h
 * SD-card persistence for the conversation history ring buffer
 * (xteink_x4 only). See session_store_sd.c for the on-disk format.
 */
#ifndef SESSION_STORE_SD_H
#define SESSION_STORE_SD_H

#include "session.h"

/* Rewrite /espclaw/session.jsonl from the current contents of `s` in
 * logical (oldest-first) order. Cheap and bounded: at most
 * MAX_HISTORY_TURNS lines, so a full rewrite on every mutation is fine —
 * no rotation/truncation logic needed. No-op (silently) if the SD card
 * isn't ready. */
void session_store_sd_persist(const session_t *s);

/* Load /espclaw/session.jsonl (if present) into a freshly-init'd `s`,
 * oldest-first, capped at MAX_HISTORY_TURNS lines. No-op if the file is
 * missing or the SD card isn't ready — `s` is left as session_init() set
 * it (empty). */
void session_store_sd_replay(session_t *s);

#endif /* SESSION_STORE_SD_H */
