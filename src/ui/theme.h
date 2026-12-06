/*
 * ACME-433 - design system: palette, screen metrics, fonts.
 *
 * The violet, cyan and magenta palette follows the startup illustration.
 * All screens share the same 240 x 135 layout metrics.
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <M5GFX.h>

namespace acme433::ui {

inline constexpr int kScreenW = 240;
inline constexpr int kScreenH = 135;

// ---- palette ----

inline constexpr uint16_t kBg = lgfx::color565(0x10, 0x0F, 0x20);
inline constexpr uint16_t kFg = lgfx::color565(0xFC, 0xEF, 0xD1);
inline constexpr uint16_t kGrey = lgfx::color565(0xCA, 0xC6, 0xE0);
inline constexpr uint16_t kDim = lgfx::color565(0x9E, 0x9A, 0xBA);
inline constexpr uint16_t kCard = lgfx::color565(0x22, 0x20, 0x38);
inline constexpr uint16_t kHeader = lgfx::color565(0x1B, 0x18, 0x30);
inline constexpr uint16_t kLine = lgfx::color565(0x54, 0x4C, 0x72);
inline constexpr uint16_t kAccent = lgfx::color565(0x6C, 0xE9, 0xEE);
inline constexpr uint16_t kOnAccent = kBg;
inline constexpr uint16_t kRed = lgfx::color565(0xFF, 0x76, 0xA9);

// ---- metrics ----

inline constexpr int kRadius = 4;

inline constexpr int32_t kTitleY = 15;    // header text center
inline constexpr int32_t kTitleSep = 28;  // top of the header rule
inline constexpr int32_t kBodyTop = 40;   // first row center
inline constexpr int32_t kHintY = 128;    // bottom hint row
inline constexpr int32_t kMarginX = 10;   // chrome side margin

inline constexpr int32_t kRowStep = 18;  // list row pitch
inline constexpr int32_t kBarHalf = 8;   // selection bar half height
inline constexpr int32_t kRowInset = 4;  // selection bar side inset

// ---- fonts ----

inline constexpr const lgfx::IFont* kFontHero = &lgfx::fonts::DejaVu24;
inline constexpr const lgfx::IFont* kFontTitle = &lgfx::fonts::DejaVu18;
inline constexpr const lgfx::IFont* kFontBody = &lgfx::fonts::DejaVu12;
inline constexpr const lgfx::IFont* kFontSmall = &lgfx::fonts::DejaVu9;

}  // namespace acme433::ui
