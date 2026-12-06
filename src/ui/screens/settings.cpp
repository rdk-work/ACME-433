/*
 * ACME-433 - settings screen.
 *
 * Frequency, modulation and display timers on a 240x135 canvas.
 * UP/DOWN moves the selection, LEFT/RIGHT cycles the value of the
 * selected row (held keys repeat), BACK/ESC/ENTER exits. Changes
 * persist to /acme/config.cfg on the SD card.
 *
 * SPDX-License-Identifier: MIT
 */

#include "ui/screens/settings.h"

#include <M5Cardputer.h>

#include "core/rf.h"
#include "core/settings.h"
#include "input/input.h"
#include "ui/draw.h"
#include "ui/theme.h"

namespace acme433::ui {
namespace {

constexpr uint32_t kRepeatMs = 240;
constexpr int32_t  kRowY0 = 46;     // first row center
constexpr int32_t  kRowPitch = 17;  // settings rows are a bit taller

struct Row {
    const char* label;
    const char* (*value)(uint8_t);
};

char g_valueLabel[12];

const char* freqValue(uint8_t index) {
    snprintf(g_valueLabel, sizeof(g_valueLabel), "%.2f MHZ",
             core::kFreqOptions[index]);
    return g_valueLabel;
}

const char* modValue(uint8_t index) {
    return core::kModNames[index];
}

const char* secondsValue(uint8_t index) {
    uint16_t s = core::kDimOptions[index];
    if (s >= 60 && s % 60 == 0) {
        snprintf(g_valueLabel, sizeof(g_valueLabel), "%uM", s / 60);
    } else {
        snprintf(g_valueLabel, sizeof(g_valueLabel), "%uS", s);
    }
    return g_valueLabel;
}

constexpr uint8_t kRowCount = 4;

constexpr Row kRows[kRowCount] = {
    {"FREQUENCY", freqValue},
    {"MODULATION", modValue},
    {"DIM DISPLAY", secondsValue},
    {"DISPLAY OFF", secondsValue},
};

}  // namespace

void SettingsScreen::enter() {
    render();
}

void SettingsScreen::exit() {}

void SettingsScreen::update() {
    input::Event ev;
    while ((ev = input::next()).key != input::Key::kNone || ev.ascii) {
        if (!ev.press) continue;
        m_lastRepeat = millis();
        switch (ev.key) {
            case input::Key::kUp:
                m_row = (m_row + kRowCount - 1) % kRowCount;
                render();
                break;
            case input::Key::kDown:
                m_row = (m_row + 1) % kRowCount;
                render();
                break;
            case input::Key::kLeft:
                cycleRow(-1);
                break;
            case input::Key::kRight:
                cycleRow(+1);
                break;
            case input::Key::kBack:
            case input::Key::kEsc:
            case input::Key::kEnter:
                requestExit();
                return;
            default:
                break;
        }
    }

    // Hold-to-repeat on row move and value cycle. m_lastRepeat is
    // refreshed on every press so the repeat cannot fire early.
    uint32_t now = millis();
    if (now - m_lastRepeat >= kRepeatMs) {
        if (input::isHeld(input::Key::kUp) ||
            input::isHeld(input::Key::kDown)) {
            m_lastRepeat = now;
            m_row =
                (m_row + (input::isHeld(input::Key::kUp) ? kRowCount - 1 : 1)) %
                kRowCount;
            render();
        } else if (input::isHeld(input::Key::kLeft) ||
                   input::isHeld(input::Key::kRight)) {
            m_lastRepeat = now;
            cycleRow(input::isHeld(input::Key::kLeft) ? -1 : +1);
        }
    }
}

void SettingsScreen::cycleRow(int32_t delta) {
    const auto& s = core::settings();
    switch (m_row) {
        case 0:
            m_saveError = core::setFreq((s.freq + delta + core::kFreqCount) %
                                        core::kFreqCount);
            core::rfSetFrequency(core::kFreqOptions[core::settings().freq]);
            break;
        case 1:
            m_saveError = core::setMod((s.mod + delta + core::kModCount) % core::kModCount);
            core::rfSetMode(core::settings().mod);
            break;
        case 2:
            m_saveError = core::setDim((s.dim + delta + core::kDimCount) % core::kDimCount);
            break;
        case 3:
            m_saveError = core::setOff((s.off + delta + core::kDimCount) % core::kDimCount);
            break;
        default:
            break;
    }
    render();
}

void SettingsScreen::render() {
    lgfx::LGFX_Sprite& buf = draw::appSprite();
    lgfx::LGFXBase& d = buf.getBuffer()
                            ? static_cast<lgfx::LGFXBase&>(buf)
                            : static_cast<lgfx::LGFXBase&>(M5Cardputer.Display);
    const auto&     s = core::settings();

    d.fillScreen(kBg);
    draw::header(d, "SETTINGS");

    uint8_t values[kRowCount] = {s.freq, s.mod, s.dim, s.off};
    for (uint8_t i = 0; i < kRowCount; i++) {
        int32_t y = kRowY0 + i * kRowPitch;
        char    val[12];
        snprintf(val, sizeof(val), "%s", kRows[i].value(values[i]));
        draw::row(d, y, kRows[i].label, i == m_row, val);
    }

    draw::hint(d, m_saveError ? m_saveError : "< > CHANGE   UP/DOWN MOVE   BACK");

    if (buf.getBuffer()) buf.pushSprite(0, 0);
}

}  // namespace acme433::ui
