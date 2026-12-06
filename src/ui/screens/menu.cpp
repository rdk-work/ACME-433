/*
 * ACME-433 - retro home menu.
 * SPDX-License-Identifier: MIT
 */

#include "ui/screens/menu.h"

#include <M5Cardputer.h>
#include <cstring>

#include "config.h"
#include "core/settings.h"
#include "input/input.h"
#include "ui/draw.h"
#include "ui/screens/settings.h"
#include "ui/screens/tool_menu.h"

namespace acme433::ui {
namespace {

constexpr int32_t kFirstRowY = 29;
constexpr int32_t kMenuRowHeight = 19;
constexpr int32_t kMenuRowPitch = 21;
constexpr int32_t kStatusTop = 115;
constexpr uint32_t kBatteryUpdateMs = 1500;
constexpr int kTabCount = static_cast<int>(core::Tab::kCount);
static_assert(kFirstRowY + (kTabCount - 1) * kMenuRowPitch + kMenuRowHeight <= kStatusTop);

void drawBrand(lgfx::LGFXBase& target) {
    constexpr char brand[] = ACME433_NAME;
    constexpr int32_t y = 13;
    constexpr int32_t x = 36;
    target.drawLine(18, 4, 27, 8, kAccent);
    target.drawFastVLine(27, 8, 10, kAccent);
    target.drawLine(27, 17, 18, 22, kAccent);
    target.drawLine(18, 22, 9, 17, kAccent);
    target.drawFastVLine(9, 8, 10, kAccent);
    target.drawLine(9, 8, 18, 4, kAccent);
    target.drawFastHLine(12, 14, 4, kRed);
    target.drawLine(15, 14, 17, 9, kRed);
    target.drawLine(17, 9, 20, 17, kRed);
    target.drawLine(20, 17, 23, 12, kRed);
    target.setFont(kFontTitle);
    target.setTextDatum(lgfx::textdatum_t::middle_left);
    target.setTextColor(kFg);
    const int32_t prefix = target.drawString("ACME", x, y);
    target.setTextColor(kAccent);
    target.drawString(brand + 4, x + prefix, y);
    target.drawFastHLine(0, 25, kScreenW, kLine);
}

void drawBattery(lgfx::LGFXBase& target) {
    const int level = M5Cardputer.Power.getBatteryLevel();
    if (level < 0 || level > 100) return;

    constexpr int32_t textRight = kScreenW - 9;
    char text[8];
    snprintf(text, sizeof(text), "%d%%", level);
    target.setFont(kFontSmall);
    const int32_t textWidth = target.textWidth(text);
    const int32_t x = textRight - textWidth - 25;
    constexpr int32_t y = 8;
    const uint16_t color = level < 10 ? kRed : kAccent;
    target.drawRoundRect(x, y, 18, 10, 2, kGrey);
    target.fillRect(x + 18, y + 3, 2, 4, kGrey);
    const int32_t fill = 14 * level / 100;
    if (fill) target.fillRect(x + 2, y + 2, fill, 6, color);

    draw::textFitR(target, textRight, 13, textWidth, text, kFg);
}

void drawMenuIcon(lgfx::LGFXBase& target, core::Tab tab, int32_t x, int32_t y, uint16_t color) {
    switch (tab) {
        case core::Tab::kScan:
            target.fillCircle(x + 8, y + 5, 2, color);
            target.drawLine(x + 8, y + 7, x + 5, y + 15, color);
            target.drawLine(x + 8, y + 7, x + 11, y + 15, color);
            target.drawFastHLine(x + 4, y + 15, 9, color);
            target.drawFastVLine(x + 4, y + 3, 5, color);
            target.drawFastVLine(x + 12, y + 3, 5, color);
            target.drawFastVLine(x + 1, y + 1, 9, color);
            target.drawFastVLine(x + 15, y + 1, 9, color);
            break;
        case core::Tab::kLibrary:
            target.drawRoundRect(x, y + 5, 17, 11, 2, color);
            target.drawFastHLine(x + 2, y + 2, 6, color);
            target.drawFastVLine(x + 2, y + 2, 3, color);
            target.drawLine(x + 7, y + 2, x + 10, y + 5, color);
            break;
        case core::Tab::kProtocols:
            target.drawRoundRect(x, y + 1, 17, 15, 2, color);
            target.drawFastHLine(x + 2, y + 11, 3, color);
            target.drawFastVLine(x + 5, y + 5, 7, color);
            target.drawFastHLine(x + 5, y + 5, 6, color);
            target.drawFastVLine(x + 11, y + 5, 7, color);
            target.drawFastHLine(x + 11, y + 11, 4, color);
            break;
        case core::Tab::kSettings:
            for (int32_t row = 0; row < 3; ++row) {
                const int32_t line = y + 4 + row * 5;
                target.drawFastHLine(x + 1, line, 17, color);
                target.fillRect(x + (row == 1 ? 12 : 5), line - 2, 3, 5, color);
            }
            break;
        default:
            break;
    }
}

void drawMenuRow(lgfx::LGFXBase& target, uint8_t index, bool selected) {
    const auto tab = static_cast<core::Tab>(index);
    const int32_t y = kFirstRowY + index * kMenuRowPitch;
    const int32_t center = y + kMenuRowHeight / 2;
    const uint16_t ink = selected ? kOnAccent : kFg;
    if (selected) {
        target.fillRoundRect(7, y, kScreenW - 14, kMenuRowHeight, 2, kAccent);
        target.drawLine(kScreenW - 20, center - 4, kScreenW - 16, center, kOnAccent);
        target.drawLine(kScreenW - 16, center, kScreenW - 20, center + 4, kOnAccent);
    }

    drawMenuIcon(target, tab, 14, y + 1, selected ? kOnAccent : kAccent);
    target.setFont(kFontBody);
    draw::textFit(target, 37, center, kScreenW - 61, core::tabName(tab), ink);
}

void drawRadioStatus(lgfx::LGFXBase& target) {
    const auto& config = core::settings();
    target.fillRect(0, kStatusTop, kScreenW, kScreenH - kStatusTop, kHeader);
    char frequency[18];
    snprintf(frequency, sizeof(frequency), "%.2f MHz", core::kFreqOptions[config.freq]);
    if (char* decimal = strchr(frequency, '.')) *decimal = ',';

    constexpr int32_t center = (kStatusTop + kScreenH) / 2;
    target.setFont(kFontSmall);
    draw::textFit(target, 12, center, kScreenW / 2, frequency, kFg);

    const char* mode = core::kModNames[config.mod];
    const int32_t modeWidth = target.textWidth(mode) + 10;
    const int32_t modeX = kScreenW - 10 - modeWidth;
    target.drawRoundRect(modeX, center - 7, modeWidth, 14, 2, kLine);
    draw::textFit(target, modeX + 5, center, modeWidth - 10, mode, kAccent);
}

}  // namespace

void MenuScreen::enter() {
    render();
}

void MenuScreen::openSelected() {
    m_childOpen = true;
    if (m_tab == core::Tab::kSettings) {
        screens().push(new SettingsScreen);
    } else {
        screens().push(new ToolMenuScreen(m_tab));
    }
}

void MenuScreen::update() {
    bool redraw = m_childOpen;
    m_childOpen = false;
    for (auto event = input::next(); event.key != input::Key::kNone || event.ascii; event = input::next()) {
        if (!event.press) continue;

        switch (event.key) {
            case input::Key::kUp:
            case input::Key::kDown: {
                const int step = event.key == input::Key::kDown ? 1 : -1;
                m_tab = static_cast<core::Tab>((static_cast<int>(m_tab) + kTabCount + step) % kTabCount);
                redraw = true;
                break;
            }
            case input::Key::kEnter:
                openSelected();
                return;
            default:
                break;
        }
    }

    if (redraw || millis() - m_lastRender >= kBatteryUpdateMs) render();
}

void MenuScreen::render() {
    m_lastRender = millis();
    auto& sprite = draw::appSprite();
    lgfx::LGFXBase& target = sprite.getBuffer() ? static_cast<lgfx::LGFXBase&>(sprite)
                                               : static_cast<lgfx::LGFXBase&>(M5Cardputer.Display);
    target.fillScreen(kBg);
    drawBrand(target);
    drawBattery(target);

    for (uint8_t index = 0; index < kTabCount; ++index) {
        drawMenuRow(target, index, static_cast<core::Tab>(index) == m_tab);
    }

    drawRadioStatus(target);
    if (sprite.getBuffer()) sprite.pushSprite(0, 0);
}

}  // namespace acme433::ui
