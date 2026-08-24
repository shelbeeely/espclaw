/*
 * ESPClaw - components/xteink_x4/src/eink_app_types.h
 *
 * The one FreeInkApp<> instantiation this component uses, shared between
 * eink_bridge.cpp (owns the actual App instance + drives render/present)
 * and screen_json.cpp (the JSON-schema interpreter, whose ScreenFn/render
 * code needs the exact same Screen<> type). Kept in its own header so
 * neither .cpp has to guess the other's template parameters.
 *
 * kMaxInteractions covers one screen's worth of hittable elements: a
 * header (no interaction in v1), a handful of list rows, and a couple of
 * footer buttons. 16 gives real headroom over a typical 5-row list + 2
 * footer buttons + spare; FreeInkUI's InteractionBuffer::overflowed()
 * degrades safely (drops extra registrations) rather than corrupting
 * anything if a screen ever exceeds it.
 */
#pragma once

#include <FreeInkApp.h>

namespace espclaw {

constexpr size_t kMaxInteractions = 16;
constexpr size_t kMaxHandlers = 2;
using App = freeink::ui::FreeInkApp<kMaxInteractions, kMaxHandlers>;
using ScreenT = App::ScreenType;

} // namespace espclaw
