/*
 * ACME-433 - backlight power management.
 * SPDX-License-Identifier: MIT
 */

#include "core/power.h"

#include <M5Cardputer.h>

#include "core/settings.h"
#include "input/input.h"

namespace acme433::core {
namespace {

constexpr uint8_t kFull = 255;
constexpr uint8_t kDim = 40;
constexpr uint8_t kOff = 0;

uint8_t  g_level = kFull;
uint32_t g_lastActive = 0;
bool     g_init = false;

void apply(uint8_t level) {
    if (g_level == level) return;
    g_level = level;
    M5Cardputer.Display.setBrightness(level);
}

}  // namespace

void powerKeepAwake() {
    apply(kFull);
    g_lastActive = millis();
}

void powerUpdate() {
    if (!g_init) {
        g_init = true;
        g_lastActive = millis();
    }

    if (input::anyHeld()) {  // any held key counts as activity
        powerKeepAwake();
        return;
    }

    const auto& s = settings();
    uint32_t    since = millis() - g_lastActive;
    uint32_t    dimMs = static_cast<uint32_t>(kDimOptions[s.dim]) * 1000u;
    uint32_t    offMs = static_cast<uint32_t>(kDimOptions[s.off]) * 1000u;

    if (since >= offMs) {
        apply(kOff);
    } else if (since >= dimMs) {
        apply(kDim);
    } else {
        apply(kFull);
    }
}

}  // namespace acme433::core
