/*
 * ACME-433 - design system: palette, screen metrics, fonts.
 *
 * The warm amber and dark brown palette follows the startup illustration.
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

inline constexpr uint16_t kBg = 0x18A2;
inline constexpr uint16_t kFg = 0xFF9A;
inline constexpr uint16_t kGrey = 0xD5D3;    // secondary text
inline constexpr uint16_t kDim = 0xB4AE;     // hints and disabled controls
inline constexpr uint16_t kCard = 0x3124;
inline constexpr uint16_t kHeader = 0x3923;
inline constexpr uint16_t kLine = 0x6226;
inline constexpr uint16_t kAccent = 0xF5AA;
inline constexpr uint16_t kOnAccent = 0x28C2;
inline constexpr uint16_t kRed = 0xFBCB;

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
