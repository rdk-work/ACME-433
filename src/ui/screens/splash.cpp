/*
 * ACME-433 - splash screen.
 * SPDX-License-Identifier: MIT
 */

#include "ui/screens/splash.h"

#include <M5Cardputer.h>

#include "input/input.h"
#include "ui/assets/splash.h"
#include "ui/screens/menu.h"
#include "ui/theme.h"

namespace acme433::ui {

static_assert(asset::splash::kWidth == kScreenW && asset::splash::kHeight == kScreenH);
static_assert(sizeof(asset::splash::kBitmap) == kScreenW * kScreenH * sizeof(uint16_t));

void SplashScreen::enter() {
    m_shownAt = millis();

    M5GFX& d = M5Cardputer.Display;
    d.fillScreen(kBg);
    d.pushImage(0, 0, asset::splash::kWidth, asset::splash::kHeight,
                asset::splash::kBitmap);
}

void SplashScreen::update() {
    uint32_t     now = millis();
    bool         keyPressed = false;
    input::Event ev;
    while ((ev = input::next()).key != input::Key::kNone || ev.ascii)
        keyPressed = true;

    bool minTime = (now - m_shownAt) >= kMinShownMs;
    bool maxTime = (now - m_shownAt) >= kMaxShownMs;
    if (maxTime || (keyPressed && minTime)) screens().replace(new MenuScreen);
}

}  // namespace acme433::ui
