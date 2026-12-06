/*
 * ACME-433 - TCA8418 keyboard driver.
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <Arduino.h>

namespace acme433::input {

enum class Key : uint8_t {
    kUp = 0,
    kDown,
    kLeft,
    kRight,
    kEnter,
    kBack,
    kEsc,
    kNone,
};

inline constexpr uint8_t kKeyCount = static_cast<uint8_t>(Key::kNone);

struct Event {
    Key  key = Key::kNone;
    char ascii = 0;
    bool press = false;
};

void  init();
void  update();
Event next();
bool  isHeld(Key key);
void  flush();

// True while any key is held - used by the backlight power manager.
bool anyHeld();

}  // namespace acme433::input
