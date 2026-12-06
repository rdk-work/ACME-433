/*
 * ACME-433 - placeholder for unreleased tools.
 * SPDX-License-Identifier: MIT
 */

#include "ui/screens/coming_soon.h"

#include <M5Cardputer.h>

#include "input/input.h"
#include "ui/draw.h"
#include "ui/theme.h"

namespace acme433::ui {

void ComingSoonScreen::enter() {
    M5GFX& d = M5Cardputer.Display;
    d.fillScreen(kBg);
    draw::header(d, m_name);
    d.setFont(kFontBody);
    d.setTextColor(kGrey);
    d.setTextDatum(lgfx::textdatum_t::middle_center);
    d.drawString("COMING SOON", 120, 78);
    draw::hint(d, "BACK");
}

void ComingSoonScreen::update() {
    input::Event ev;
    while ((ev = input::next()).key != input::Key::kNone || ev.ascii) {
        if (ev.press &&
            (ev.key == input::Key::kBack || ev.key == input::Key::kEsc ||
             ev.key == input::Key::kEnter)) {
            requestExit();
            return;
        }
    }
}

}  // namespace acme433::ui
