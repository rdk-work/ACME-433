/*
 * ACME-433 - shared screen chrome.
 *
 * Every screen draws its frame through these primitives so headers,
 * hints, rows and activity animations look identical everywhere. All
 * functions render into the given target (sprite or panel); the
 * caller owns blitting.
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstdint>

#include <M5GFX.h>

#include "ui/theme.h"

namespace acme433::ui::draw {

// Width available to a row label (value column reserved on the right).
inline constexpr int32_t rowLabelW(bool, bool hasValue) {
    return (hasValue ? kScreenW - kMarginX - 74 : kScreenW - kMarginX - 2) -
           (kMarginX + 12);
}

// Header band with a left-aligned title.
void header(lgfx::LGFXBase& d, const char* text);

// Bottom hint row: accent, centered.
void hint(lgfx::LGFXBase& d, const char* text);

// Small status pill in the header band: card backing with accent
// text, right-aligned at `right` (screen x), centered on `y`.
void chip(lgfx::LGFXBase& d, const char* text, int32_t right, int32_t y);

// A live stat: "<value> <label>" drawn as one centered unit.
void statPair(lgfx::LGFXBase& d, int32_t cx, int32_t y, const char* value,
              const char* label, uint16_t valueColor);

// Full-width list row. A colored rail identifies the selected row.
// Long labels scroll as a marquee
// when a nonzero `frame` is given (millis()/66 ~ 15 fps).
void row(lgfx::LGFXBase& d, int32_t y, const char* label, bool selected,
         const char* value = nullptr, uint32_t frame = 0,
         uint16_t valueColor = kFg);

// Text clipped to [x, x+w). If it fits it is drawn still; otherwise it
// scrolls right-to-left and back with holds at both ends.
void marquee(lgfx::LGFXBase& d, int32_t x, int32_t y, int32_t w,
             const char* text, uint16_t color, uint32_t frame);

// Static text that never scrolls: fits [x, x+w), truncated with ".."
// when it overflows. Middle-left datum, current font.
void textFit(lgfx::LGFXBase& d, int32_t x, int32_t y, int32_t w,
             const char* text, uint16_t color);

// Right-aligned twin of textFit: the text ends at x; overflow drops
// leading characters (the tail - usually a value - stays visible).
void textFitR(lgfx::LGFXBase& d, int32_t x, int32_t y, int32_t w,
              const char* text, uint16_t color);

// Vertical scrollbar: dim track with a proportional accent thumb.
// Drawn only when `count` exceeds `visible`.
void scrollbar(lgfx::LGFXBase& d, int32_t x, int32_t y, int32_t h,
               uint8_t count, uint8_t visible, uint8_t top);

// Four signal-strength bars, bottom-aligned at (right, baseY), lit
// left-to-right as RSSI rises.
void rssiBars(lgfx::LGFXBase& d, int32_t right, int32_t baseY, int32_t rssi);

// Traveling pixel waveform ("signal" activity animation). Advance
// `frame` at ~15 fps; centered on (cx, cy), ~126 px wide.
void wave(lgfx::LGFXBase& d, int32_t cx, int32_t cy, uint32_t frame);

// The app-wide full-screen backbuffer. Allocated once on first use and
// never freed: internal RAM has no PSRAM to fall back on, and repeated
// 64 KB allocate/free cycles end up fragmented by the radio drivers,
// so a per-screen buffer re-created each session eventually fails to
// find a contiguous block. One sprite, kept forever, is the only
// pattern that always works.
lgfx::LGFX_Sprite& appSprite();

}  // namespace acme433::ui::draw
